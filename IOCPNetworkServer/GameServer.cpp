#include "GameServer.h"
#include <chrono>
#include <random>

GameServer::~GameServer()
{
    Stop();
}

bool GameServer::Start(std::optional<std::string_view> openIp, uint16_t port,
    int workerThreadCount, int runningThreadCount,
    bool nagleOption, int maxSessionCount)
{
    constexpr int immediateThreadCount = 4;

    if (_isGameRunning.load())
        return false;

    if (!IOCPServer::Start(openIp, port, workerThreadCount, runningThreadCount, nagleOption, maxSessionCount))
        return false;

    _isGameRunning.store(true);

    for (int i = 0; i < immediateThreadCount; ++i)
    {
        _immediateThreads.emplace_back([this](std::stop_token stopToken)
        {
            CreateImmediateThread(stopToken);
        });
    }

    _frameThread = std::jthread([this](std::stop_token stopToken)
    {
        CreateFrameThread(stopToken);
    });

    return true;
}

void GameServer::Stop()
{
    if (!_isGameRunning.exchange(false))
    {
        IOCPServer::Stop();
        return;
    }

    _immediateThreads.clear();
    _frameThread.request_stop();
    if (_frameThread.joinable())
        _frameThread = std::jthread();

    {
        std::unique_lock lock(_jobQueuesMutex);
        _sessionJobQueues.clear();
    }

    {
        std::lock_guard lock(_frameTaskMutex);
        while (!_frameTaskQueue.empty())
            _frameTaskQueue.pop();
    }

    _players.clear();

    IOCPServer::Stop();
}

bool GameServer::OnConnectionRequest(std::string_view ip, uint16_t port)
{
    (void)ip;
    (void)port;
    return true;
}

void GameServer::OnClientJoin(SessionID sessionID)
{
    if (!_isGameRunning.load())
        return;

    auto jobQueue = std::make_shared<JobQueue>(_globalQueue);
    {
        std::unique_lock lock(_jobQueuesMutex);
        _sessionJobQueues[sessionID] = std::move(jobQueue);
    }

    EnqueueFrameTask([this, sessionID]()
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::uniform_int_distribution<int> distX(dfRANGE_MOVE_LEFT, dfRANGE_MOVE_RIGHT);
        std::uniform_int_distribution<int> distY(dfRANGE_MOVE_TOP,  dfRANGE_MOVE_BOTTOM);
        int spawnX = distX(rng);
        int spawnY = distY(rng);

        auto player = std::make_unique<Player>(sessionID, spawnX, spawnY);
        uint16_t slotIndex = static_cast<uint16_t>(sessionID & 0xFFFF);
        _lastRecvTimes[slotIndex].store(::GetTickCount64(), std::memory_order_relaxed);
        auto [sx, sy] = GetSectorCoord(spawnX, spawnY);
        player->sectorX = sx;
        player->sectorY = sy;

        Packet* myPkt = MakePacket_CreateMyCharacter(sessionID, *player);
        SendPacket(sessionID, myPkt);
        _packetPool.Free(myPkt);

        for (int dy = -1; dy <= 1; dy++)
        {
            for (int dx = -1; dx <= 1; dx++)
            {
                int nx = sx + dx, ny = sy + dy;
                if (nx < 0 || nx >= SECTOR_COUNT_X || ny < 0 || ny >= SECTOR_COUNT_Y) continue;
                for (SessionID other : _grid[ny][nx].players)
                {
                    auto otherIt = _players.find(other);
                    if (otherIt == _players.end()) continue;

                    Packet* pktToNew = MakePacket_CreateOtherCharacter(other, *otherIt->second);
                    SendPacket(sessionID, pktToNew);
                    _packetPool.Free(pktToNew);

                    Packet* pktToOther = MakePacket_CreateOtherCharacter(sessionID, *player);
                    SendPacket(other, pktToOther);
                    _packetPool.Free(pktToOther);
                }
            }
        }

        {
            std::unique_lock lock(_playersMutex);
            _players[sessionID] = std::move(player);
        }
        {
            std::unique_lock gridLock(_gridMutex);
            AddToSector(sessionID, sx, sy);
        }
    });
}

