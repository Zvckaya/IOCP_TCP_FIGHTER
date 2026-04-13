# TROUBLESHOOTING - 2026-04-14

---

## Echo 서버 데이터 값 변조 — `_isSending` race condition
**날짜**: 2026-04-14

### 현상
단일 세션이 접속을 유지한 채 데이터를 연속으로 전송할 때, 클라이언트가 수신한 echo 데이터 값이 송신한 값과 다른 경우가 발생함.

### 원인
`Session::_isSending`이 일반 `bool` 타입이라 atomic하지 않음. 워커 스레드가 여러 개일 때 다음 시나리오가 발생 가능:

```
[스레드A] recv 완료 → SendPost() → _isSending 체크(false) → _isSending = true → WSASend 등록
[스레드B] send 완료 → MoveFront() → _isSending = false → GetUseSize() > 0 → SendPost()
[스레드A] recv 완료 → SendPost() → _isSending 체크(false, 스레드B가 방금 false로 바꿈) → WSASend 또 등록
```

결과적으로 같은 소켓에 `WSASend`가 동시에 2개 걸리면서, 두 send가 동시에 sendBuffer의 동일한 front 위치에서 데이터를 읽어 중복 전송 또는 데이터 뒤섞임 발생.

### Race Condition 정확한 시나리오
동시 진입이 아닌 **순차적이지만 타이밍이 겹친** 상황이다.

```
[스레드A] recv 완료 → _isSending 체크 → false 확인
                                            ↓ (컨텍스트 스위치)
[스레드B]            send 완료 → MoveFront → _isSending = false → SendPost() → _isSending = true → WSASend 등록
                                            ↓
[스레드A] (재개) → _isSending = true → WSASend 또 등록  ← 이미 스레드B가 등록한 상태
```

스레드A가 `_isSending` **읽기**와 **쓰기** 사이에 스레드B가 끼어든 것이 핵심. 이 시점에 sendBuffer의 front를 두 스레드가 동시에 참조하여:
- 같은 데이터가 두 번 전송되거나
- A가 읽는 도중 B가 `MoveFront`를 해버려 A가 이미 전송된 영역까지 걸쳐 읽는 상황 발생

클라이언트 입장에서는 데이터가 중복되거나 뒤섞여 보임.

`compare_exchange_strong`이 이를 해결하는 이유는 **체크와 변경을 하나의 atomic 명령**으로 묶어 중간에 끼어들 틈을 없애기 때문.

### 추론 및 시도 과정
- 처음에는 RingBuffer wrap-around 시 `GetFrontBufferPtr()` + `cbTransferredBytes`로 연속 메모리를 가정한 `Enqueue` 호출을 의심
- 이를 `DirectDequeueSize()` 기반 분기 처리로 수정했으나 문제 지속
- 워커 스레드 수를 고려했을 때 `_isSending` 플래그에 대한 동시 접근이 근본 원인으로 확인

### 해결 방안
`Session.h`에서 `bool` → `std::atomic<bool>` 교체:
```cpp
std::atomic<bool> _isSending = false;
```

`SendPost()` 내부에서 CAS(Compare-And-Swap) 패턴 적용:
```cpp
bool expected = false;
if (!_isSending.compare_exchange_strong(expected, true))
    return;  // 이미 sending 중인 스레드가 있으면 진입 차단
```

send 완료 처리 순서 유지:
1. `MoveFront(cbTransferredBytes)`
2. `_isSending = false`
3. `GetUseSize() > 0` 이면 `SendPost()` 재호출

### 최종 해결 방안 (확정)
외부에서 `_isSending`을 건드리지 않고, `SendPost()` 내부에서 CAS로 단일 진입을 보장하는 구조로 확정:

```cpp
void Session::SendPost()
{
    bool expected = false;
    if (!_isSending.compare_exchange_strong(expected, true))
        return;  // CAS 실패 = 이미 sending 중인 스레드 존재

    int totalSize = _sendBuffer.GetUseSize();
    if (totalSize == 0)
    {
        _isSending = false;
        return;
    }
    // ... WSABUF 구성 및 WSASend
}
```

send 완료 루틴:
```cpp
session->_sendBuffer.MoveFront(cbTransferredBytes);
session->_isSending = false;
if (session->_sendBuffer.GetUseSize() > 0)
    session->SendPost();  // 내부 CAS가 중복 진입 차단
```

recv 완료 루틴에서도 그냥 `SendPost()` 호출만 하면 되어 외부 코드가 단순해짐.

### 배운 점
- IOCP 워커 스레드가 여러 개일 때, 같은 세션에 대한 완료 이벤트가 서로 다른 스레드에서 동시에 처리될 수 있다. 세션의 상태 플래그는 반드시 atomic으로 보호해야 한다.
- `bool` 타입의 플래그는 단일 스레드 환경에서는 문제없지만, 멀티 스레드 환경에서는 read-modify-write가 atomic하지 않아 race condition이 발생한다.
- CAS(`compare_exchange_strong`)를 호출부가 아닌 함수 내부에 두면, 호출부가 상태 플래그를 직접 건드리지 않아도 되어 인터페이스가 훨씬 깔끔해진다.
- `compare_exchange_strong`은 락 없이 "먼저 진입한 스레드만 통과"를 보장하는 표준적인 패턴이다.
