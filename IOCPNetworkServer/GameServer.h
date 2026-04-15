#pragma once
#include "IOCPServer.h"
#include "Player.h"

class GameServer :public IOCPServer
{
public:
    bool OnConnectionRequest(std::string_view ip, uint16_t port) override;
    void OnClientJoin(SessionID sessionID) override;
    void OnClientLeave(SessionID sessionID) override;
    void OnRecv(SessionID sessionID, Packet* packet) override;
    virtual void OnUpdate(int64_t deltaMs) override;
    //void OnError(int errorCode, const wchar_t* message)override;
private:
    std::unordered_map<SessionID, Player*> _players;
};