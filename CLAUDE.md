# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Windows IOCP (Input/Output Completion Ports) network server — a high-performance, asynchronous, event-driven TCP server using the Windows native IOCP API for scalable concurrent client connections.

## Build System

**Visual Studio 2022 (MSVC v143)** — Windows only, no cross-platform build.

- Open `IOCPNetworkServer.sln` in Visual Studio 2022
- Build via `Build > Build Solution` (F7) or via command line:
  ```
  msbuild IOCPNetworkServer.sln /p:Configuration=Debug /p:Platform=x64
  msbuild IOCPNetworkServer.sln /p:Configuration=Release /p:Platform=x64
  ```
- Output: Console application targeting Windows 10 SDK
- Configurations: Debug/Release × Win32/x64

## Architecture (Intended)

IOCP servers on Windows follow a well-established pattern:

1. **Listen socket** — binds and accepts incoming connections
2. **IOCP handle** — created via `CreateIoCompletionPort`; all accepted sockets are associated with it
3. **Worker thread pool** — threads call `GetQueuedCompletionStatus` in a loop to dequeue completed I/O events
4. **Per-socket context** — each client connection has an `OVERLAPPED`-derived struct tracking pending WSASend/WSARecv operations
5. **Async send/recv** — `WSASend`/`WSARecv` post operations; completion is signaled through the IOCP queue

Key Win32 APIs: `WSAStartup`, `WSASocket`, `AcceptEx`, `CreateIoCompletionPort`, `GetQueuedCompletionStatus`, `WSASend`, `WSARecv`.

## Platform Notes

- Windows-only (`Winsock2.h`, `MSWSock.h`, `Windows.h`)
- Link against `Ws2_32.lib`, `Mswsock.lib`
- Unicode character set; SDL checks and conformance mode enabled
