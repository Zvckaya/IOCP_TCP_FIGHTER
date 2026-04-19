#pragma once
#include <stdint.h>

using  PlayerID = uint64_t;

enum Direction
{
	LEFT,
	RIGHT
};

class Player
{
public:
	Player(PlayerID playerID, int x, int y)
		: _playerID(playerID), posX(x), posY(y), dir(RIGHT), hp(100) {}

	PlayerID GetID() const { return _playerID; }


	~Player()
	{

	}

	int       posX;
	int       posY;
	Direction dir;
	int       hp;
	bool      isMoving = false;
	uint8_t   moveDir  = 0;
	int       sectorX  = 0;
	int       sectorY  = 0;

private:
	uint64_t _playerID;
};