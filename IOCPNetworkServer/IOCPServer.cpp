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

		if (&session->_recvOverLapped==overlapped) //recv
		{
			session->_recvBuffer.MoveRear(cbTransferredBytes);

			int directSize = session->_recvBuffer.DirectDequeueSize();

			if (cbTransferredBytes <= directSize)
			{
				session->_sendBuffer.Enqueue(session->_recvBuffer.GetFrontBufferPtr(), cbTransferredBytes);
			}
			else {

				session->_sendBuffer.Enqueue(session->_recvBuffer.GetFrontBufferPtr(), directSize);
				session->_sendBuffer.Enqueue(session->_recvBuffer.GetBufferStartPtr(), cbTransferredBytes-directSize);
			}
			session->_recvBuffer.MoveFront(cbTransferredBytes);

			session->ReleaseRef();


			//踰꾪띁 蹂듭궗 ?묒뾽 
			session->SendPost();
			session->RecvPost();

			session->ReleaseRef();

			//io 愿???묒뾽 
			OnRecv(session->GetSessionID(),nullptr);

			
		}
		else if (&session->_sendOverLapped == overlapped) //send
		{
			session->_sendBuffer.MoveFront(cbTransferredBytes);
			session->_isSending = false;


			
			if (session->_sendBuffer.GetUseSize() > 0)
				session->SendPost();

			session->ReleaseRef();


		}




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
		session.ReturnIndex = [this,slotIndex]() {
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
		
		OnClientJoin(slotIndex);

	}
}

void IOCPServer::Stop()
{
}



