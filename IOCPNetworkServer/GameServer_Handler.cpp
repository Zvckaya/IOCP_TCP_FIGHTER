#include "GameServer.h"

void GameServer::Dispatch(SessionID sessionID, Packet* packet)
{
    uint16_t slotIndex = static_cast<uint16_t>(sessionID & 0xFFFF);
    _lastRecvTimes[slotIndex].store(GetTickCount64(), std::memory_order_relaxed);

    switch (packet->GetType())
    {
    case dfPACKET_CS_ECHO:       OnCS_Echo(sessionID, packet);                                                                        break;
    case dfPACKET_CS_MOVE_START: OnCS_MoveStart(sessionID, packet);                                                                   break;
    case dfPACKET_CS_MOVE_STOP:  OnCS_MoveStop(sessionID, packet);                                                                    break;
    case dfPACKET_CS_ATTACK1:    OnCS_Attack(sessionID, packet, dfATTACK1_RANGE_X, dfATTACK1_RANGE_Y, dfATTACK1_DAMAGE, dfPACKET_SC_ATTACK1); break;
    case dfPACKET_CS_ATTACK2:    OnCS_Attack(sessionID, packet, dfATTACK2_RANGE_X, dfATTACK2_RANGE_Y, dfATTACK2_DAMAGE, dfPACKET_SC_ATTACK2); break;
    case dfPACKET_CS_ATTACK3:    OnCS_Attack(sessionID, packet, dfATTACK3_RANGE_X, dfATTACK3_RANGE_Y, dfATTACK3_DAMAGE, dfPACKET_SC_ATTACK3); break;
    }
}

void GameServer::OnCS_Echo(SessionID sessionID, Packet* packet)
{
    uint32_t time;
    *packet >> time;

    Packet* send = _packetPool.Alloc();
    send->Clear();
    send->SetType(dfPACKET_SC_ECHO);
    *send << time;
    SendPacket(sessionID, send);
    _packetPool.Free(send);
}

void GameServer::OnCS_MoveStart(SessionID sessionID, Packet* packet)
{
    uint8_t dir; int16_t x, y;
    *packet >> dir >> x >> y;

    {
        std::shared_lock lock(_playersMutex);
        auto it = _players.find(sessionID);
        if (it == _players.end()) return;
        Player& p = *it->second;

        p.posX.store(x, std::memory_order_relaxed);
        p.posY.store(y, std::memory_order_relaxed);
        p.dir      = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
        p.isMoving.store(true, std::memory_order_release); 
        p.moveDir.store(dir, std::memory_order_relaxed);

        auto [sx, sy] = GetSectorCoord(x, y);

        Packet* send = MakePacket_MoveStart(sessionID, dir, x, y);
        BroadcastAround(sx, sy, send);
        _packetPool.Free(send);
    }

}

void GameServer::OnCS_MoveStop(SessionID sessionID, Packet* packet)
{
    uint8_t dir; int16_t x, y;
    *packet >> dir >> x >> y;

    {
        std::shared_lock lock(_playersMutex);
        auto it = _players.find(sessionID);
        if (it == _players.end()) return;
        Player& p = *it->second;

        p.isMoving.store(false, std::memory_order_release);
        p.dir = (dir <= 1 || dir == 7) ? LEFT : RIGHT;

        int serverX = p.posX.load(std::memory_order_relaxed);
        int serverY = p.posY.load(std::memory_order_relaxed);
        int diffX = serverX - x;
        int diffY = serverY - y;
        if (diffX < 0) diffX = -diffX;
        if (diffY < 0) diffY = -diffY;

        if (diffX <= dfSYNC_RANGE && diffY <= dfSYNC_RANGE)
        {
            serverX = x;
            serverY = y;
            p.posX.store(serverX, std::memory_order_relaxed);
            p.posY.store(serverY, std::memory_order_relaxed);
        } //범위 안이면 서버 좌표 갱신
        else //차이가 오차범위 밖이면 
        {
            Packet* sync = MakePacket_Sync(sessionID,
                static_cast<int16_t>(serverX),
                static_cast<int16_t>(serverY));
            SendPacket(sessionID, sync); //보정 패킷 전송
            _packetPool.Free(sync);
        }

        auto [sx, sy] = GetSectorCoord(serverX, serverY);

        Packet* send = MakePacket_MoveStop(sessionID, dir, 
            static_cast<int16_t>(serverX),
            static_cast<int16_t>(serverY));
        BroadcastAround(sx, sy, send); //후 그 좌표 기준으로 브로드 캐스팅
        _packetPool.Free(send);
    }
}

void GameServer::OnCS_Attack(SessionID sessionID, Packet* packet,
    int rangeX, int rangeY, int damage, uint8_t scType)
{
    uint8_t dir; int16_t x, y;
    *packet >> dir >> x >> y;

    EnqueueFrameTask([this, sessionID, dir, x, y, rangeX, rangeY, damage, scType]()
    {
        HandleAttack(sessionID, dir, x, y, rangeX, rangeY, damage, scType);
    });
}
