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

	_isGameRunning.store(true);
	_contentThread = std::jthread([this](std::stop_token stopToken)
		{
			CreateContentThread(stopToken);
		});
	_frameThread = std::jthread([this](std::stop_token stopToken)
		{
			CreateFrameThread(stopToken);
		});

	if (!IOCPServer::Start(openIp, port, workerThreadCount, runningThreadCount, nagleOption, maxSessionCount))
	{
		Stop();
		return false;
	}

	return true;
}

void GameServer::Stop()
{
	IOCPServer::Stop();

	if (!_isGameRunning.exchange(false))
	{
		return;
	}

	_packetQueueCv.notify_all();

	_contentThread.request_stop();
	if (_contentThread.joinable())
	{
		_contentThread = std::jthread();
	}

	_frameThread.request_stop();
	if (_frameThread.joinable())
	{
		_frameThread = std::jthread();
	}

	{
		std::lock_guard<std::mutex> lock(_packetQueueMutex);
		while (!_packetQueue.empty())
		{
			_packetQueue.pop();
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
}

bool GameServer::OnConnectionRequest(std::string_view ip, uint16_t port)
{
	(void)ip;
	(void)port;
	return true;
}

void GameServer::OnClientJoin(SessionID sessionID)
{
	EnqueueFrameTask({ FrameTaskType::clientJoin, sessionID });
}

void GameServer::OnClientLeave(SessionID sessionID)
{
	EnqueueFrameTask({ FrameTaskType::clientLeave, sessionID });
}

void GameServer::OnRecv(SessionID sessionID, Packet* packet)
{
	EnqueuePacketTask(sessionID, std::unique_ptr<Packet>(packet));
}

void GameServer::CreateContentThread(std::stop_token stopToken)
{
	std::queue<PacketTask> localQueue;

	while (true)
	{
		{
			std::unique_lock<std::mutex> lock(_packetQueueMutex);
			_packetQueueCv.wait(lock, [this, &stopToken]()
				{
					return stopToken.stop_requested() || !_packetQueue.empty() || !_isGameRunning.load();
				});

			if (_packetQueue.empty() && (stopToken.stop_requested() || !_isGameRunning.load()))
			{
				break;
			}

			std::swap(localQueue, _packetQueue);
		}

		while (!localQueue.empty())
		{
			PacketTask task = std::move(localQueue.front());
			localQueue.pop();

			int64_t data = 0;
			if (task.packet && task.packet->GetRemainingReadSize() >= static_cast<int>(sizeof(int64_t)))
			{
				*task.packet >> data;
				EnqueueFrameTask({ FrameTaskType::echo, task.sessionID, data });
			}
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

		{
			std::lock_guard<std::mutex> lock(_frameTaskMutex);
			if (!_isGameRunning.load() && _frameTaskQueue.empty())
			{
				break;
			}
		}

		auto elapsed = std::chrono::duration_cast<Ms>(Clock::now() - frameStart);
		if (elapsed < frameDuration)
		{
			std::this_thread::sleep_for(frameDuration - elapsed);
		}

		if (stopToken.stop_requested() && !_isGameRunning.load())
		{
			std::lock_guard<std::mutex> lock(_frameTaskMutex);
			if (_frameTaskQueue.empty())
			{
				break;
			}
		}
	}
}

void GameServer::EnqueuePacketTask(SessionID sessionID, std::unique_ptr<Packet> packet)
{
	{
		std::lock_guard<std::mutex> lock(_packetQueueMutex);
		_packetQueue.push({ sessionID, std::move(packet) });
	}

	_packetQueueCv.notify_one();
}

void GameServer::EnqueueFrameTask(FrameTask task)
{
	std::lock_guard<std::mutex> lock(_frameTaskMutex);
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
	case FrameTaskType::echo:
		{
			Packet response;
			response << task.payload;
			SendPacket(task.sessionID, &response);
		}
		break;
	}
}

void GameServer::Update(int64_t deltaMs)
{
	(void)deltaMs;
}
