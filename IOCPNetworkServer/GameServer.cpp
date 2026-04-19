#include "GameServer.h"
#include <algorithm>
#include <chrono>
#include <random>
#include <Windows.h>

static std::mt19937 rng{ std::random_device{}() };

static int randRange(int lo, int hi)
{
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}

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

    _packetProc.Register(dfPACKET_CS_ECHO, [this](SessionID sid, Packet* pkt)
    {
        uint32_t time;
        *pkt >> time;

        Packet* send = _packetPool.Alloc();
        send->Clear();
        send->SetType(dfPACKET_SC_ECHO);
        *send << time;
        SendPacket(sid, send);
        _packetPool.Free(send);
    });

    _packetProc.Register(dfPACKET_CS_MOVE_START, [this](SessionID sid, Packet* pkt)
    {
        uint8_t dir; int16_t x, y;
        *pkt >> dir >> x >> y;

        EnqueueFrameTask({ FrameTaskType::action, sid, [this, sid, dir, x, y]()
        {
            auto it = _players.find(sid);
            if (it == _players.end()) return;
            it->second->dir  = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
            it->second->posX = x;
            it->second->posY = y;

            Packet* send = MakePacket_MoveStart(sid, dir, x, y);
            BroadcastAll(send);
            _packetPool.Free(send);
        }});
    });

    _packetProc.Register(dfPACKET_CS_MOVE_STOP, [this](SessionID sid, Packet* pkt)
    {
        uint8_t dir; int16_t x, y;
        *pkt >> dir >> x >> y;

        EnqueueFrameTask({ FrameTaskType::action, sid, [this, sid, dir, x, y]()
        {
            auto it = _players.find(sid);
            if (it == _players.end()) return;
            it->second->dir  = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
            it->second->posX = x;
            it->second->posY = y;

            Packet* send = MakePacket_MoveStop(sid, dir, x, y);
            BroadcastAll(send);
            _packetPool.Free(send);
        }});
    });

    _packetProc.Register(dfPACKET_CS_ATTACK1, [this](SessionID sid, Packet* pkt)
    {
        uint8_t dir; int16_t x, y;
        *pkt >> dir >> x >> y;

        EnqueueFrameTask({ FrameTaskType::action, sid, [this, sid, dir, x, y]()
        {
            HandleAttack(sid, dir, x, y,
                dfATTACK1_RANGE_X, dfATTACK1_RANGE_Y, dfATTACK1_DAMAGE,
                dfPACKET_SC_ATTACK1);
        }});
    });

    _packetProc.Register(dfPACKET_CS_ATTACK2, [this](SessionID sid, Packet* pkt)
    {
        uint8_t dir; int16_t x, y;
        *pkt >> dir >> x >> y;

        EnqueueFrameTask({ FrameTaskType::action, sid, [this, sid, dir, x, y]()
        {
            HandleAttack(sid, dir, x, y,
                dfATTACK2_RANGE_X, dfATTACK2_RANGE_Y, dfATTACK2_DAMAGE,
                dfPACKET_SC_ATTACK2);
        }});
    });

    _packetProc.Register(dfPACKET_CS_ATTACK3, [this](SessionID sid, Packet* pkt)
    {
        uint8_t dir; int16_t x, y;
        *pkt >> dir >> x >> y;

        EnqueueFrameTask({ FrameTaskType::action, sid, [this, sid, dir, x, y]()
        {
            HandleAttack(sid, dir, x, y,
                dfATTACK3_RANGE_X, dfATTACK3_RANGE_Y, dfATTACK3_DAMAGE,
                dfPACKET_SC_ATTACK3);
        }});
    });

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
    EnqueueFrameTask({ FrameTaskType::clientJoin, sessionID, nullptr });
}

