#pragma once
#include <cstdint>
#include <stack>
#include <array>
#include <string>
#include <string_view>

#include <winsock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "Ws2_32.lib")


#include "Session.h"
#include "ServerConfig.h"


class CPacket;
using SessionID = uint64_t;

class IOCPServer
{
public:
    IOCPServer()          = default;
    virtual ~IOCPServer() = default;

    IOCPServer(const IOCPServer&)            = delete;
    IOCPServer& operator=(const IOCPServer&) = delete;

    bool Start(std::string_view openIp, uint16_t port,
               int workerThreadCount, int runningThreadCount,
               bool nagleOption, int maxSessionCount);

    void Stop();

    int  GetSessionCount()  const;
    int  GetAcceptTPS()     const;
    int  GetRecvTPS()       const;
    int  GetSendTPS()       const;

    bool SendPacket(SessionID sessionID, CPacket* packet);
    bool Disconnect(SessionID sessionID);

    virtual bool OnConnectionRequest(std::string_view ip, uint16_t port) = 0;
    virtual void OnClientJoin(SessionID sessionID)                        = 0;
    virtual void OnClientLeave(SessionID sessionID)                       = 0;
    virtual void OnRecv(SessionID sessionID, CPacket* packet)             = 0;
    virtual void OnError(int errorCode, const wchar_t* message)           = 0;

private:
    HANDLE _hIOCP;
    SOCKET _listnenSock;
    std::array<Session, MAXSESSIONSIZE> _sessions;
    std::stack<int> _emptySlot;
};
