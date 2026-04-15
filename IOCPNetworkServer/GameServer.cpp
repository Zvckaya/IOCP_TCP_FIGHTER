#include "GameServer.h"

bool GameServer::OnConnectionRequest(std::string_view ip, uint16_t port)
{
	return true;
}
void GameServer::OnClientJoin(SessionID sessionID)
{
	Player* p = new Player(sessionID);
	_players[sessionID] = p;
}

void GameServer::OnClientLeave(SessionID sessionID)
{
	auto it = _players.find(sessionID);
	if (it != _players.end())
	{
		delete it->second;
		_players.erase(it);
	}
}

void GameServer::OnRecv(SessionID sessionID, Packet* packet)
{
	// recv 패킷에서 8바이트 읽기
	int64_t data;
	*packet >> data;

	// 같은 데이터로 응답 패킷 생성 후 에코
	Packet response;
	response << data;

	SendPacket(sessionID, &response);
}
