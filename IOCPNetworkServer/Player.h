#pragma once
#include <atomic>
#include <stdint.h>

using PlayerID = uint64_t;

enum Direction { LEFT, RIGHT };

class Player
{
public:
    Player(PlayerID playerID, int x, int y)
        : _playerID(playerID), posX(x), posY(y),
          dir(RIGHT), hp(100), isMoving(false), moveDir(0),
          sectorX(0), sectorY(0),isDead(false) {}

    PlayerID GetID() const { return _playerID; }

    std::atomic<uint64_t> lastRecvTime{ 0 };
    std::atomic<int>     posX;
    std::atomic<int>     posY;
    Direction            dir;
    int                  hp;
    std::atomic<bool>    isMoving;
    std::atomic<uint8_t> moveDir;
    int                  sectorX;
    int                  sectorY;
    bool                 isDead;

private:
    uint64_t _playerID;
};
