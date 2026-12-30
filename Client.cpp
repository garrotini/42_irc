#include "Client.hpp"

// canonical

Client::Client() : _nick(""), _user(""), _fd(-1), _signed(false), _passOk(false), _quit(false), _host(""), _outBuf("")
{
	_cmds.push_back("PASS");
	_cmds.push_back("NICK");
	_cmds.push_back("USER");
	_cmds.push_back("QUIT");
	_cmds.push_back("PING");
}

Client::Client(int cfd) : _nick(""), _user(""), _fd(cfd), _signed(false), _passOk(false), _quit(false), _host(""), _outBuf("")
{
	_cmds.push_back("PASS");
	_cmds.push_back("NICK");
	_cmds.push_back("USER");
	_cmds.push_back("QUIT");
	_cmds.push_back("PING");
}

Client::Client(const Client& other) { *this = other; }

Client& Client::operator=(const Client& other)
{
	if (this != &other)
	{
		_nick = other._nick;
		_user = other._user;
		_realname = other._realname;
		_fd = other._fd;
		_signed = other._signed;
		_cmds = other._cmds;
		_passOk = other._passOk;
		_quit = other._quit;
		_buf = other._buf;
		_host = other._host;
		_outBuf = other._outBuf;
	}
	return *this;
}

Client::~Client() {}

// getters

std::string Client::getNick() {return _nick; }
std::string Client::getUser() {return _user; }
std::string Client::getRealname() {return _realname; }
int Client::getFd() {return _fd; }
bool Client::getSigned() {return _signed; }
const std::vector<std::string>& Client::getCmds() const { return _cmds; }

bool Client::getPassOk() const { return _passOk; }
bool Client::getQuit() const { return _quit; }
std::string& Client::getBuf() { return _buf; }
std::string Client::getHost() { return _host; }

std::string Client::getPrefix() 
{
	std::string host = _host.empty() ? "localhost" : _host;
	return (":" + _nick + "!" + _user + "@" + host); 
}

bool Client::hasOut() const { return !_outBuf.empty(); }

std::string &Client::outBuf() { return _outBuf; }

// setters

void Client::setNick(std::string nick) { _nick = nick; }
void Client::setUser(std::string user) { _user = user; }
void Client::setRealname(std::string realname) { _realname = realname; }
void Client::setPassOk(bool ok) { _passOk = ok; }
void Client::setQuit(bool quit) { _quit = quit; }
void Client::setHost(const std::string& host) { _host = host; }

void Client::setRegistered()
{
	_signed = true;

	// registration cmds can't be used again (ERR_ALREADYREGISTRED)
	removeCmd("PASS");
	removeCmd("USER");

	addCmd("JOIN");
	addCmd("PART");
	addCmd("PRIVMSG");
	addCmd("KICK");
	addCmd("INVITE");
	addCmd("TOPIC");
	addCmd("MODE");
}

// misc

void Client::addCmd(const std::string& cmd)
{
	if (!hasCmd(cmd))
		_cmds.push_back(cmd);
}

void Client::removeCmd(const std::string& cmd)
{
	for (std::vector<std::string>::iterator it = _cmds.begin(); it != _cmds.end(); ++it)
	{
		if (*it == cmd)
		{
			_cmds.erase(it);
			return ;
		}
	}
}

bool Client::hasCmd(const std::string& cmd) const
{
	for (size_t i = 0; i < _cmds.size(); i++)
		if (_cmds[i] == cmd)
			return true;
	return false;
}

// an IRC line has at most 512 bytes counting the "\r\n", so anything we send is
// cut to 510. last safety net: a relayed line (prefix + text) can be longer than
// the line the client sent
void Client::enqueue(const std::string &msg)
{
	_outBuf.append(msg.substr(0, MAX_LINE - 2));
	_outBuf.append("\r\n");
}

void Client::eraseOut(size_t n) { _outBuf.erase(0,n); }


