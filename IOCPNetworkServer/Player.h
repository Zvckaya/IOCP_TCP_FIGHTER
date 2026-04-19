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
	Player(PlayerID playerID):_playerID(playerID),posX(0),posY(0)
	{

	}


	~Player()
	{

	}

	int posX;
	int posY;
	Direction dir;
	int hp;

private:
	uint64_t _playerID;
};