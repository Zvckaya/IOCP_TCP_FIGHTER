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
	
	bool isRecv(LPOVERLAPPED overlapped);
	bool isSend(LPOVERLAPPED overlapped);

	void SetSocket(SOCKET sock) { _sock = sock; }
	void SetSessionID(int id)   { _playerId = id; }
	SOCKET GetSocket()    const { return _sock; }
	int    GetSessionID() const { return _playerId; }

private:
	unsigned int _playerId;
	SOCKET _sock = INVALID_SOCKET;

	OVERLAPPED _recvOverLapped; 
	OVERLAPPED _sendOverLapped; 

	RingBuffer _recvBuffer;	//send,recv ���� 
	RingBuffer _sendBuffer;

	bool _isSending = false;
};
