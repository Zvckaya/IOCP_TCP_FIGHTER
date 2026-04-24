#pragma once
#include <cstdint>

//³×Æ®¿öÅ© 
constexpr int BUFFERSIZE = 20000;
constexpr int MAXSESSIONSIZE = 20000;
constexpr uint16_t PORT = 20601;
constexpr int MAXPAYLOAD = 1000;
constexpr int FRAME_RATE = 50;
constexpr int PACKET_POOL_SIZE = 30000;
constexpr int TLS_CACHE_BATCH = 32;
constexpr int dfPACKET_CODE       = 0x89;
constexpr int PACKET_HEADER_SIZE  = 3;


// ÄÁÅÙÃ÷ 
constexpr int dfRANGE_MOVE_TOP = 0;
constexpr int dfRANGE_MOVE_LEFT = 0;
constexpr int dfRANGE_MOVE_RIGHT = 6400;
constexpr int dfRANGE_MOVE_BOTTOM = 6400;

constexpr int dfATTACK1_RANGE_X = 80;
constexpr int dfATTACK2_RANGE_X = 90;
constexpr int dfATTACK3_RANGE_X = 100;
constexpr int dfATTACK1_RANGE_Y = 10;
constexpr int dfATTACK2_RANGE_Y = 10;
constexpr int dfATTACK3_RANGE_Y = 20;

constexpr int dfATTACK1_DAMAGE = 1;
constexpr int dfATTACK2_DAMAGE = 2;
constexpr int dfATTACK3_DAMAGE = 3;


constexpr int dfSPEED_PLAYER_X = 3;	// 3   50fps
constexpr int dfSPEED_PLAYER_Y = 2;	// 2   50fps
constexpr int dfSYNC_RANGE     = 50;

constexpr uint64_t dfNETWORK_PACKET_RECV_TIMEOUT = 30000;

constexpr int SECTOR_SIZE    = 150;
constexpr int SECTOR_COUNT_X = dfRANGE_MOVE_RIGHT  / SECTOR_SIZE;
constexpr int SECTOR_COUNT_Y = dfRANGE_MOVE_BOTTOM / SECTOR_SIZE;
