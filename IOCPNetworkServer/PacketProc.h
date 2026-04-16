#pragma once
#include <cstdint>
#include <functional>
#include <unordered_map>

#include "IOCPServer.h"  // SessionID
#include "Packet.h"

// 현재 패킷 헤더에 type 필드 없음 → 모든 패킷을 PKT_ECHO 단일 타입으로 처리
// 추후 헤더에 type(2byte) 추가 시: Dispatch 내부에서 *packet >> type 으로 교체
constexpr uint16_t PKT_ECHO = 0;

class PacketProc
{
public:
    using Handler = std::function<void(SessionID, Packet*)>;

    void Register(uint16_t type, Handler handler);
    void Dispatch(SessionID sessionID, Packet* packet);

private:
    std::unordered_map<uint16_t, Handler> _handlers;
};
