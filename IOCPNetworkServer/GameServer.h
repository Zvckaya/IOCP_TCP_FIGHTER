#pragma once
#include "IOCPServer.h"

class GameServer :public IOCPServer
{
public:
    bool OnConnectionRequest(std::string_view ip, uint16_t port) override;
    void OnClientJoin(SessionID sessionID) override;
    void OnClientLeave(SessionID sessionID) override;
    void OnRecv(SessionID sessionID, CPacket* packet) override;
    //void OnError(int errorCode, const wchar_t* message)override;
};