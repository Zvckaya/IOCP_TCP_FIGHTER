#include "Session.h"


void Session::RecvPost()
{
	_recvOverLapped = {};

	int freeSize   = _recvBuffer.GetFreeSize();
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

	DWORD flags = 0;
	DWORD cbTransferred = 0;
	int rc = WSARecv(_sock, bufs, bufCount, &cbTransferred, &flags, &_recvOverLapped, nullptr);
	if (rc == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
	{
		// 실제 에러 → 호출부에서 ioCount 감소 후 세션 정리
	}
}

void Session::SendPost()
{
	bool expected = false;
	if (!_isSending.compare_exchange_strong(expected, true))
		return;

	int totalSize  = _sendBuffer.GetUseSize();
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

	DWORD flags = 0;
	DWORD cbTransferred = 0;
	int rc = WSASend(_sock, bufs, bufCount, &cbTransferred, flags, &_sendOverLapped, nullptr);
	if (rc == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
	{
		_isSending = false;
		// 실제 에러 → 호출부에서 ioCount 감소 후 세션 정리
	}
}
