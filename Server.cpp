#include "Server.hpp"
#include "Client.hpp"

// sends one IRC line (adds the \r\n) straight to a socket.
// TODO: should go through an output buffer + select() write set (see README)
static void reply(int fd, const std::string& msg)
{
	std::string out = msg + "\r\n";
	send(fd, out.c_str(), out.size(), MSG_NOSIGNAL);
}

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
// used by NICK (is the nick taken?) and PRIVMSG (who is the receiver?)
Client* Server::find_by_nick(const std::string& nick)
{
	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
		if (!it->second.getNick().empty() && it->second.getNick() == nick)
			return &it->second;
	}
	return NULL;
}

Client* Server::find_by_fd(int fd)
{
	std::map<int, Client>::iterator it = _clientMap.find(fd);
	if (it == _clientMap.end())
		return NULL;
	return &it->second;
}

// channels

// TODO: IRC channel names are case-insensitive ("#Chan" == "#chan"), here they are not
Channel* Server::find_channel(const std::string& name)
{
	std::map<std::string, Channel>::iterator it = _channels.find(name);
	if (it == _channels.end())
		return NULL;
	return &it->second;
}

// the returned reference stays valid until the channel is removed
// (std::map never moves its elements when others are added or erased)
Channel& Server::create_channel(const std::string& name)
{
	_channels[name] = Channel(name);
	return _channels[name];
}

void Server::remove_channel(const std::string& name)
{
	_channels.erase(name);
}

void Server::channel_send(const Channel& ch, const std::string& msg, int except_fd)
{
	const std::set<int>& members = ch.getMembers();
	for (std::set<int>::const_iterator it = members.begin(); it != members.end(); ++it)
	{
		if (*it != except_fd)
			reply(*it, msg);
	}
}

void Server::init(int port, std::string passwd)
{
	// TODO: init the handler signals!
	
	_port = port;
	_pass = passwd;
	
	// std::cout << "port: " << _port << std::endl;
	// std::cout << "pass: " << _pass << std::endl;
	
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
		std::map<int, Client>::iterator it = _clientMap.begin();
		while (it != _clientMap.end())
		{
			int sock = it->first;
			// move on BEFORE recv_cmd: it may disconnect this client, which erases
			// it from the map and makes an iterator pointing at it invalid
			++it;

			// select() marked this fd as readable: the client sent something
			if (FD_ISSET(sock, &_master_dup))
				recv_cmd(sock);
		}
	}

	// stop accepting new conns
	FD_CLR(_sockfd, &_master);
	close(_sockfd);

	// send goodbye message to clients and close sockets
	std::string goodbye = "Server is shutting down. Goodbye\r\n";
	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
		send(it->first, goodbye.c_str(), goodbye.size(), MSG_NOSIGNAL);
		FD_CLR(it->first, &_master);
		close(it->first);
	}
	_clientMap.clear();
}

// closes the client's socket and erases its Client from the map.
// before that, takes it out of every channel (empty channels are deleted) and
// tells the other members of those channels that it quit.
// callers must not use the Client reference afterwards (the object is gone)
void Server::disconnect(int fd)
{
	Client& client = _clientMap[fd];
	std::string quitMsg = client.getPrefix() + " QUIT :Client Quit";

	// everyone who shares at least one channel with this client. a set, so a
	// member of 3 common channels is told only once
	std::set<int> peers;

	std::map<std::string, Channel>::iterator it = _channels.begin();
	while (it != _channels.end())
	{
		Channel& ch = it->second;
		if (ch.isMember(fd))
		{
			const std::set<int>& members = ch.getMembers();
			for (std::set<int>::const_iterator m = members.begin(); m != members.end(); ++m)
				if (*m != fd)
					peers.insert(*m);
		}
		// also drops invites: the fd number can be reused by a new client
		ch.forget(fd);
		if (ch.empty())
			_channels.erase(it++);	// erase invalidates it, so move on first
		else
			++it;
	}
	for (std::set<int>::iterator p = peers.begin(); p != peers.end(); ++p)
		reply(*p, quitMsg);

	std::cout << "fd #" << fd << " has left" << std::endl;
	// std::cout << "- - - - -" << std::endl;
	close(fd);
	FD_CLR(fd, &_master);
	_clientMap.erase(fd);
}

