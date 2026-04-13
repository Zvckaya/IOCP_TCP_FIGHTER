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
	{
	}

	~Session()
	{
	}


private:
	unsigned int _playerId; //플레이어 고유 id
	SOCKET _sock;

	OVERLAPPED _recvOverLapped; //recv 오버랩
	OVERLAPPED _sendOverLapped; //send 오버랩

	RingBuffer _recvBuffer;	//send,recv 버퍼 
	RingBuffer _sendBuffer;

	bool _isSending = false;
};
