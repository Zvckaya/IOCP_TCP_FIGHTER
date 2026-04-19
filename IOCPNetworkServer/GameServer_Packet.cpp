#include "GameServer.h"

Packet* GameServer::MakePacket_CreateMyCharacter(SessionID id, const Player& p)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_CREATE_MY_CHARACTER);
    *pkt << static_cast<uint32_t>(id)
         << static_cast<uint8_t>(p.dir)
         << static_cast<int16_t>(p.posX)
         << static_cast<int16_t>(p.posY)
         << static_cast<uint8_t>(p.hp);
    return pkt;
}

Packet* GameServer::MakePacket_CreateOtherCharacter(SessionID id, const Player& p)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_CREATE_OTHER_CHARACTER);
    *pkt << static_cast<uint32_t>(id)
         << static_cast<uint8_t>(p.dir)
         << static_cast<int16_t>(p.posX)
         << static_cast<int16_t>(p.posY)
         << static_cast<uint8_t>(p.hp);
    return pkt;
}

Packet* GameServer::MakePacket_DeleteCharacter(SessionID id)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_DELETE_CHARACTER);
    *pkt << static_cast<uint32_t>(id);
    return pkt;
}

Packet* GameServer::MakePacket_MoveStart(SessionID id, uint8_t dir, int16_t x, int16_t y)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_MOVE_START);
    *pkt << static_cast<uint32_t>(id) << dir << x << y;
    return pkt;
}

Packet* GameServer::MakePacket_MoveStop(SessionID id, uint8_t dir, int16_t x, int16_t y)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_MOVE_STOP);
    *pkt << static_cast<uint32_t>(id) << dir << x << y;
    return pkt;
}

Packet* GameServer::MakePacket_Attack(uint8_t pktType, SessionID id, uint8_t dir, int16_t x, int16_t y)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(pktType);
    *pkt << static_cast<uint32_t>(id) << dir << x << y;
    return pkt;
}

Packet* GameServer::MakePacket_Damage(SessionID attackId, SessionID damageId, uint8_t remainHp)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_DAMAGE);
    *pkt << static_cast<uint32_t>(attackId)
         << static_cast<uint32_t>(damageId)
         << remainHp;
    return pkt;
}

Packet* GameServer::MakePacket_Sync(SessionID id, int16_t x, int16_t y)
{
    Packet* pkt = _packetPool.Alloc();
    pkt->Clear();
    pkt->SetType(dfPACKET_SC_SYNC);
    *pkt << static_cast<uint32_t>(id) << x << y;
    return pkt;
}

void GameServer::BroadcastAround(SessionID center, Packet* packet)
{
    auto it = _players.find(center);
    if (it == _players.end()) return;
    int sx = it->second->sectorX;
    int sy = it->second->sectorY;

    for (int dy = -1; dy <= 1; dy++)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            int nx = sx + dx, ny = sy + dy;
            if (nx < 0 || nx >= SECTOR_COUNT_X || ny < 0 || ny >= SECTOR_COUNT_Y) continue;
            for (SessionID id : _grid[ny][nx].players)
                SendPacket(id, packet);
        }
    }
}

void GameServer::BroadcastAroundExcept(SessionID center, SessionID except, Packet* packet)
{
    auto it = _players.find(center);
    if (it == _players.end()) return;
    int sx = it->second->sectorX;
    int sy = it->second->sectorY;

    for (int dy = -1; dy <= 1; dy++)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            int nx = sx + dx, ny = sy + dy;
            if (nx < 0 || nx >= SECTOR_COUNT_X || ny < 0 || ny >= SECTOR_COUNT_Y) continue;
            for (SessionID id : _grid[ny][nx].players)
            {
                if (id != except)
                    SendPacket(id, packet);
            }
        }
    }
}