void GameServer::OnClientLeave(SessionID sessionID)
{
    if (!_isGameRunning.load())
        return;
    {
        std::unique_lock lock(_jobQueuesMutex);
        _sessionJobQueues.erase(sessionID);
    }
    EnqueueFrameTask({ FrameTaskType::clientLeave, sessionID, nullptr });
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
        _packetProc.Dispatch(sessionID, packet);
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
    std::queue<FrameTask> localQueue;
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
            ProcessFrameTask(localQueue.front());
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

void GameServer::EnqueueFrameTask(FrameTask task)
{
    if (!_isGameRunning.load())
        return;

    std::lock_guard lock(_frameTaskMutex);
    _frameTaskQueue.push(std::move(task));
}

void GameServer::ProcessFrameTask(FrameTask& task)
{
    switch (task.type)
    {
    case FrameTaskType::clientJoin:
    {
        int x = randRange(dfRANGE_MOVE_LEFT, dfRANGE_MOVE_RIGHT);
        int y = randRange(dfRANGE_MOVE_TOP,  dfRANGE_MOVE_BOTTOM);
        auto player = std::make_unique<Player>(task.sessionID, x, y);

        Packet* myPkt = MakePacket_CreateMyCharacter(task.sessionID, *player);
        SendPacket(task.sessionID, myPkt);
        _packetPool.Free(myPkt);

        Packet* otherPkt = MakePacket_CreateOtherCharacter(task.sessionID, *player);
        BroadcastExcept(task.sessionID, otherPkt);
        _packetPool.Free(otherPkt);

        for (auto& [id, existing] : _players)
        {
            Packet* existPkt = MakePacket_CreateOtherCharacter(id, *existing);
            SendPacket(task.sessionID, existPkt);
            _packetPool.Free(existPkt);
        }

        _players[task.sessionID] = std::move(player);
        break;
    }
    case FrameTaskType::clientLeave:
    {
        _players.erase(task.sessionID);

        Packet* pkt = MakePacket_DeleteCharacter(task.sessionID);
        BroadcastAll(pkt);
        _packetPool.Free(pkt);
        break;
    }
    case FrameTaskType::action:
        if (task.action)
            task.action();
        break;
    }
}

void GameServer::Update(int64_t deltaMs)
{
    (void)deltaMs;
}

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

void GameServer::BroadcastAll(Packet* packet)
{
    for (auto& [id, player] : _players)
        SendPacket(id, packet);
}

void GameServer::BroadcastExcept(SessionID except, Packet* packet)
{
    for (auto& [id, player] : _players)
    {
        if (id != except)
            SendPacket(id, packet);
    }
}

void GameServer::HandleAttack(SessionID sessionID, uint8_t dir, int16_t x, int16_t y,
    int rangeX, int rangeY, int damage, uint8_t scType)
{
    auto it = _players.find(sessionID);
    if (it == _players.end()) return;

    it->second->dir  = (dir <= 1 || dir == 7) ? LEFT : RIGHT;
    it->second->posX = x;
    it->second->posY = y;

    Packet* atkPkt = MakePacket_Attack(scType, sessionID, dir, x, y);
    BroadcastAll(atkPkt);
    _packetPool.Free(atkPkt);

    bool attackLeft = (dir <= 1 || dir == 7);
    int16_t left  = attackLeft ? static_cast<int16_t>(x - rangeX) : x;
    int16_t right = attackLeft ? x : static_cast<int16_t>(x + rangeX);
    int16_t top   = static_cast<int16_t>(y - rangeY);
    int16_t bot   = static_cast<int16_t>(y + rangeY);

    for (auto& [targetID, target] : _players)
    {
        if (targetID == sessionID) continue;
        if (target->posX >= left && target->posX <= right &&
            target->posY >= top  && target->posY <= bot)
        {
            target->hp = (target->hp - damage < 0) ? 0 : target->hp - damage;

            Packet* dmgPkt = MakePacket_Damage(sessionID, targetID, static_cast<uint8_t>(target->hp));
            BroadcastAll(dmgPkt);
            _packetPool.Free(dmgPkt);
        }
    }
}
