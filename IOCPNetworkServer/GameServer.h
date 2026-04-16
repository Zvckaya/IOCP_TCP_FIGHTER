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
#include <vector>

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
        clientLeave
    };

    struct FrameTask
    {
        FrameTaskType type;
        SessionID     sessionID;
    };

    struct ImmediateTask
    {
        SessionID               sessionID;
        std::unique_ptr<Packet> packet;
    };

    void CreateImmediateThread(std::stop_token stopToken);
    void CreateFrameThread(std::stop_token stopToken);
    void EnqueueFrameTask(FrameTask task);
    void EnqueueImmediateTask(SessionID sessionID, std::unique_ptr<Packet> packet);
    void ProcessFrameTask(const FrameTask& task);
    void ProcessImmediateTask(ImmediateTask&& task);
    void Update(int64_t deltaMs);

    std::mutex             _frameTaskMutex;
    std::queue<FrameTask>  _frameTaskQueue;

    std::mutex                 _immediateTaskMutex;
    std::condition_variable    _immediateTaskCv;
    std::queue<ImmediateTask>  _immediateTaskQueue;

    std::vector<std::jthread> _immediateThreads;
    std::jthread      _frameThread;
    std::atomic<bool> _isGameRunning = false;

    std::unordered_map<SessionID, std::unique_ptr<Player>> _players;
};
