#include "IOCPServer.h"
#include <iostream>

IOCPServer::~IOCPServer()
{
	Stop();
}

bool IOCPServer::Start(std::optional<std::string_view> openIp, uint16_t port,
	int workerThreadCount, int runningThreadCount,
	bool nagleOption, int maxSessionCount
)
{
	if (_isRunning.load())
	{
		return false;
	}

	if (maxSessionCount <= 0)
	{
		return false;
	}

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
		CloseHandle(_hIOCP);
		_hIOCP = nullptr;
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
		_listenSock = INVALID_SOCKET;
		CloseHandle(_hIOCP);
		_hIOCP = nullptr;
		WSACleanup();
		return false;
	}

	if (listen(_listenSock, SOMAXCONN_HINT(65535)) == SOCKET_ERROR) {
		std::cerr << "listen failed with error" << WSAGetLastError();
		closesocket(_listenSock);
		_listenSock = INVALID_SOCKET;
		CloseHandle(_hIOCP);
		_hIOCP = nullptr;
		WSACleanup();
		return false;
	}

	{
		std::lock_guard<std::mutex> lock(_emptyLock);
		while (!_emptySlot.empty())
		{
			_emptySlot.pop();
		}

		int cappedSessionCount = (maxSessionCount > MAXSESSIONSIZE) ? MAXSESSIONSIZE : maxSessionCount;
		for (int i = 0; i < cappedSessionCount; i++)
		{
			_emptySlot.push(i);
		}
	}

	offNagle = nagleOption;
	_isRunning.store(true);

	_acceptThread = std::jthread([this](std::stop_token stopToken)
		{
			CreateAcceptThread(stopToken);
		});

	for (int j = 0; j < workerThreadCount; j++)
	{
		_workerThreads.emplace_back([this]()
			{
				CreateWorkerThread();
			});
	}

	return true;
}

Session* IOCPServer::FindSession(SessionID sessionID)
{
	uint16_t slotIndex = static_cast<uint16_t>(sessionID & 0xFFFF);
	if (slotIndex >= MAXSESSIONSIZE)
	{
		return nullptr;
	}

	Session& session = _sessions[slotIndex];
	if (session.GetSessionID() != sessionID)
	{
		return nullptr;
	}

	return &session;
}

bool IOCPServer::ReleaseContentRef(SessionID sessionID)
{
	Session* session = FindSession(sessionID);
	if (session == nullptr)
	{
		return false;
	}

	session->ReleaseRef();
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
			int err = WSAGetLastError();
			session->Disconnect();
			continue;
		}

		if (session->IsRecvOverlapped(overlapped))
		{
			RingBuffer& recvBuffer = session->GetRecvBuffer();
			recvBuffer.MoveRear(cbTransferredBytes);

			while (true)
			{
				if (recvBuffer.GetUseSize() < PACKET_HEADER_SIZE)
					break;

				uint8_t hdr[PACKET_HEADER_SIZE];
				recvBuffer.Peek(reinterpret_cast<char*>(hdr), PACKET_HEADER_SIZE);

				if (hdr[0] != dfPACKET_CODE)
				{
					session->Disconnect();
					break;
				}

				uint8_t payloadSize = hdr[1];
				uint8_t packetType  = hdr[2];

				if (recvBuffer.GetUseSize() < PACKET_HEADER_SIZE + payloadSize)
					break;

				Packet* packet = _packetPool.Alloc();
				packet->Clear();
				packet->SetType(packetType);
				recvBuffer.MoveFront(PACKET_HEADER_SIZE);

				int directSize = recvBuffer.DirectDequeueSize();
				if (payloadSize <= directSize)
				{
					packet->PutData(recvBuffer.GetFrontBufferPtr(), payloadSize);
				}
				else
				{
					char temp[MAXPAYLOAD];
					memcpy(temp, recvBuffer.GetFrontBufferPtr(), directSize);
					memcpy(temp + directSize, recvBuffer.GetBufferStartPtr(), payloadSize - directSize);
					packet->PutData(temp, payloadSize);
				}
				recvBuffer.MoveFront(payloadSize);

				SessionID sessionID = session->GetSessionID();
				session->AddContentRef();
				OnRecv(sessionID, packet);
			}

			session->RecvPost();
			session->ReleaseRef();
		}
		else if (session->IsSendOverlapped(overlapped))
		{
			if (session->CompleteSend(static_cast<int>(cbTransferredBytes)))
				session->SendPost();

			session->ReleaseRef();
		}
	}
}