void GameServer::OnClientLeave(SessionID sessionID)
{
    if (!_isGameRunning.load())
        return;

    {
        std::unique_lock lock(_jobQueuesMutex);
        _sessionJobQueues.erase(sessionID);
    }

    EnqueueFrameTask([this, sessionID]()
    {
        auto it = _players.find(sessionID);
        if (it == _players.end()) return;

        int sx = it->second->sectorX;
        int sy = it->second->sectorY;
        {
            std::unique_lock gridLock(_gridMutex);
            RemoveFromSector(sessionID, sx, sy);
        }

        Packet* pkt = MakePacket_DeleteCharacter(sessionID);
        for (int dy = -1; dy <= 1; dy++)
        {
            for (int dx = -1; dx <= 1; dx++)
            {
                int nx = sx + dx, ny = sy + dy;
                if (nx < 0 || nx >= SECTOR_COUNT_X || ny < 0 || ny >= SECTOR_COUNT_Y) continue;
                for (SessionID other : _grid[ny][nx].players)
                    SendPacket(other, pkt);
            }
        }
        _packetPool.Free(pkt);

        {
            std::unique_lock lock(_playersMutex);
            _players.erase(sessionID);
        }
    });
}

void GameServer::OnRecv(SessionID sessionID, Packet* packet)
{
    if (!_isGameRunning.load())
    {
        _packetPool.Free(packet);
        ReleaseContentRef(sessionID);
        return;
    }

    std::shared_ptr<JobQueue> jobQueue;
    {
        std::shared_lock lock(_jobQueuesMutex);
        auto it = _sessionJobQueues.find(sessionID);
        if (it == _sessionJobQueues.end())
        {
            _packetPool.Free(packet);
            ReleaseContentRef(sessionID);
            return;
        }
        jobQueue = it->second;
    }

    jobQueue->Post([this, sessionID, packet]()
    {
        Dispatch(sessionID, packet);
        _packetPool.Free(packet);
        ReleaseContentRef(sessionID);
    });
}

void GameServer::CreateImmediateThread(std::stop_token stopToken)
{
    while (!stopToken.stop_requested())
    {
        auto jobQueue = _globalQueue.Pop(stopToken);
        if (!jobQueue)
            break;
        const uint64_t endTick = ::GetTickCount64() + 64;
        jobQueue->Execute(endTick);
    }
}

void GameServer::CreateFrameThread(std::stop_token stopToken)
{
    using Clock = std::chrono::steady_clock;
    using Ms    = std::chrono::milliseconds;

    const Ms frameDuration(1000 / FRAME_RATE);
    std::queue<std::function<void()>> localQueue;
    auto prevTime = Clock::now();

    while (true)
    {
        auto frameStart = Clock::now();
        int64_t deltaMs = std::chrono::duration_cast<Ms>(frameStart - prevTime).count();
        prevTime = frameStart;

        {
            std::lock_guard lock(_frameTaskMutex);
            std::swap(localQueue, _frameTaskQueue);
        }

        while (!localQueue.empty())
        {
            localQueue.front()();
            localQueue.pop();
        }

        Update(deltaMs);

        auto elapsed = std::chrono::duration_cast<Ms>(Clock::now() - frameStart);
        if (elapsed < frameDuration)
            std::this_thread::sleep_for(frameDuration - elapsed);

        if (stopToken.stop_requested())
            break;
    }
}

void GameServer::EnqueueFrameTask(std::function<void()> task)
{
    if (!_isGameRunning.load())
        return;

    std::lock_guard lock(_frameTaskMutex);
    _frameTaskQueue.push(std::move(task));
}
