#include "Session.h"


bool Session::isRecv(LPOVERLAPPED overlapped)
{
	if (overlapped == &_recvOverLapped)
	{
		return true;
	}
	return false;
}


bool Session::isSend(LPOVERLAPPED overlapped)
{
	if (overlapped == &_sendOverLapped)
	{
		return true;
	}
	return false;
}