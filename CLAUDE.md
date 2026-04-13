# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Collaboration Style

- **기본 원칙**: 코드를 직접 작성하지 않는다. 과외 선생처럼 방향, 개념, 설계 힌트를 제시하여 사용자가 스스로 구현하도록 유도한다.
- **코드 작성 트리거**: 사용자가 명시적으로 **"작성해줘"** 라는 표현을 사용할 때만 실제 코드를 작성한다.
- **모던 C++ 우선**: C++17/20 문법(structured bindings, `std::optional`, `std::span`, `std::jthread`, ranges, concepts 등)을 적극 권장하고 사용한다. C-style API 래핑 시에도 RAII, smart pointer, CTAD 등을 활용하도록 안내한다.
- **네이밍**: camelCase를 기본으로 사용한다. (변수, 함수, 멤버 모두)
- **`#define` 금지**: 상수는 `constexpr`, 타입 별칭은 `using`, 조건부 컴파일 외 매크로 사용 금지.

## Project Overview

Windows IOCP (Input/Output Completion Ports) network server — a high-performance, asynchronous, event-driven TCP server using the Windows native IOCP API for scalable concurrent client connections.

**최종 목표**: 상용 서비스 투입 가능한 수준의 IOCP 서버 구현. 단순 예제 수준이 아닌, 안정성·확장성·성능을 갖춘 프로덕션 품질을 지향한다.

## Build System

**Visual Studio 2022 (MSVC v143)** — Windows only, no cross-platform build.

- Open `IOCPNetworkServer.sln` in Visual Studio 2022
- Build via `Build > Build Solution` (F7) or via command line:
  ```
  msbuild IOCPNetworkServer.sln /p:Configuration=Debug /p:Platform=x64
  msbuild IOCPNetworkServer.sln /p:Configuration=Release /p:Platform=x64
  ```
- Output: Console application targeting Windows 10 SDK
- Configurations: Debug/Release × Win32/x64

## Architecture (Intended)

IOCP servers on Windows follow a well-established pattern:

1. **Listen socket** — binds and accepts incoming connections
2. **IOCP handle** — created via `CreateIoCompletionPort`; all accepted sockets are associated with it
3. **Worker thread pool** — threads call `GetQueuedCompletionStatus` in a loop to dequeue completed I/O events
4. **Per-socket context** — each client connection has an `OVERLAPPED`-derived struct tracking pending WSASend/WSARecv operations
5. **Async send/recv** — `WSASend`/`WSARecv` post operations; completion is signaled through the IOCP queue

Key Win32 APIs: `WSAStartup`, `WSASocket`, `AcceptEx`, `CreateIoCompletionPort`, `GetQueuedCompletionStatus`, `WSASend`, `WSARecv`.

## Platform Notes

- Windows-only (`Winsock2.h`, `MSWSock.h`, `Windows.h`)
- Link against `Ws2_32.lib`, `Mswsock.lib`
- Unicode character set; SDL checks and conformance mode enabled
