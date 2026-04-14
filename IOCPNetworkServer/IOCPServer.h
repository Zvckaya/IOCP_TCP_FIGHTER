#pragma once
#include <cstdint>
#include <stack>
#include <array>
#include <vector>
#include <thread>
#include <iostream>
#include <string>
#include <string_view>
#include <optional>
#include <atomic>
#include <mutex>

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

    bool Start(std::optional<std::string_view> openIp, uint16_t port,
               int workerThreadCount, int runningThreadCount,
               bool nagleOption, int maxSessionCount);


    void Stop();

    //모니터링용
    //int  GetSessionCount()  const;
    //int  GetAcceptTPS()     const;
    //int  GetRecvTPS()       const;
    //int  GetSendTPS()       const;

    bool SendPacket(SessionID sessionID, CPacket* packet);
    bool Disconnect(SessionID sessionID);

    virtual bool OnConnectionRequest(std::string_view ip, uint16_t port) = 0;
    virtual void OnClientJoin(SessionID sessionID)                        = 0;
    virtual void OnClientLeave(SessionID sessionID)                       = 0;
    virtual void OnRecv(SessionID sessionID, CPacket* packet)             = 0;
    //virtual void OnError(int errorCode, const wchar_t* message)           = 0;


private:
    void CreateWorkerThread();
    void CreateAcceptThread();

    HANDLE _hIOCP = nullptr;
    SOCKET _listenSock = INVALID_SOCKET;

    bool offNagle = false;

    std::array<Session, MAXSESSIONSIZE> _sessions;
    std::atomic<uint64_t> _generationCnt = 0;

    std::mutex _emptyLock;
    std::stack<int> _emptySlot; 
    


    std::vector<std::jthread> _workerThreads;
    std::jthread _acceptThread;


};
