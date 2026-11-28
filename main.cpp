#include "Server.hpp"

// class Client
// {
// }
//

static bool parsePort(const std::string &s, int &port)
{
	//EMPTY OR TOO LONG
	if (s.empty() || s.size() > 5)
		return false;

	//DIGITS ONLY
	for (size_t i = 0; i < s.size(); i++)
	{
		if (!isdigit(static_cast<unsigned char>(s[i])))
			return false;
	}

	//CONVERT TO INT
	int n = atoi(s.c_str());

	//PORT RANGE
	if (n < 1024 || n > 65535)
		return false;
	port = n;
	return true;
}

static bool miniparser(int ac, char *av[], int &port, std::string &passwd)
{
	//ARGS
	if (ac != 3)
	{
		std::cerr << "usage: ./ircserv <port> <password>" << std::endl;
		return false;
	}

	//PORT
	if (!parsePort(av[1], port))
	{
		std::cerr << "port must be a number between 1024 and 65535" << std::endl;
		return false;
	}

	//PASSWD
	passwd = av[2];
	if (passwd.empty())
	{
		std::cerr << "password cannot be empty" << std::endl;
		return false;
	}
	return true;
}

int main(int ac, char *av[])
{
	int port = 0;
	std::string passwd;

	if (!miniparser(ac, av, port, passwd))
		return 1;

	std::cout << "server will try port :" << port << std::endl;

	// PARSER WILL DELIVER: int=port & string=passwd

	Server server;
	server.init(port, passwd);
	server.loop();
	return 0;
}
