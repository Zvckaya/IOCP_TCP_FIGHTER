#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <thread>
#include <unordered_map>

#include "IOCPServer.h"
#include "Player.h"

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
    enum class FrameTaskType
    {
        clientJoin,
        clientLeave,
        echo
    };

    struct PacketTask
    {
        SessionID               sessionID;
        std::unique_ptr<Packet> packet;
    };

    struct FrameTask
    {
        FrameTaskType type;
        SessionID     sessionID;
        int64_t       payload = 0;
    };

    void CreateContentThread(std::stop_token stopToken);
    void CreateFrameThread(std::stop_token stopToken);
    void EnqueuePacketTask(SessionID sessionID, std::unique_ptr<Packet> packet);
    void EnqueueFrameTask(FrameTask task);
    void ProcessFrameTask(const FrameTask& task);
    void Update(int64_t deltaMs);

    std::mutex              _packetQueueMutex;
    std::condition_variable _packetQueueCv;
    std::queue<PacketTask>  _packetQueue;

    std::mutex             _frameTaskMutex;
    std::queue<FrameTask>  _frameTaskQueue;

    std::jthread      _contentThread;
    std::jthread      _frameThread;
    std::atomic<bool> _isGameRunning = false;

    std::unordered_map<SessionID, std::unique_ptr<Player>> _players;
};