// reads whatever the client sent, splits it in lines and executes each one
void Server::recv_cmd(int sock)
{
	Client& client = _clientMap[sock];

	char buf[BUFF_SIZE];
	ssize_t bytesIn = recv(sock, buf, sizeof(buf), 0);

	if (bytesIn <= 0)
	{
		disconnect(sock);
		return ;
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
			disconnect(sock);
			return ;
		}
	}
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
	ss << "fd #" << from.getFd() << " : '" << msg << "'";
	std::string out = ss.str();

	// message to the server terminal
	std::cout << out << std::endl;
	std::cout << "- - - - -" << std::endl;

	// message to all other registered clients
	// for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	// {
	// 	if (it->first != from.getFd() && it->second.getSigned())
	// 		reply(it->first, out);
	// }
}

static void printCmd(Client& client, const std::string& cmd, const Args& args)
{
	const std::string& nick = client.getNick();
	int cfd = client.getFd();

	std::cout << "fd #" << cfd << ", "
	   << (nick.empty() ? "*" : nick) << "	<- " << cmd;
	for (size_t i = 0; i < args.size(); i++)
		std::cout << " " << args[i];
	std::cout << std::endl;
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
	
	if (PROMISCUOUS_MODE)
		printCmd(client, cmd, args);

	if (cmd == "CAP" && !client.getSigned())
		return ;

	CmdMap::iterator it = _commands.find(cmd);
	if (it == _commands.end())
	{
		// if (client.getSigned())
		// 	return broadcast(client, line);
		// return reply(client.getFd(), ":ft_irc 421 " + cmd + " :Unknown command");
		return sendError(client, 421, cmd, ERR_UNKNOWNCOMMAND);
	}

	if (!client.hasCmd(cmd))
	{
		if (client.getSigned())
			return sendError(client, 462, "", ERR_ALREADYREGISTRED);
			// return reply(client.getFd(), "462 :You may not reregister");
		// return reply(client.getFd(), "451 :You have not registered");
		return sendError(client, 451, "", ERR_NOTREGISTERED);
	}

	it->second->execute(*this, client, args);

	// registration is done once PASS, NICK and USER are all in
	if (!client.getSigned() && !client.getQuit() && client.getPassOk()
		&& !client.getNick().empty() && !client.getUser().empty())
	{
		client.setRegistered();
		reply(client.getFd(), ":ft_irc 001 " + client.getNick() + " :Welcome to our ft_irc!");
		std::cout << "fd #" << client.getFd() << " - registered as " << client.getNick() << std::endl;
	}
}

void Server::sendError(Client& client, int code, const std::string& params, const std::string& msg)
{
	std::ostringstream oss;
	oss << ":ft_irc " << code << " "
		<< (client.getNick().empty() ? "*" : client.getNick());
	if (!params.empty())
		oss << " " << params;
	oss << " :" << msg;
	reply(client.getFd(), oss.str());
}

// called when select() says the listening socket is readable = someone is connecting.
// creates the Client object; it stays unregistered until PASS/NICK/USER arrive
// through recv_cmd -> exec_line
// TODO: set the new fd non-blocking (fcntl) and reject fd >= FD_SETSIZE
void Server::new_conn()
{
	struct sockaddr_in addr;
	std::memset(&addr, 0, sizeof(addr));
	socklen_t len = sizeof(addr);

	// int cfd = accept(_sockfd, NULL, NULL);
	int cfd = accept(_sockfd, (struct sockaddr*)&addr, &len);
	if (cfd < 0)
		return ;

	char ip[INET_ADDRSTRLEN] = "127.0.0.1";
	if (!inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip)))
		std::strcpy(ip, "127.0.0.1");

	FD_SET(cfd, &_master);
	_clientMap[cfd] = Client(cfd);
	_clientMap[cfd].setHost(ip);
	if (cfd > _maxFd)
		_maxFd = cfd;

	std::cout << "fd #"  << cfd << " - new client connected" << std::endl;
}
