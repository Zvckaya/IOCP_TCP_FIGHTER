#include "GameServer.h"

bool GameServer::OnConnectionRequest(std::string_view ip, uint16_t port)
{
	return true;
}

void GameServer::OnClientJoin(SessionID sessionID)
{
	//std::cout << sessionID << "Á¢¼Ó\n";

}

void GameServer::OnClientLeave(SessionID sessionID)
{
	//std::cout << sessionID << "ÅðÀå\n";
}

void GameServer::OnRecv(SessionID sessionID, CPacket* packet)
{
	//std::cout << sessionID << "\n";
}