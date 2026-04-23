#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <shared_mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "IOCPServer.h"
#include "Player.h"
#include "ServerConfig.h"
#include "GlobalQueue.h"
#include "JobQueue.h"
#include "Protocol.h"

struct Sector
{
    std::vector<SessionID> players;
};

class GameServer : public IOCPServer
{
public:
    GameServer() = default;
    ~GameServer() override;

    bool Start(std::optional<std::string_view> openIp, uint16_t port,
               int workerThreadCount, int runningThreadCount,
               bool nagleOption, int maxSessionCount);

    void Stop();

    bool OnConnectionRequest(std::string_view ip, uint16_t port) override;
    void OnClientJoin(SessionID sessionID) override;
    void OnClientLeave(SessionID sessionID) override;
    void OnRecv(SessionID sessionID, Packet* packet) override;

private:
    void CreateImmediateThread(std::stop_token stopToken);
    void CreateFrameThread(std::stop_token stopToken);
    void EnqueueFrameTask(std::function<void()> task);
    void Update(int64_t deltaMs);

    Packet* MakePacket_CreateMyCharacter(SessionID id, const Player& p);
    Packet* MakePacket_CreateOtherCharacter(SessionID id, const Player& p);
    Packet* MakePacket_DeleteCharacter(SessionID id);
    Packet* MakePacket_MoveStart(SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_MoveStop(SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_Attack(uint8_t pktType, SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_Damage(SessionID attackId, SessionID damageId, uint8_t remainHp);
    Packet* MakePacket_Sync(SessionID id, int16_t x, int16_t y);

    void Dispatch(SessionID sessionID, Packet* packet);
    void OnCS_Echo(SessionID sessionID, Packet* packet);
    void OnCS_MoveStart(SessionID sessionID, Packet* packet);
    void OnCS_MoveStop(SessionID sessionID, Packet* packet);
    void OnCS_Attack(SessionID sessionID, Packet* packet, int rangeX, int rangeY, int damage, uint8_t scType);

    void BroadcastAround(int sx, int sy, Packet* packet);

    std::pair<int,int> GetSectorCoord(int posX, int posY) const;
    void AddToSector(SessionID sessionID, int sx, int sy);
    void RemoveFromSector(SessionID sessionID, int sx, int sy);
    void HandleSectorChange(SessionID sessionID, Player& player, int newSX, int newSY);

    void HandleAttack(SessionID sessionID, uint8_t dir, int16_t x, int16_t y,
                      int rangeX, int rangeY, int damage, uint8_t scType);

    std::mutex                          _frameTaskMutex;
    std::queue<std::function<void()>>   _frameTaskQueue;
    std::jthread          _frameThread;
    std::vector<std::jthread> _immediateThreads;
    GlobalQueue               _globalQueue;
    mutable std::shared_mutex _playersMutex;
  
    std::shared_mutex                                          _jobQueuesMutex;
    std::unordered_map<SessionID, std::shared_ptr<JobQueue>>  _sessionJobQueues;
    std::unordered_map<SessionID, std::unique_ptr<Player>> _players;


    Sector _grid[SECTOR_COUNT_Y][SECTOR_COUNT_X];
    mutable std::shared_mutex _gridMutex;

    std::atomic<bool> _isGameRunning = false;
    std::atomic<uint64_t> _lastRecvTimes[MAXSESSIONSIZE] = {};
};
