#include "IOCPServer.h"



bool IOCPServer::Start(std::optional<std::string_view> openIp, uint16_t port,
	int workerThreadCount, int runningThreadCount,
	bool nagleOption, int maxSessionCount
)
{

	WSADATA wsaData;
	int iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (iResult != NO_ERROR) {
		std::cerr << "WSAStartup failed with error" << WSAGetLastError();
		return false;
	}


	_hIOCP = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, runningThreadCount);
	if (!_hIOCP)
	{
		std::cerr << "iocp handle create failed with error" << GetLastError();
		return false;
	}



	_listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (_listenSock == INVALID_SOCKET) {
		std::cerr << "socket failed with error" << WSAGetLastError();
		WSACleanup();
		return false;
	}

	sockaddr_in service;
	service.sin_family = AF_INET;
	service.sin_port = htons(port);
	if (!openIp.has_value())
	{
		service.sin_addr.S_un.S_addr = htonl(INADDR_ANY);
	}
	else {
		inet_pton(AF_INET, std::string(*openIp).c_str(), &service.sin_addr);
	}


	if (bind(_listenSock,
		reinterpret_cast<sockaddr*>(&service), sizeof(service)) == SOCKET_ERROR) {
		std::cerr << "bind failed with error " << WSAGetLastError();
		closesocket(_listenSock);
		WSACleanup();
		return false;
	}

	if (listen(_listenSock, SOMAXCONN) == SOCKET_ERROR) {
		std::cerr << "listen failed with error" << WSAGetLastError();
		closesocket(_listenSock);
		WSACleanup();
		return false;
	}


	for (int i = 0; i < maxSessionCount; i++)
	{
		_emptySlot.push(i);
	}


	offNagle = nagleOption;

	_acceptThread = std::jthread([this]()
		{
			CreateAcceptThread();
		});

	for (int j = 0; j < workerThreadCount; j++)
	{
		_workerThreads.emplace_back([this]()
			{
				CreateWorkerThread();
			});
	}

	_contentThread = std::jthread([this]()
		{
			CreateContentThread();
		});

	return true;
}


void IOCPServer::CreateWorkerThread()
{
	while (true)
	{
		LPOVERLAPPED overlapped;
		DWORD cbTransferredBytes = 0;
		Session* session = nullptr;

		bool ret = GetQueuedCompletionStatus(_hIOCP, &cbTransferredBytes, reinterpret_cast<PULONG_PTR>(&session), &overlapped, INFINITE);

		if (session == nullptr && overlapped == nullptr)
		{
			std::cout << "get thread delete\n";
			break;
		}

		if (ret == false || cbTransferredBytes == 0)
		{
			session->Disconnect();
			continue;
		}

		if (&session->_recvOverLapped == overlapped) // recv 완료
		{
			session->_recvBuffer.MoveRear(cbTransferredBytes);

			while (true)
			{
				if (session->_recvBuffer.GetUseSize() < static_cast<int>(sizeof(uint16_t)))
					break;

				uint16_t payloadSize = 0;
				session->_recvBuffer.Peek(reinterpret_cast<char*>(&payloadSize), sizeof(uint16_t));

				if (session->_recvBuffer.GetUseSize() < static_cast<int>(sizeof(uint16_t)) + payloadSize)
					break;

				Packet* packet = new Packet();
				session->_recvBuffer.MoveFront(sizeof(uint16_t)); 

				int directSize = session->_recvBuffer.DirectDequeueSize();
				if (payloadSize <= directSize)
				{
					packet->PutData(session->_recvBuffer.GetFrontBufferPtr(), payloadSize);
				}
				else
				{
					char temp[MAXPAYLOAD];
					memcpy(temp, session->_recvBuffer.GetFrontBufferPtr(), directSize);
					memcpy(temp + directSize, session->_recvBuffer.GetBufferStartPtr(), payloadSize - directSize);
					packet->PutData(temp, payloadSize);
				}
				session->_recvBuffer.MoveFront(payloadSize);

				{
					std::lock_guard lock(_queueMutex);
					_packetQueue.push({ session->GetSessionID(), packet });
				}
			}

			session->RecvPost();
			session->ReleaseRef();
		}
		else if (&session->_sendOverLapped == overlapped) 
		{
			session->_sendBuffer.MoveFront(cbTransferredBytes);
			session->_isSending = false;

			if (session->_sendBuffer.GetUseSize() > 0)
				session->SendPost();

			session->ReleaseRef();
		}
	}
}

