#pragma once
#include <atomic>
#include <cstdint>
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
    enum class FrameTaskType { clientJoin, clientLeave };

    struct FrameTask
    {
        FrameTaskType type;
        SessionID     sessionID;
    };

    void CreateImmediateThread(std::stop_token stopToken);
    void CreateFrameThread(std::stop_token stopToken);
    void EnqueueFrameTask(FrameTask task);
    void ProcessFrameTask(const FrameTask& task);
    void Update(int64_t deltaMs);

    // ── 프레임 스레드 ──────────────────────────────────────
    std::mutex            _frameTaskMutex;
    std::queue<FrameTask> _frameTaskQueue;
    std::jthread          _frameThread;

    // ── 즉답 스레드 (JobQueue 기반) ────────────────────────
    std::vector<std::jthread> _immediateThreads;
    GlobalQueue               _globalQueue;

    // sessionID → JobQueue (Accept/Worker/Clear 스레드가 접근 → shared_mutex)
    std::shared_mutex                                          _jobQueuesMutex;
    std::unordered_map<SessionID, std::shared_ptr<JobQueue>>  _sessionJobQueues;

    // ── 패킷 처리 ──────────────────────────────────────────
    PacketProc _packetProc;

    // ── 플레이어 (FrameThread 단독 접근) ───────────────────
    std::unordered_map<SessionID, std::unique_ptr<Player>> _players;

    std::atomic<bool> _isGameRunning = false;
};
