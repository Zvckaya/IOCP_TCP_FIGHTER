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
#include <unordered_map>
#include <queue>
#include <chrono>

#include <winsock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "Ws2_32.lib")


#include "Session.h"
#include "ServerConfig.h"
#include "Packet.h"


using SessionID = uint64_t;

struct PacketTask
{
    SessionID sessionID;
    Packet*   packet;
};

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

    bool SendPacket(SessionID sessionID, Packet* packet);
    bool Disconnect(SessionID sessionID);

    //int  GetSessionCount()  const;
    //int  GetAcceptTPS()     const;
    //int  GetRecvTPS()       const;
    //int  GetSendTPS()       const;

protected:


    virtual bool OnConnectionRequest(std::string_view ip, uint16_t port) = 0;
    virtual void OnClientJoin(SessionID sessionID)                        = 0;
    virtual void OnClientLeave(SessionID sessionID)                       = 0;
    virtual void OnRecv(SessionID sessionID, Packet* packet)              = 0;
    virtual void OnUpdate(int64_t deltaMs) {}
    //virtual void OnError(int errorCode, const wchar_t* message)           = 0;


private:
    void CreateWorkerThread();
    void CreateAcceptThread();
    void CreateContentThread();

    HANDLE _hIOCP = nullptr;
    SOCKET _listenSock = INVALID_SOCKET;

    bool offNagle = false;

    std::array<Session, MAXSESSIONSIZE> _sessions;
    std::atomic<uint64_t> _generationCnt = 1;

    std::mutex _emptyLock;
    std::stack<int> _emptySlot; 
    


    std::queue<PacketTask> _packetQueue;
    std::mutex             _queueMutex;

    std::vector<std::jthread> _workerThreads;
    std::jthread              _acceptThread;
    std::jthread              _contentThread;

    std::atomic<int> disconnectError = 0;

};
