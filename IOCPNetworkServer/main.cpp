
#include <iostream>
#include "ServerConfig.h"



SOCKET listenSocket;



unsigned int WINAPI CreateAcceptThread(void* args)
{
	SOCKET AcceptSocket;

	while (true)
	{
		AcceptSocket = accept(listenSocket, NULL, NULL);
		if (AcceptSocket == INVALID_SOCKET) {
			std::cerr << "accept failed with error" << WSAGetLastError();
			closesocket(listenSocket);
			WSACleanup();
			break;
		}
	}

	return 0;
}

void WSAInitAndListen()
{
	WSADATA wsaData;
	int iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
	if (iResult != NO_ERROR) {
		std::cerr << "WSAStartup failed with error" << WSAGetLastError();
		return;
	}

	listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listenSocket == INVALID_SOCKET) {
		std::cerr << "socket failed with error" << WSAGetLastError();
		WSACleanup();
		return;
	}

	sockaddr_in service;
	service.sin_family = AF_INET;
	service.sin_port = htons(27015);
	inet_pton(AF_INET, "127.0.0.1", &service.sin_addr);

	if (bind(listenSocket,
		(SOCKADDR*)&service, sizeof(service)) == SOCKET_ERROR) {
		std::cerr << "bind failed with error " << WSAGetLastError();
		closesocket(listenSocket);
		WSACleanup();
		return;
	}

	if (listen(listenSocket, 1) == SOCKET_ERROR) {
		std::cerr << "listen failed with error" << WSAGetLastError();
		closesocket(listenSocket);
		WSACleanup();
		return;
	}

}


int main()
{

	SOCKET AcceptSocket;

	while (true)
	{
		AcceptSocket = accept(listenSocket, NULL, NULL);
		if (AcceptSocket == INVALID_SOCKET) {
			std::cerr << "accept failed with error" << WSAGetLastError();
			closesocket(listenSocket);
			WSACleanup();
			break;
		}
	}




}

