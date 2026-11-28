#include "Server.hpp"
#include "Client.hpp"

// cannonical form

Server::Server(): _pass(""), _port(0), _sockfd(-1), _maxFd(-1), _running(false) {}

Server::Server(const Server &other) { *this = other; } 

Server::~Server() {}

Server& Server::operator=(const Server &other)
{
	if (this != &other)
	{
		_sockfd = other._sockfd;
		_port = other._port;
		_pass = other._pass;
	}
	return *this;
}

// getters

std::string Server::get_pass() { return _pass; } 
int			Server::get_port() { return _port; }
int			Server::get_sockfd() { return _sockfd; }

// methods

void Server::init(int port, std::string passwd)
{
	// TODO: init the handler signals!
	
	_port = port;
	_pass = passwd;
	
	std::cout << "port: " << _port << std::endl;
	std::cout << "pass: " << _pass << std::endl;
	
	// AF_INET for ipv4, SOCK_STREAM for TCP connections
	_sockfd = socket(AF_INET, SOCK_STREAM, 0);

	(void)passwd;

	if (_sockfd < 0)
	{
		std::cerr << "! socket error !" << std::endl;
		exit (1);
	}

	// allow immediate port reuse after restart!
	int reuse = 1;
	setsockopt(_sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

	struct sockaddr_in address;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = INADDR_ANY;
	address.sin_port = htons(port);
	
	if (bind(_sockfd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) < 0)
	{
		std::cerr << "! bind error !" << std::endl;
		close(_sockfd);
		exit (1);
	}

	int backlog = 10;

	if (listen(_sockfd, backlog) < 0)
	{
		std::cerr << "! listen error !" << std::endl;
		close(_sockfd);
		exit (1);
	}
}

void Server::loop()
{
	std::cout << "server is listening on :" << _port << std::endl;
	std::cout << "- - - - -" << std::endl;

	FD_ZERO(&_master);
	
	FD_SET(_sockfd, &_master); // add the listening sock to the master set

	_maxFd = _sockfd;
	_running = true;

	// create a running server that handles multiple conns
	while(_running)
	{
		_master_dup = _master;

		int socketCount = select(_maxFd + 1, &_master_dup, NULL, NULL, NULL);
		if (socketCount < 0)
		{
			std::cerr << "! select() failed !" << std::endl;
			break ;
		}
		
		// new connection has arrived to socket 3 -> listen socket
		if (FD_ISSET(_sockfd, &_master_dup))
			new_conn();

		// check existing clients for incoming/receiving cmds or disconnect calls
		for (size_t i = 0; i < _clients.size(); i++)
		{
			int sock = _clients[i];

			// if this sockfd is in the master set, so it want to send messages
			if (FD_ISSET(sock, &_master_dup))
				recv_cmd(i);
			
			// if (!removed)
			// 	i++;
		}
	}

	// stop accepting new conns
	FD_CLR(_sockfd, &_master);
	close(_sockfd);

	// send goodbye message to clients and close sockets
	std::string goodbye = "Server is shutting down. Goodbye\r\n";
	for (long unsigned sock = 0; sock < _clients.size(); sock++ )
	{
		send(sock, goodbye.c_str(), goodbye.size(), MSG_NOSIGNAL);
		FD_CLR(sock, &_master);
		close(sock);
	}
	_clients.clear();
}

void Server::recv_cmd(int i)
{
	int sock = _clients[i];

	char buf[BUFF_SIZE];
	memset(buf, 0, sizeof(buf));

	ssize_t bytesIn = recv(sock, buf, sizeof(buf) - 1, 0);

	// std::cout << "number of bytesIn read: " << bytesIn << std::endl;
	
	if (bytesIn <= 0)
	{
		// disconnect the client
		std::cout << "disconnecting client because bytesIn <= 0" << std::endl;
		close(sock);
		FD_CLR(sock, &_master);
		_clients.erase(_clients.begin() + i);
	}

	else
	{
		// TODO: it needs to handle the proper cmd in the buffer (PRIVMSG, JOIN, etc etc)
		// for now it's just sending messages to everyone else than its own sockfd!
		
		std::string input(buf, bytesIn);

		// std::cout << "input.length(): " << input.length() << std::endl;

		// check if it's quit cmd
		if (!input.empty() && input.length() == 5 && !strncmp(input.c_str(), ":q!", 3))
		{
			close(sock);
			FD_CLR(sock, &_master);
			_clients.erase(_clients.begin() + i);
			std::cout << "client " << sock << " has left the chat" << std::endl;
			std::cout << "- - - - -" << std::endl;

		}

		// otherwise, send message to everyone
		else if (!input.empty() && input.length() > 2)
		{
			std::ostringstream ss;

			ss << "SOCKET #" << sock << " says: " << input ;

			std::string output = ss.str();

			size_t len = output.size();
			char msg[len];
			strcpy(msg, output.c_str());

			// message to server
			std::cout << output;
			std::cout << "- - - - -" << std::endl;

			// message to all other clients/sockfds
			for (long unsigned int i = 0; i < _clients.size(); i++)
			{
				if (_clients[i] != sock)
					send(_clients[i], msg, sizeof(msg), 0);
			}
		}
	}
}

void Server::new_conn()
{
	int cfd = accept(_sockfd, NULL, NULL);
	if (cfd >= 0)
	{
		FD_SET(cfd, &_master);
		_clients.push_back(cfd);
		if (cfd > _maxFd)
			_maxFd = cfd; // here number of clients get's updated

		std::cout << "new client trying to connect, at fd: " << cfd << std::endl;
		// std::cout << "number of clients connected are: " << _clients.size() << std::endl;
		std::cout << "- - - - -" << std::endl;
	}

	// TODO - Parsing Client CMDs
	if (approve_client(cfd) > 0)
	{
		// TODO - if approved Client_CMD, A NEW OBJECT OF CLASS CLIENTS NEEDS TO BE CREATED/INSTANTIATED HERE!
		// this client will receive his cfd, this cfd will identify him inside the backend
		// client needs _user, _nick and, _cfd
		// parameterized constructor: nick, user, cfd, signed/not-signed
		// if (nickname is signed) send 1, otherwise send 0
		// Client user(_nick,_user, cfd, signed-or-not);

		std::cout << "Client accepted on socket " << cfd << std::endl;
	}
	else
	{
		// print in server: client tried to connect but was not accepted
		std::cout << "DEBUG: Client on fd " << cfd << "tried to connected, but it was not accepted" << std::endl;
	}

}


int Server::approve_client(int cfd)
{
	// TODO - simple approve_client() for now, make it better in the future
	
	// `welcometochat()` message, from server to all clients 
	// (at least for debugging!)
	std::string welcome = "Welcome to IRC!\n"
						"Please introduce PASS, NICK and USER\n";
	send(cfd, welcome.c_str(), welcome.size(), 0);

	bool approving = false;

	// new default client created!
	Client client(cfd);

	bool pass, nick, user = false;

	while (!approving)
	{
		char buf[128];
		memset(buf, 0, sizeof(buf));


		ssize_t bytesIn = recv(cfd, buf, sizeof(buf) - 1, 0);
		if (bytesIn < 0)
		{
			std::cerr << "! error on approving client with fd: " << cfd << std::endl;
			exit (1);
		}
		else
		{
			std::string input(buf, bytesIn);

			if (!strncmp(input.c_str(), "PASS ", 5))
			{
				std::cout << "PASS accepted from cfd " << cfd << std::endl;
				pass = true;
			}
			if (!strncmp(input.c_str(), "NICK ", 5))
			{
				std::cout << "NICK accepted from cfd " << cfd << std::endl;
				client.setNick("nice_nick");
				nick = true;
			}
			if (!strncmp(input.c_str(), "USER ", 5))
			{
				std::cout << "USER accepted from cfd " << cfd << std::endl;
				client.setUser("nice_user");
				user = true;
			}
			if (pass && nick && user)
			{
				std::cout << "from approve_client(), approved! " << std::endl;
				std::cout << "from client object, NICK: " << client.getNick()  << std::endl;
				std::cout << "from client object, USER: " << client.getUser()  << std::endl;
				return cfd;
			}
		}

	}

	return cfd;
}