void IOCPServer::CreateAcceptThread(std::stop_token stopToken)
{
	while (!stopToken.stop_requested())
	{
		sockaddr_in clientAddr = {};
		int addrLen = sizeof(clientAddr);
		char clientIp[16] = {};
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
		session.SetEventHandler({
			.onReturnIndex     = [this, slotIndex]() {
				std::lock_guard lock(_emptyLock);
				_emptySlot.push(slotIndex);
			},
			.onSessionReleased = [this](SessionID releasedSessionID) {
				OnClientLeave(releasedSessionID);
			},
			.onSessionCleared  = [this]() {
				_drainCv.notify_all();
			}
		});

		int opOn = 1;
		int optOff = 0;
		linger lingerOpt{};
		lingerOpt.l_onoff = 1;
		lingerOpt.l_linger = 0;
		if (offNagle)
		{
			setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY,
				reinterpret_cast<const char*>(&opOn), sizeof(opOn));
		}

		setsockopt(clientSock, SOL_SOCKET, SO_LINGER,
			reinterpret_cast<const char*>(&lingerOpt), sizeof(lingerOpt));
		//setsockopt(clientSock, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&optOff), sizeof(optOff));
		//setsockopt(clientSock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&optOff), sizeof(optOff));

		session.AcquireOwnerRef();

		if (!CreateIoCompletionPort(reinterpret_cast<HANDLE>(clientSock), _hIOCP,
			reinterpret_cast<ULONG_PTR>(&session), 0))
		{
			std::cerr << "CreateIoCompletionPort associate failed: " << GetLastError() << "\n";
			session.ReleaseOwnerRef();
			closesocket(clientSock);
			std::lock_guard<std::mutex> lock(_emptyLock);
			_emptySlot.push(slotIndex);
			continue;
		}

		OnClientJoin(sessionID);
		session.RecvPost();
	}
}

void IOCPServer::Stop()
{
	if (!_isRunning.exchange(false))
	{
		return;
	}

	if (_listenSock != INVALID_SOCKET)
	{
		closesocket(_listenSock);
		_listenSock = INVALID_SOCKET;
	}

	_acceptThread.request_stop();
	if (_acceptThread.joinable())
	{
		_acceptThread = std::jthread();
	}

	for (Session& session : _sessions)
	{
		if (session.GetSocket() != INVALID_SOCKET && session.IsConnected())
		{
			session.Disconnect();
		}
	}

	WaitForSessionDrain();

	if (_hIOCP != nullptr)
	{
		for (size_t index = 0; index < _workerThreads.size(); ++index)
		{
			PostQueuedCompletionStatus(_hIOCP, 0, 0, nullptr);
		}
	}

	_workerThreads.clear();

	if (_hIOCP != nullptr)
	{
		CloseHandle(_hIOCP);
		_hIOCP = nullptr;
	}

	WSACleanup();
}

void IOCPServer::WaitForSessionDrain()
{
	std::unique_lock<std::mutex> lock(_drainMutex);
	_drainCv.wait(lock, [this]()
		{
			for (const Session& session : _sessions)
			{
				if (session.HasActiveIO())
				{
					return false;
				}
			}

			return true;
		});
}

bool IOCPServer::SendPacket(SessionID sessionID, Packet* packet)
{
	uint16_t slotIndex = static_cast<uint16_t>(sessionID & 0xFFFF);
	if (slotIndex >= MAXSESSIONSIZE)
		return false;

	Session& session = _sessions[slotIndex];
	session.AddContentRef();

	if (session.GetSessionID() != sessionID)
	{
		session.ReleaseRef();
		return false;
	}

	packet->EncodeHeader();
	bool enqueued = session.TryEnqueueSend(sessionID, packet->GetBufferPtr(), packet->GetDataSize());
	if (enqueued)
		session.SendPost();

	session.ReleaseRef();
	return enqueued;
}

bool IOCPServer::Disconnect(SessionID sessionID)
{
	Session* session = FindSession(sessionID);
	if (session == nullptr)
	{
		return false;
	}

	session->AddContentRef();
	session->Disconnect();
	return true;
}

