#include "GameServer.h"
#include <chrono>
#include <Windows.h>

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

	// 패킷 핸들러 등록
	_packetProc.Register(PKT_ECHO, [this](SessionID sessionID, Packet* packet)
	{
		SendPacket(sessionID, packet);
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

	// jthread 소멸자가 request_stop() + join() 처리
	// GlobalQueue::Pop은 stop_token 대기 중이므로 자동으로 깨어남
	_immediateThreads.clear();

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

	// JobQueue는 Accept 스레드에서 즉시 생성
	// → OnRecv가 RecvPost 직후 도달해도 JobQueue가 준비된 상태
	auto jobQueue = std::make_shared<JobQueue>(_globalQueue);
	{
		std::unique_lock lock(_jobQueuesMutex);
		_sessionJobQueues[sessionID] = std::move(jobQueue);
	}

	// Player 생성은 FrameThread에 위임
	EnqueueFrameTask({ FrameTaskType::clientJoin, sessionID });
}

void GameServer::OnClientLeave(SessionID sessionID)
{
	if (!_isGameRunning.load())
		return;

	// JobQueue 즉시 제거 → 이후 OnRecv 패킷은 드롭
	{
		std::unique_lock lock(_jobQueuesMutex);
		_sessionJobQueues.erase(sessionID);
	}

	// Player 제거는 FrameThread에 위임
	EnqueueFrameTask({ FrameTaskType::clientLeave, sessionID });
}

void GameServer::OnRecv(SessionID sessionID, Packet* packet)
{
	if (!_isGameRunning.load())
	{
		delete packet;
		ReleaseContentRef(sessionID);
		return;
	}

	std::shared_ptr<JobQueue> jobQueue;
	{
		std::shared_lock lock(_jobQueuesMutex);
		auto it = _sessionJobQueues.find(sessionID);
		if (it == _sessionJobQueues.end())
		{
			delete packet;
			ReleaseContentRef(sessionID);
			return;
		}
		jobQueue = it->second;
	}

	jobQueue->Post([this, sessionID, pkt = std::shared_ptr<Packet>(packet)]()
	{
		_packetProc.Dispatch(sessionID, pkt.get());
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

		// 타임슬라이스 64ms — 초과 시 JobQueue가 GlobalQueue 끝에 재등록(선점)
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

void GameServer::ProcessFrameTask(const FrameTask& task)
{
	switch (task.type)
	{
	case FrameTaskType::clientJoin:
		_players[task.sessionID] = std::make_unique<Player>(task.sessionID);
		break;
	case FrameTaskType::clientLeave:
		_players.erase(task.sessionID);
		break;
	}
}

void GameServer::Update(int64_t deltaMs)
{
	(void)deltaMs;
}
