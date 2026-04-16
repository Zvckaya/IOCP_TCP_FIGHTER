#include "PacketProc.h"

void PacketProc::Register(uint16_t type, Handler handler)
{
    _handlers[type] = std::move(handler);
}

void PacketProc::Dispatch(SessionID sessionID, Packet* packet)
{
    // 현재 패킷 헤더에 type 필드 없으므로 PKT_ECHO 고정
    // 추후 헤더 확장 시 아래 두 줄로 교체:
    //   uint16_t type = PKT_ECHO;
    //   *packet >> type;
    uint16_t type = PKT_ECHO;

    switch (type)
    {
    case PKT_ECHO:
    {
        auto it = _handlers.find(type);
        if (it != _handlers.end())
            it->second(sessionID, packet);
        break;
    }
    default:
        // 미등록 타입 → 무시
        break;
    }
}