void IOCPServer::CreateContentThread()
{
	using Ms   = std::chrono::milliseconds;
	using Clock = std::chrono::steady_clock;

	const int frameMs = 1000 / FRAME_RATE;
	std::queue<PacketTask> localQueue;
	auto prevTime = Clock::now();

	while (true)
	{
		auto frameStart = Clock::now();

		auto diffPrev = frameStart - prevTime;
		int64_t deltaMs = std::chrono::duration_cast<Ms>(diffPrev).count();
		prevTime = frameStart;

		{
			std::lock_guard lock(_queueMutex);
			std::swap(localQueue, _packetQueue);
		}

		while (!localQueue.empty())
		{
			PacketTask task = localQueue.front();
			localQueue.pop();
			OnRecv(task.sessionID, task.packet);
			delete task.packet;
		}

		OnUpdate(deltaMs);

		auto diffFrame = Clock::now() - frameStart;
		int64_t elapsedMs = std::chrono::duration_cast<Ms>(diffFrame).count();
		if (elapsedMs < frameMs)
			std::this_thread::sleep_for(Ms(frameMs - static_cast<int>(elapsedMs)));
	}
}

void IOCPServer::CreateAcceptThread()
{
	sockaddr_in clientAddr;
	int addrLen = sizeof(clientAddr);
	char clientIp[16];

	while (true)
	{
		SOCKET clientSock = accept(_listenSock, reinterpret_cast<sockaddr*>(&clientAddr), &addrLen);

		if (clientSock == INVALID_SOCKET)
		{
			int err = WSAGetLastError();
			if (err == WSAENOTSOCK || err == WSAEINVAL || err == WSAEINTR)
				break;

			std::cerr << "accept failed with error: " << err << "\n";
			continue;
		}

		inet_ntop(AF_INET, &clientAddr.sin_addr, clientIp, sizeof(clientIp));
		uint16_t clientPort = ntohs(clientAddr.sin_port);

		if (!OnConnectionRequest(clientIp, clientPort))
		{
			closesocket(clientSock);
			continue;
		}

		int slotIndex = -1;
		{
			std::lock_guard<std::mutex> lock(_emptyLock);
			if (!_emptySlot.empty())
			{
				slotIndex = _emptySlot.top();
				_emptySlot.pop();
			}
		}

		if (slotIndex == -1)
		{
			std::cerr << "session slot full, rejecting client\n";
			closesocket(clientSock);
			continue;
		}

		Session& session = _sessions[slotIndex];
		uint64_t generation = _generationCnt.fetch_add(1);
		uint64_t sessionID = (generation << 16) | slotIndex;
		session.SetSocket(clientSock);
		session.SetSessionID(sessionID);
		session.ReturnIndex = [this, slotIndex]() {
			std::lock_guard lock(_emptyLock);
			_emptySlot.push(slotIndex);
		};

		int optVal = 1;
		if (offNagle)
		{
			setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY,
				reinterpret_cast<const char*>(&optVal), sizeof(optVal));
		}

		setsockopt(clientSock, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&optVal), sizeof(optVal));

		session._ioCount++;

		if (!CreateIoCompletionPort(reinterpret_cast<HANDLE>(clientSock), _hIOCP,
			reinterpret_cast<ULONG_PTR>(&session), 0))
		{
			std::cerr << "CreateIoCompletionPort associate failed: " << GetLastError() << "\n";
			session._ioCount--;
			closesocket(clientSock);
			std::lock_guard<std::mutex> lock(_emptyLock);
			_emptySlot.push(slotIndex);
			continue;
		}

		session.RecvPost();
		OnClientJoin(sessionID);
	}
}

void IOCPServer::Stop()
{
}


bool IOCPServer::SendPacket(SessionID sessionID, Packet* packet)
{
	uint16_t slotIndex  = static_cast<uint16_t>(sessionID & 0xFFFF);
	uint64_t generation = sessionID >> 16;

	Session& session = _sessions[slotIndex];

	if ((session.GetSessionID() >> 16) != generation)
	{
		disconnectError.fetch_add(1)
		return false;
	}

	packet->EncodeHeader();
	session._sendBuffer.Enqueue(packet->GetBufferPtr(), packet->GetDataSize());
	session.SendPost();

	return true;
}
