#include "Client.hpp"

Client::Client() : _nick(""), _user(""), _fd(-1), _signed(false) {}

Client::Client(int cfd) : _nick(""), _user(""), _fd(cfd), _signed(false) {}

Client::Client(const Client& other) { *this = other; }

Client& Client::operator=(const Client& other)
{
	if (this != &other)
	{
		_nick = other._nick;
		_user = other._user;
		_fd = other._fd;
		_signed = other._signed;
	}
	return *this;
}

Client::~Client() {}

std::string Client::getNick() {return _nick; }
std::string Client::getUser() {return _user; }
int Client::getFd() {return _fd; }
bool Client::getSigned() {return _signed; }

void Client::setNick(std::string nick) { _nick = nick; }
void Client::setUser(std::string user) { _user = user; }

