#ifndef CLIENT_HPP
#define CLIENT_HPP

#include "Server.hpp"

class Client
{
	private:
		std::string _nick;
		std::string _user;
		int			_fd;
		bool 		_signed;
	public:
		Client();
		Client(int cfd);
		Client(const Client& other);
		Client& operator=(const Client& other);
		~Client();

		std::string getNick();
		std::string getUser();
		int getFd();
		bool getSigned();
		

		void setNick(std::string nick);
		void setUser(std::string user);
};


#endif
