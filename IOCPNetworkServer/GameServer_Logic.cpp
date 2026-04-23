#include "GameServer.h"
#include <algorithm>

static bool InNeighborhood(int sx, int sy, int cx, int cy)
{
    return sx >= cx - 1 && sx <= cx + 1 && sy >= cy - 1 && sy <= cy + 1;
}

std::pair<int,int> GameServer::GetSectorCoord(int posX, int posY) const
{
    int sx = posX / SECTOR_SIZE;
    int sy = posY / SECTOR_SIZE;
    if (sx < 0) sx = 0;
    if (sx >= SECTOR_COUNT_X) sx = SECTOR_COUNT_X - 1;
    if (sy < 0) sy = 0;
    if (sy >= SECTOR_COUNT_Y) sy = SECTOR_COUNT_Y - 1;
    return {sx, sy};
}

void GameServer::AddToSector(SessionID sessionID, int sx, int sy)
{
    _grid[sy][sx].players.push_back(sessionID);
}

void GameServer::RemoveFromSector(SessionID sessionID, int sx, int sy)
{
    auto& vec = _grid[sy][sx].players;
    vec.erase(std::remove(vec.begin(), vec.end(), sessionID), vec.end());
}

void GameServer::HandleSectorChange(SessionID sessionID, Player& player, int newSX, int newSY)
{
    int oldSX = player.sectorX; 
    int oldSY = player.sectorY;
    if (oldSX == newSX && oldSY == newSY) return; //섹터 갱신 없을 시 return 

    std::unique_lock gridLock(_gridMutex);

    for (int dy = -1; dy <= 1; dy++)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            int sx = oldSX + dx, sy = oldSY + dy;
            if (sx < 0 || sx >= SECTOR_COUNT_X || sy < 0 || sy >= SECTOR_COUNT_Y) continue;
            if (InNeighborhood(sx, sy, newSX, newSY)) continue;

            for (SessionID other : _grid[sy][sx].players) //안보이는 섹터 
            {
                Packet* del1 = MakePacket_DeleteCharacter(other); //다른 사람 지우기
                SendPacket(sessionID, del1);
                _packetPool.Free(del1);

                Packet* del2 = MakePacket_DeleteCharacter(sessionID); //다른사람에게 나 지우기 
                SendPacket(other, del2);
                _packetPool.Free(del2);
            }
        }
    }

    for (int dy = -1; dy <= 1; dy++)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            int sx = newSX + dx, sy = newSY + dy;
            if (sx < 0 || sx >= SECTOR_COUNT_X || sy < 0 || sy >= SECTOR_COUNT_Y) continue;
            if (InNeighborhood(sx, sy, oldSX, oldSY)) continue;

            for (SessionID other : _grid[sy][sx].players)
            {
                auto otherIt = _players.find(other);
                if (otherIt == _players.end()) continue;
                Player& otherPlayer = *otherIt->second;

                Packet* create1 = MakePacket_CreateOtherCharacter(other, otherPlayer);
                SendPacket(sessionID, create1);
                _packetPool.Free(create1);
                if (otherPlayer.isMoving.load())
                {
                    Packet* move1 = MakePacket_MoveStart(other, otherPlayer.moveDir.load(),
                        static_cast<int16_t>(otherPlayer.posX.load()),
                        static_cast<int16_t>(otherPlayer.posY.load()));
                    SendPacket(sessionID, move1);
                    _packetPool.Free(move1);
                }

                Packet* create2 = MakePacket_CreateOtherCharacter(sessionID, player);
                SendPacket(other, create2);
                _packetPool.Free(create2);
                if (player.isMoving.load())
                {
                    Packet* move2 = MakePacket_MoveStart(sessionID, player.moveDir.load(),
                        static_cast<int16_t>(player.posX.load()),
                        static_cast<int16_t>(player.posY.load()));
                    SendPacket(other, move2);
                    _packetPool.Free(move2);
                }
            }
        }
    }

    RemoveFromSector(sessionID, oldSX, oldSY);
    player.sectorX = newSX;
    player.sectorY = newSY;
    AddToSector(sessionID, newSX, newSY);
}

