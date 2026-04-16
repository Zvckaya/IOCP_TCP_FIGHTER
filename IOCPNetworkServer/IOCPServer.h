#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stack>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <winsock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "Ws2_32.lib")

#include "Packet.h"
#include "ServerConfig.h"
#include "Session.h"

using SessionID = uint64_t;

class IOCPServer
{
public:
    IOCPServer()          = default;
    virtual ~IOCPServer();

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
    bool ReleaseContentRef(SessionID sessionID);

private:
    void CreateWorkerThread();
    void CreateAcceptThread(std::stop_token stopToken);
    void WaitForSessionDrain();
    Session* FindSession(SessionID sessionID);

    HANDLE _hIOCP        = nullptr;
    SOCKET _listenSock = INVALID_SOCKET;

    bool offNagle = false;

    std::array<Session, MAXSESSIONSIZE> _sessions;
    std::atomic<uint64_t> _generationCnt = 1;

    std::mutex _emptyLock;
    std::stack<int> _emptySlot;
    std::mutex _drainMutex;
    std::condition_variable _drainCv;

    std::vector<std::jthread> _workerThreads;
    std::jthread              _acceptThread;
    std::atomic<bool>         _isRunning = false;

    std::atomic<int> disconnectError = 0;
};
