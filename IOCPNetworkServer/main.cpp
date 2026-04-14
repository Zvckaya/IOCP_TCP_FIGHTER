
#include "ServerConfig.h"
#include "GameServer.h"

GameServer gameServer;



int main()
{
	gameServer.Start(std::nullopt,PORT,16,8,false,20000);

	while (true)
	{
		if(std::cin.get());
	}
}

