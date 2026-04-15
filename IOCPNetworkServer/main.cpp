
#include "ServerConfig.h"
#include "GameServer.h"
#include <iostream>

GameServer gameServer;



int main()
{
	if (!gameServer.Start(std::nullopt, PORT, 16, 8, false, 20000))
	{
		return 1;
	}

	std::cin.get();
	gameServer.Stop();
	return 0;
}