void GameServer::Update(int64_t deltaMs)
{
    (void)deltaMs;

    uint64_t now = ::GetTickCount64();

    for (auto& [id, player] : _players)
    {
        if (player->isDead)
        {
            Disconnect(id);
            continue;
        }

        uint16_t slotIndex = static_cast<uint16_t>(id & 0xFFFF);
        uint64_t lastRecvTick = _lastRecvTimes[slotIndex].load(std::memory_order_relaxed);
        
        if (lastRecvTick <= now)
        {
            uint64_t recvDelta = now - lastRecvTick;
            if (recvDelta > dfNETWORK_PACKET_RECV_TIMEOUT)
            {
                Disconnect(id);
                continue;
            }
        }
        
        if (!player->isMoving.load(std::memory_order_acquire)) continue;

        switch (player->moveDir.load(std::memory_order_relaxed))
        {
        case 0: player->posX.fetch_sub(dfSPEED_PLAYER_X, std::memory_order_relaxed); break;
        case 1: player->posX.fetch_sub(dfSPEED_PLAYER_X, std::memory_order_relaxed);
                player->posY.fetch_sub(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        case 2: player->posY.fetch_sub(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        case 3: player->posX.fetch_add(dfSPEED_PLAYER_X, std::memory_order_relaxed);
                player->posY.fetch_sub(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        case 4: player->posX.fetch_add(dfSPEED_PLAYER_X, std::memory_order_relaxed); break;
        case 5: player->posX.fetch_add(dfSPEED_PLAYER_X, std::memory_order_relaxed);
                player->posY.fetch_add(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        case 6: player->posY.fetch_add(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        case 7: player->posX.fetch_sub(dfSPEED_PLAYER_X, std::memory_order_relaxed);
                player->posY.fetch_add(dfSPEED_PLAYER_Y, std::memory_order_relaxed); break;
        }

        int px = player->posX.load(std::memory_order_relaxed);
        int py = player->posY.load(std::memory_order_relaxed);
        if (px < dfRANGE_MOVE_LEFT)   { px = dfRANGE_MOVE_LEFT;   player->posX.store(px, std::memory_order_relaxed); }
        if (px > dfRANGE_MOVE_RIGHT)  { px = dfRANGE_MOVE_RIGHT;  player->posX.store(px, std::memory_order_relaxed); }
        if (py < dfRANGE_MOVE_TOP)    { py = dfRANGE_MOVE_TOP;    player->posY.store(py, std::memory_order_relaxed); }
        if (py > dfRANGE_MOVE_BOTTOM) { py = dfRANGE_MOVE_BOTTOM; player->posY.store(py, std::memory_order_relaxed); }

        auto [newSX, newSY] = GetSectorCoord(px, py);
        HandleSectorChange(id, *player, newSX, newSY);//섹터가 바뀌었을시 


    }
}

void GameServer::HandleAttack(SessionID sessionID, uint8_t dir, int16_t x, int16_t y,
    int rangeX, int rangeY, int damage, uint8_t scType)
{
    auto it = _players.find(sessionID);
    if (it == _players.end()) return;

    it->second->dir  = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
    it->second->posX.store(x, std::memory_order_relaxed);
    it->second->posY.store(y, std::memory_order_relaxed);

    int sx = it->second->sectorX;
    int sy = it->second->sectorY;

    Packet* atkPkt = MakePacket_Attack(scType, sessionID, dir, x, y);
    BroadcastAround(sx, sy, atkPkt);
    _packetPool.Free(atkPkt);

    bool attackLeft = (dir <= 1 || dir == 7);
    int16_t left  = attackLeft ? static_cast<int16_t>(x - rangeX) : x;
    int16_t right = attackLeft ? x : static_cast<int16_t>(x + rangeX);
    int16_t top   = static_cast<int16_t>(y - rangeY);
    int16_t bot   = static_cast<int16_t>(y + rangeY);

    for (auto& [targetID, target] : _players)
    {
        if (targetID == sessionID) continue;
        int tx = target->posX.load(std::memory_order_relaxed);
        int ty = target->posY.load(std::memory_order_relaxed);
        if (tx >= left && tx <= right && ty >= top && ty <= bot)
        {
            target->hp = (target->hp - damage < 0) ? 0 : target->hp - damage;

            Packet* dmgPkt = MakePacket_Damage(sessionID, targetID, static_cast<uint8_t>(target->hp));
            BroadcastAround(target->sectorX, target->sectorY, dmgPkt);
            _packetPool.Free(dmgPkt);
            if (target->hp == 0)
            {
                target->isDead = true;
            }
            
        }
    }
}
