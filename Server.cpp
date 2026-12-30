#include "Server.hpp"
#include "Client.hpp"
#include "Signals.hpp"

// cannonical form

Server::Server(): _pass(""), _port(0), _sockfd(-1), _commands(buildCommands()), _maxFd(-1), _running(false) {}

Server::~Server() { freeCommands(_commands); }

// getters

std::string Server::get_pass() { return _pass; } 
int			Server::get_port() { return _port; }
int			Server::get_sockfd() { return _sockfd; }

// RFC 1459 (2.2): A-Z are lowercase a-z, and "[]\" are the uppercase of "{}|"
std::string ircLower(const std::string& s)
{
	std::string out = s;
	for (size_t i = 0; i < out.size(); i++)
	{
		char c = out[i];
		if (c >= 'A' && c <= 'Z')
			out[i] = c - 'A' + 'a';
		else if (c == '[')
			out[i] = '{';
		else if (c == ']')
			out[i] = '}';
		else if (c == '\\')
			out[i] = '|';
	}
	return out;
}

// methods

// _clientMap is keyed by fd, so finding a client by nick means walking the map.
// used by NICK (is the nick taken?) and PRIVMSG (who is the receiver?)
Client* Server::find_by_nick(const std::string& nick)
{
	const std::string wanted = ircLower(nick);
	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
		if (!it->second.getNick().empty() && ircLower(it->second.getNick()) == wanted)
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

// _channels is keyed by the lowercased name, so "#Chan" and "#chan" are the same
// channel. the Channel keeps the name as first typed, for the replies
Channel* Server::find_channel(const std::string& name)
{
	std::map<std::string, Channel>::iterator it = _channels.find(ircLower(name));
	if (it == _channels.end())
		return NULL;
	return &it->second;
}

// the returned reference stays valid until the channel is removed
// (std::map never moves its elements when others are added or erased)
Channel& Server::create_channel(const std::string& name)
{
	const std::string key = ircLower(name);
	_channels[key] = Channel(name);
	return _channels[key];
}

void Server::remove_channel(const std::string& name)
{
	_channels.erase(ircLower(name));
}

void Server::channel_send(const Channel& ch, const std::string& msg, int except_fd)
{
	const std::set<int>& members = ch.getMembers();
	for (std::set<int>::const_iterator it = members.begin(); it != members.end(); ++it)
	{
		if (*it != except_fd)
			queue(*it, msg);
	}
}

// used for messages about a client that every channel it is in must see (NICK).
// a set, so someone who shares 3 channels with fd is told only once
void Server::notify_peers(int fd, const std::string& msg)
{
	std::set<int> peers;

	for (std::map<std::string, Channel>::iterator it = _channels.begin(); it != _channels.end(); ++it)
	{
		if (!it->second.isMember(fd))
			continue ;
		const std::set<int>& members = it->second.getMembers();
		for (std::set<int>::const_iterator m = members.begin(); m != members.end(); ++m)
			if (*m != fd)
				peers.insert(*m);
	}
	for (std::set<int>::iterator p = peers.begin(); p != peers.end(); ++p)
		queue(*p, msg);
}

bool Server::init(int port, std::string passwd)
{
	setupSignals();

	_port = port;
	_pass = passwd;
	
	// AF_INET for ipv4, SOCK_STREAM for TCP connections
	_sockfd = socket(AF_INET, SOCK_STREAM, 0);

	if (_sockfd < 0)
	{
		std::cerr << "! socket error !" << std::endl;
		return false;
	}
	if (fcntl(_sockfd, F_SETFL, O_NONBLOCK) < 0)
	{
		std::cerr << "! fcntl error !" << std::endl;
		close(_sockfd);
		return false;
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
		return false;
	}

	int backlog = 10;

	if (listen(_sockfd, backlog) < 0)
	{
		std::cerr << "! listen error !" << std::endl;
		close(_sockfd);
		return false;
	}
	return true;
}

void Server::loop()
{
	std::cout << "server is listening on :" << _port << std::endl;
	std::cout << "- - - - -" << std::endl;

	FD_ZERO(&_master);
	FD_SET(_sockfd, &_master);

	_maxFd = _sockfd;
	_running = true;

	// create a running server that handles multiple conns
	while (_running && !stopRequested())
	{
		_master_dup = _master;
		struct timeval timeout;
		timeout.tv_sec = 1;
		timeout.tv_usec = 0;

		FD_ZERO(&_writeSet);
		for (std::map<int,Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++ it)
		{
			if (it->second.hasOut())
				FD_SET(it->first, &_writeSet);
		}

		int socketCount = select(_maxFd + 1, &_master_dup, &_writeSet, NULL, &timeout);
		if (socketCount < 0)
		{
			// interrupted by a signal: not an error. go back to the while
			// condition, which stops the loop if it was Ctrl+C / SIGQUIT / SIGTERM
			if (errno == EINTR)
				continue ;
			std::cerr << "! select() failed !" << std::endl;
			break ;
		}
		if (socketCount == 0)
			continue ;

		// new connection has arrived to socket 3 -> listen socket
		if (FD_ISSET(_sockfd, &_master_dup))
			new_conn();

		// check existing clients for incoming/receiving cmds or disconnect calls
		std::map<int, Client>::iterator it = _clientMap.begin();
		while (it != _clientMap.end())
		{
			int sock = it->first;
			++it; // advance before, because recv_cmd() may erase this client
			if (FD_ISSET(sock, &_master_dup))
				recv_cmd(sock);
		}

		std::vector<int> writable;
		for (std::map<int,Client>::iterator wit = _clientMap.begin(); wit != _clientMap.end(); ++wit)
		{
			if (FD_ISSET(wit->first, &_writeSet))
				writable.push_back(wit->first);
		}

		for (size_t i = 0; i < writable.size(); ++i)
		{
			if (_clientMap.count(writable[i]))
				flush(writable[i]);
		}
	}

	if (stopRequested())
		std::cout << "\n" << "signal received, shutting down" << std::endl;

	// stop accepting new conns
	FD_CLR(_sockfd, &_master);
	close(_sockfd);

	for (std::map<int, Client>::iterator it = _clientMap.begin(); it != _clientMap.end(); ++it)
	{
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
		queue(*p, quitMsg);

	std::cout << "fd #" << fd << " has left" << std::endl;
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

		if (line.size() > MAX_LINE)
		{
			disconnect(sock);
			return ;
		}

		exec_line(client, line);

		if (client.getQuit())
		{
			disconnect(sock);
			return ;
		}
	}
	if (client.getBuf().size() > MAX_LINE)
		disconnect(sock);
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

	if (cmd == "CAP" && !client.getSigned()) // ignore CAP request from HexChat before registration
		return ;

	CmdMap::iterator it = _commands.find(cmd);
	if (it == _commands.end())
		return sendError(client, 421, cmd, ERR_UNKNOWNCOMMAND);

	if (!client.hasCmd(cmd))
	{
		if (client.getSigned())
			return sendError(client, 462, "", ERR_ALREADYREGISTRED);
		return sendError(client, 451, "", ERR_NOTREGISTERED);
	}

	it->second->execute(*this, client, args);

	// registration is done once PASS, NICK and USER are all in
	if (!client.getSigned() && !client.getQuit() && client.getPassOk()
		&& !client.getNick().empty() && !client.getUser().empty())
	{
		client.setRegistered();
		queue(client.getFd(), ":ft_irc 001 " + client.getNick() + " :Welcome to our ft_irc!");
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
	queue(client.getFd(), oss.str());
}

void Server::new_conn()
{
	struct sockaddr_in addr;
	std::memset(&addr, 0, sizeof(addr));
	socklen_t len = sizeof(addr);

	int cfd = accept(_sockfd, (struct sockaddr*)&addr, &len);
	if (cfd < 0)
	{
		std::cerr << "! error accepting client" << std::endl;
		return ;
	}

	if (cfd >= FD_SETSIZE)
	{
		close(cfd);
		std::cerr << "! client closed because cfd >= FD_SETSIZE" << std::endl;
		return ;
	}

	if (fcntl(cfd, F_SETFL, O_NONBLOCK) < 0)
	{
		close(cfd);
		std::cerr << "! error setting client fcntl to NONBLOCK" << std::endl;
		return ;
	}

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

void Server::queue(int fd, const std::string &msg)
{
	Client *c = find_by_fd(fd);
	if (!c)
		return ;
	c->enqueue(msg);
}

void Server::flush(int fd)
{
	Client *c = find_by_fd(fd);
	if (!c || !c->hasOut())
		return ;
	std::string &buf = c->outBuf();
	ssize_t n = send(fd, &buf[0], buf.size(), MSG_NOSIGNAL);
	if ( n <= 0)
	{
		disconnect(fd);
		return ;
	}
	c->eraseOut(static_cast<size_t>(n));
}
