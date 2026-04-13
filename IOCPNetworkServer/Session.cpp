#include "Session.h"


void Session::RecvPost()
{
	_recvOverLapped = {};

	WSABUF buf;
	buf.buf = _recvBuffer.GetRearBufferPtr();   // recv는 rear에 씀
	buf.len = static_cast<ULONG>(_recvBuffer.DirectEnqueueSize());

	if (buf.len == 0) return;

	DWORD flags = 0;
	DWORD cbTransferred = 0;
	int rc = WSARecv(_sock, &buf, 1, &cbTransferred, &flags, &_recvOverLapped, nullptr);
	if (rc == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
	{
		//실제 에러 ioCount 감소 
	}
}

void Session::SendPost()
{
	if (_isSending) return;

	int sendSize = _sendBuffer.DirectDequeueSize();
	if (sendSize == 0) return;

	_isSending = true;
	_sendOverLapped = {};

	WSABUF buf;
	buf.buf = _sendBuffer.GetFrontBufferPtr();  
	buf.len = static_cast<ULONG>(sendSize);

	DWORD flags = 0;
	DWORD cbTransferred = 0;
	int rc = WSASend(_sock, &buf, 1, &cbTransferred, flags, &_sendOverLapped, nullptr);
	if (rc == SOCKET_ERROR && WSAGetLastError() != WSA_IO_PENDING)
	{
		_isSending = false;
	
	}
}
