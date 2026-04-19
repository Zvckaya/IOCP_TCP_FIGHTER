
#include "ServerConfig.h"
#include "GameServer.h"
#include <iostream>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

GameServer gameServer;

int main()
{
	timeBeginPeriod(1);

	if (!gameServer.Start(std::nullopt, PORT, 16, 8, true, 20000))
	{
		timeEndPeriod(1);
		return 1;
	}

	std::cin.get();
	gameServer.Stop();

	timeEndPeriod(1);
	return 0;
}
