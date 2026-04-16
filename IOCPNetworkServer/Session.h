#pragma once

#include "ServerConfig.h"
#include "RingBuffer.h"
#include <functional>
#include <mutex>
#include <winsock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "Ws2_32.lib")


using SessionID = uint64_t;

class Session
{
public:

	Session() :_playerId(0)
	{ }

	~Session()
	{
	}
	
	void SetSocket(SOCKET sock) { _sock = sock; }
	void SetSessionID(SessionID id)   { _playerId = id; }
	SOCKET GetSocket()    const { return _sock; }
	SessionID    GetSessionID() const { return _playerId; }

	void Clear();
	void AddContentRef() { _ioCount.fetch_add(1); }
	void ReleaseRef(); //ioCount 감소처리
	void Disconnect(); //실제 disconnect

	void RecvPost();
	void SendPost();
	bool TryEnqueueSend(const char* data, int size);
	bool CompleteSend(int transferredBytes);

	std::function<void()> ReturnIndex;
	std::function<void(SessionID)> OnSessionReleased;
	std::function<void()> OnSessionCleared;

	OVERLAPPED _recvOverLapped;
	OVERLAPPED _sendOverLapped;

	RingBuffer _recvBuffer;
	RingBuffer _sendBuffer;

	std::atomic <bool> _isSending = false;
	std::atomic<int> _ioCount = 0;
	std::atomic<bool> _isDisconnected = false;
	SOCKET _sock = INVALID_SOCKET;
private:
	SessionID _playerId;
	std::mutex _sendLock;
	
};
