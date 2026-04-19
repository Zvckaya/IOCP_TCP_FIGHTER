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
#include "GlobalQueue.h"
#include "JobQueue.h"
#include "PacketProc.h"
#include "Protocol.h"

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
    enum class FrameTaskType { clientJoin, clientLeave, action };

    struct FrameTask
    {
        FrameTaskType         type;
        SessionID             sessionID;
        std::function<void()> action;
    };

    void CreateImmediateThread(std::stop_token stopToken);
    void CreateFrameThread(std::stop_token stopToken);
    void EnqueueFrameTask(FrameTask task);
    void ProcessFrameTask(FrameTask& task);
    void Update(int64_t deltaMs);

    Packet* MakePacket_CreateMyCharacter(SessionID id, const Player& p);
    Packet* MakePacket_CreateOtherCharacter(SessionID id, const Player& p);
    Packet* MakePacket_DeleteCharacter(SessionID id);
    Packet* MakePacket_MoveStart(SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_MoveStop(SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_Attack(uint8_t pktType, SessionID id, uint8_t dir, int16_t x, int16_t y);
    Packet* MakePacket_Damage(SessionID attackId, SessionID damageId, uint8_t remainHp);

    void BroadcastAll(Packet* packet);
    void BroadcastExcept(SessionID except, Packet* packet);
    void HandleAttack(SessionID sessionID, uint8_t dir, int16_t x, int16_t y,
                      int rangeX, int rangeY, int damage, uint8_t scType);

    std::mutex            _frameTaskMutex;
    std::queue<FrameTask> _frameTaskQueue;
    std::jthread          _frameThread;
    std::vector<std::jthread> _immediateThreads;
    GlobalQueue               _globalQueue;
    std::shared_mutex                                          _jobQueuesMutex;
    std::unordered_map<SessionID, std::shared_ptr<JobQueue>>  _sessionJobQueues;
    PacketProc _packetProc;
    std::unordered_map<SessionID, std::unique_ptr<Player>> _players;

    std::atomic<bool> _isGameRunning = false;
};
