#include "GameServer.h"
#include <chrono>

GameServer::~GameServer()
{
	Stop();
}

bool GameServer::Start(std::optional<std::string_view> openIp, uint16_t port,
	int workerThreadCount, int runningThreadCount,
	bool nagleOption, int maxSessionCount)
{
	if (_isGameRunning.load())
	{
		return false;
	}

	if (!IOCPServer::Start(openIp, port, workerThreadCount, runningThreadCount, nagleOption, maxSessionCount))
	{
		return false;
	}

	_isGameRunning.store(true);
	_immediateThread = std::jthread([this](std::stop_token stopToken)
		{
			CreateImmediateThread(stopToken);
		});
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

	_immediateThread.request_stop();
	_immediateTaskCv.notify_all();
	if (_immediateThread.joinable())
	{
		_immediateThread = std::jthread();
	}

	_frameThread.request_stop();
	if (_frameThread.joinable())
	{
		_frameThread = std::jthread();
	}

	{
		std::lock_guard<std::mutex> lock(_immediateTaskMutex);
		while (!_immediateTaskQueue.empty())
		{
			_immediateTaskQueue.pop();
		}
	}

	{
		std::lock_guard<std::mutex> lock(_frameTaskMutex);
		while (!_frameTaskQueue.empty())
		{
			_frameTaskQueue.pop();
		}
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
	{
		return;
	}

	EnqueueFrameTask({ FrameTaskType::clientJoin, sessionID });
}

void GameServer::OnClientLeave(SessionID sessionID)
{
	if (!_isGameRunning.load())
	{
		return;
	}

	EnqueueFrameTask({ FrameTaskType::clientLeave, sessionID });
}

void GameServer::OnRecv(SessionID sessionID, Packet* packet)
{
	if (!_isGameRunning.load())
	{
		delete packet;
		return;
	}

	EnqueueImmediateTask(sessionID, std::unique_ptr<Packet>(packet));
}

void GameServer::CreateImmediateThread(std::stop_token stopToken)
{
	std::queue<ImmediateTask> localQueue;

	while (true)
	{
		{
			std::unique_lock<std::mutex> lock(_immediateTaskMutex);
			_immediateTaskCv.wait(lock, [this, &stopToken]()
				{
					return stopToken.stop_requested() || !_immediateTaskQueue.empty();
				});

			if (stopToken.stop_requested())
			{
				break;
			}

			std::swap(localQueue, _immediateTaskQueue);
		}

		while (!localQueue.empty())
		{
			ProcessImmediateTask(std::move(localQueue.front()));
			localQueue.pop();
		}
	}
}

void GameServer::CreateFrameThread(std::stop_token stopToken)
{
	using Clock = std::chrono::steady_clock;
	using Ms = std::chrono::milliseconds;

	const Ms frameDuration(1000 / FRAME_RATE);
	std::queue<FrameTask> localQueue;
	auto prevTime = Clock::now();

	while (true)
	{
		auto frameStart = Clock::now();
		int64_t deltaMs = std::chrono::duration_cast<Ms>(frameStart - prevTime).count();
		prevTime = frameStart;

		{
			std::lock_guard<std::mutex> lock(_frameTaskMutex);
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
		{
			std::this_thread::sleep_for(frameDuration - elapsed);
		}

		if (stopToken.stop_requested())
		{
			break;
		}
	}
}

void GameServer::EnqueueFrameTask(FrameTask task)
{
	if (!_isGameRunning.load())
	{
		return;
	}

	std::lock_guard<std::mutex> lock(_frameTaskMutex);
	_frameTaskQueue.push(std::move(task));
}

void GameServer::EnqueueImmediateTask(SessionID sessionID, std::unique_ptr<Packet> packet)
{
	if (!_isGameRunning.load())
	{
		return;
	}

	{
		std::lock_guard<std::mutex> lock(_immediateTaskMutex);
		_immediateTaskQueue.push({ sessionID, std::move(packet) });
	}

	_immediateTaskCv.notify_one();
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

void GameServer::ProcessImmediateTask(ImmediateTask&& task)
{
	if (!task.packet)
	{
		return;
	}

	if (task.packet->GetRemainingReadSize() >= static_cast<int>(sizeof(int64_t)))
	{
		int64_t data = 0;
		*task.packet >> data;

		Packet response;
		response << data;
		SendPacket(task.sessionID, &response);
	}
}

void GameServer::Update(int64_t deltaMs)
{
	(void)deltaMs;
}
