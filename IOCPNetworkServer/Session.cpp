#include "Session.h"
#include <utility>

void Session::RecvPost()
{
	_recvOverLapped = {};

	int freeSize = _recvBuffer.GetFreeSize();
	int directSize = _recvBuffer.DirectEnqueueSize();

	WSABUF bufs[2];
	DWORD  bufCount = 1;

	bufs[0].buf = _recvBuffer.GetRearBufferPtr();

	if (freeSize <= directSize)
	{
		bufs[0].len = static_cast<ULONG>(freeSize);
	}
	else
	{
		bufs[0].len = static_cast<ULONG>(directSize);
		bufs[1].buf = _recvBuffer.GetBufferStartPtr();
		bufs[1].len = static_cast<ULONG>(freeSize - directSize);
		bufCount = 2;
	}

	_ioCount.fetch_add(1);

	DWORD flags = 0;
	DWORD cbTransferred = 0;
	int rc = WSARecv(_sock, bufs, bufCount, &cbTransferred, &flags, &_recvOverLapped, nullptr);
	if (rc == SOCKET_ERROR)
	{
		int err = WSAGetLastError();
		if (err != WSA_IO_PENDING)
		{
			Disconnect();
		}
	}
}

void Session::SendPost()
{
	bool needDisconnect = false;
	{
		std::lock_guard<std::mutex> lock(_sendLock);

		bool expected = false;
		if (!_isSending.compare_exchange_strong(expected, true))
			return;

		int totalSize = _sendBuffer.GetUseSize();
		if (totalSize == 0)
		{
			_isSending = false;
			return;
		}

		int directSize = _sendBuffer.DirectDequeueSize();

		_sendOverLapped = {};

		WSABUF bufs[2];
		DWORD  bufCount = 1;

		bufs[0].buf = _sendBuffer.GetFrontBufferPtr();

		if (totalSize <= directSize)
		{
			bufs[0].len = static_cast<ULONG>(totalSize);
		}
		else
		{
			bufs[0].len = static_cast<ULONG>(directSize);
			bufs[1].buf = _sendBuffer.GetBufferStartPtr();
			bufs[1].len = static_cast<ULONG>(totalSize - directSize);
			bufCount = 2;
		}

		_ioCount.fetch_add(1);

		DWORD flags = 0;
		DWORD cbTransferred = 0;
		int rc = WSASend(_sock, bufs, bufCount, &cbTransferred, flags, &_sendOverLapped, nullptr);
		if (rc == SOCKET_ERROR)
		{
			int err = WSAGetLastError();
			if (err != WSA_IO_PENDING)
				needDisconnect = true;
		}
	}

	if (needDisconnect)
		Disconnect();
}

bool Session::TryEnqueueSend(SessionID ownerSessionID, const char* data, int size)
{
	std::lock_guard<std::mutex> lock(_sendLock);

	if (GetSessionID() != ownerSessionID || _isDisconnected.load() || _sock == INVALID_SOCKET)
	{
		return false;
	}
	if (_sendBuffer.GetFreeSize() < size)
	{
		return false;
	}

	if (_sendBuffer.Enqueue(data, size) != size)
	{
		return false;
	}

	return true;
}

bool Session::CompleteSend(int transferredBytes)
{
	std::lock_guard<std::mutex> lock(_sendLock);

	_sendBuffer.MoveFront(transferredBytes);
	_isSending = false;
	return _sendBuffer.GetUseSize() > 0;
}

void Session::Clear()
{
	auto returnIndex = std::move(ReturnIndex);
	auto onSessionReleased = std::move(OnSessionReleased);
	auto onSessionCleared = std::move(OnSessionCleared);
	SessionID releasedSessionID = _playerId.load(std::memory_order_acquire);

	_playerId.store(0, std::memory_order_release);
	_recvBuffer.ClearBuffer();
	{
		std::lock_guard<std::mutex> lock(_sendLock);
		_sendBuffer.ClearBuffer();
		_isSending = false;
	}
	_isDisconnected = false;

	if (onSessionReleased && releasedSessionID != 0)
	{
		onSessionReleased(releasedSessionID);
	}

	if (onSessionCleared)
	{
		onSessionCleared();
	}

	if (returnIndex)
	{
		returnIndex();
	}
}

void Session::ReleaseRef()
{
	if (_ioCount.fetch_sub(1) == 1)
	{
		Clear();
	}
}

void Session::Disconnect()
{
	bool expected = false;
	if (_isDisconnected.compare_exchange_strong(expected, true))
	{
		SOCKET sockToClose = INVALID_SOCKET;
		{
			std::lock_guard<std::mutex> lock(_sendLock);
			sockToClose = _sock;
			_sock = INVALID_SOCKET;
		}

		if (sockToClose != INVALID_SOCKET)
		{
			closesocket(sockToClose);
		}
		ReleaseRef();
	}
	ReleaseRef();
}


