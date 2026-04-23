#include "GameServer.h"
#include <iostream>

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

        int serverX = p.posX.load(std::memory_order_relaxed);
        int serverY = p.posY.load(std::memory_order_relaxed);
        int diffX = serverX - x;
        int diffY = serverY - y;
        if (diffX < 0) diffX = -diffX;
        if (diffY < 0) diffY = -diffY;

        if (diffX > dfSYNC_RANGE || diffY > dfSYNC_RANGE)
        {
            bool nearWall = x <= dfRANGE_MOVE_LEFT || x >= dfRANGE_MOVE_RIGHT ||
                y <= dfRANGE_MOVE_TOP || y >= dfRANGE_MOVE_BOTTOM ||
                serverX <= dfRANGE_MOVE_LEFT || serverX >= dfRANGE_MOVE_RIGHT ||
                serverY <= dfRANGE_MOVE_TOP || serverY >= dfRANGE_MOVE_BOTTOM;
            std::cout << "[MOVE_START_SYNC] sessionID=" << sessionID
                << " client=(" << x << "," << y << ")"
                << " server=(" << serverX << "," << serverY << ")"
                << " diff=(" << diffX << "," << diffY << ")"
                << " dir=" << static_cast<int>(dir)
                << " nearWall=" << nearWall
                << "\n";
            Packet* sync = MakePacket_Sync(sessionID,
                static_cast<int16_t>(serverX),
                static_cast<int16_t>(serverY));
            SendPacket(sessionID, sync);
            _packetPool.Free(sync);
            x = static_cast<int16_t>(serverX);
            y = static_cast<int16_t>(serverY);
        }

        bool dirChanged = !p.isMoving.load(std::memory_order_acquire) ||
            p.moveDir.load(std::memory_order_relaxed) != dir;

        p.dir = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
        p.moveDir.store(dir, std::memory_order_relaxed);
        p.isMoving.store(true, std::memory_order_release);
        p.posX.store(x, std::memory_order_relaxed);
        p.posY.store(y, std::memory_order_relaxed);

        if (dirChanged)
        {
            auto [sx, sy] = GetSectorCoord(x, y);

            Packet* send = MakePacket_MoveStart(sessionID, dir,
                static_cast<int16_t>(x),
                static_cast<int16_t>(y));
            BroadcastAround(sx, sy, send);
            _packetPool.Free(send);
        }
    }

}void GameServer::OnCS_MoveStop(SessionID sessionID, Packet* packet)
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
            bool nearWall = x <= dfRANGE_MOVE_LEFT || x >= dfRANGE_MOVE_RIGHT ||
                y <= dfRANGE_MOVE_TOP || y >= dfRANGE_MOVE_BOTTOM ||
                serverX <= dfRANGE_MOVE_LEFT || serverX >= dfRANGE_MOVE_RIGHT ||
                serverY <= dfRANGE_MOVE_TOP || serverY >= dfRANGE_MOVE_BOTTOM;
            std::cout << "[MOVE_STOP_SYNC] sessionID=" << sessionID
                << " client=(" << x << "," << y << ")"
                << " server=(" << serverX << "," << serverY << ")"
                << " diff=(" << diffX << "," << diffY << ")"
                << " dir=" << static_cast<int>(dir)
                << " nearWall=" << nearWall
                << "\n";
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
