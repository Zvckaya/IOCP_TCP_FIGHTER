#pragma once

#include "ServerConfig.h"
#include "RingBuffer.h"

#include <winsock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "Ws2_32.lib")

class Session
{
public:

	Session() :_playerId(0), _recvBuffer(BUFFERSIZE), _sendBuffer(BUFFERSIZE)
	{ }

	~Session()
	{
	}
	
	void SetSocket(SOCKET sock) { _sock = sock; }
	void SetSessionID(int id)   { _playerId = id; }
	SOCKET GetSocket()    const { return _sock; }
	int    GetSessionID() const { return _playerId; }

	void RecvPost();
	void SendPost();

	OVERLAPPED _recvOverLapped;
	OVERLAPPED _sendOverLapped;

	RingBuffer _recvBuffer;
	RingBuffer _sendBuffer;

	std::atomic <bool> _isSending = false;

private:
	unsigned int _playerId;
	SOCKET _sock = INVALID_SOCKET;
	
};
