#include "Server.hpp"
#include "Client.hpp"

// cannonical form

Server::Server(): _pass(""), _port(0), _sockfd(-1), _commands(buildCommands()), _maxFd(-1), _running(false) {}

Server::Server(const Server &other) : _commands(buildCommands()) { *this = other; }

Server::~Server() { freeCommands(_commands); }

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

// _clientMap is keyed by fd, so finding a client by nick means walking the map.
// used by PRIVMSG (who is the receiver?). nicks are not unique, so with
// duplicates this returns the first match (lowest fd)
Client* Server::find_by_nick(const std::string& nick)
{
	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
		if (!it->second.getNick().empty() && it->second.getNick() == nick)
			return &it->second;
	}
	return NULL;
}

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
		for (int i = 0; i < static_cast<int>(_clients.size()); i++)
		{
			int sock = _clients[i];

			// if this sockfd is in the master set, so it want to send messages
			if (FD_ISSET(sock, &_master_dup) && recv_cmd(i))
				i--; // client at i was erased, the next one slid into its slot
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

// closes the client at index i of _clients and forgets everything about it.
// callers must not use index i (or the Client reference) afterwards
void Server::disconnect(int i)
{
	int sock = _clients[i];

	std::cout << "client " << sock << " has left" << std::endl;
	std::cout << "- - - - -" << std::endl;
	close(sock);
	FD_CLR(sock, &_master);
	_clientMap.erase(sock);
	_clients.erase(_clients.begin() + i);
}

// reads whatever the client sent, splits it in lines and executes each one
bool Server::recv_cmd(int i)
{
	int sock = _clients[i];
	Client& client = _clientMap[sock];

	char buf[BUFF_SIZE];
	ssize_t bytesIn = recv(sock, buf, sizeof(buf), 0);

	if (bytesIn <= 0)
	{
		disconnect(i);
		return true;
	}

	// a line can arrive in pieces (or several lines at once), so keep a buffer
	client.getBuf().append(buf, bytesIn);

	size_t pos;
	while ((pos = client.getBuf().find('\n')) != std::string::npos)
	{
		std::string line = client.getBuf().substr(0, pos);
		client.getBuf().erase(0, pos + 1);

		exec_line(client, line);

		if (client.getQuit())
		{
			disconnect(i);
			return true;
		}
	}
	return false;
}

// sends one IRC line (adds the \r\n) straight to a socket.
// TODO: should go through an output buffer + select() write set (see README)
static void reply(int fd, const std::string& msg)
{
	std::string out = msg + "\r\n";
	send(fd, out.c_str(), out.size(), MSG_NOSIGNAL);
}

// the old chat: a registered client that types something that is not a command
// ("hello everyone") sends it to every other registered client.
// unregistered clients are skipped on purpose, they haven't given the password
void Server::broadcast(Client& from, const std::string& text)
{
	std::string msg = text;
	while (!msg.empty() && (msg[msg.size() - 1] == '\r' || msg[msg.size() - 1] == '\n'))
		msg.erase(msg.size() - 1);

	std::ostringstream ss;
	ss << "SOCKET #" << from.getFd() << " says: " << msg;
	std::string out = ss.str();

	// message to the server terminal
	std::cout << out << std::endl;
	std::cout << "- - - - -" << std::endl;

	// message to all other registered clients
	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
		if (it->first != from.getFd() && it->second.getSigned())
			reply(it->first, out);
	}
}

// gets ONE complete line (no \n) from a client and:
//   1. parseLine splits it into cmd + args
//   2. unknown cmd (not in _commands)      -> registered client: broadcast chat / otherwise 421
//   3. cmd the client may not use (hasCmd) -> 451 not registered / 462 already registered
//   4. otherwise runs _commands[cmd]->execute(...)
//   5. if PASS+NICK+USER are now all done, registers the client (001)
void Server::exec_line(Client& client, const std::string& line)
{
	std::string cmd;
	Args args;

	if (!parseLine(line, cmd, args))
		return ; // empty line

	CmdMap::iterator it = _commands.find(cmd);
	if (it == _commands.end())
	{
		if (client.getSigned())
			return broadcast(client, line);
		return reply(client.getFd(), "421 " + cmd + " :Unknown command");
	}

	if (!client.hasCmd(cmd))
	{
		if (client.getSigned())
			return reply(client.getFd(), "462 :You may not reregister");
		return reply(client.getFd(), "451 :You have not registered");
	}

	it->second->execute(*this, client, args);

	// registration is done once PASS, NICK and USER are all in
	if (!client.getSigned() && !client.getQuit() && client.getPassOk()
		&& !client.getNick().empty() && !client.getUser().empty())
	{
		client.setRegistered();
		reply(client.getFd(), "001 " + client.getNick() + " :Welcome to IRC!");
		std::cout << "client " << client.getFd() << " registered as " << client.getNick() << std::endl;
	}
}

// called when select() says the listening socket is readable = someone is connecting.
// creates the Client object; it stays unregistered until PASS/NICK/USER arrive
// through recv_cmd -> exec_line
// TODO: set the new fd non-blocking (fcntl) and reject fd >= FD_SETSIZE
void Server::new_conn()
{
	int cfd = accept(_sockfd, NULL, NULL);
	if (cfd < 0)
		return ;

	FD_SET(cfd, &_master);
	_clients.push_back(cfd);
	_clientMap[cfd] = Client(cfd);
	if (cfd > _maxFd)
		_maxFd = cfd;

	std::cout << "new client connected, at fd: " << cfd << std::endl;
	std::cout << "- - - - -" << std::endl;

	reply(cfd, "Welcome to IRC! Please introduce PASS, NICK and USER");
}
