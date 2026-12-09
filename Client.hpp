#ifndef CLIENT_HPP
#define CLIENT_HPP

#include "Server.hpp"
#include <string>
#include <vector>

class Client
{
	private:
		std::string _nick;		// public name, unique, can change (NICK)
		std::string _user;		// username, set once (USER <username> ...)
		std::string _realname;	// free text after the ':' of USER
		int			_fd;		// socket of this client, also its key in Server::_clientMap
		bool 		_signed;	// registered: PASS ok + NICK + USER done
		std::vector<std::string> _cmds;
		bool		_passOk;	// sent the right PASS
		bool		_quit;		// sent QUIT, server disconnects it after the cmd
		std::string _buf;		// partial line waiting for its \n
		std::string _host;
		std::string _outBuf;
	public:
		Client();
		Client(int cfd);
		Client(const Client& other);
		Client& operator=(const Client& other);
		~Client();

		std::string getNick();
		std::string getUser();
		std::string getRealname();
		int getFd();
		bool getSigned();
		const std::vector<std::string>& getCmds() const;
		bool getPassOk() const;
		bool getQuit() const;
		std::string& getBuf();
		std::string getPrefix();
		std::string getHost();
		bool hasOut() const;
		std::string &outBuf();

		void setNick(std::string nick);
		void setUser(std::string user);
		void setRealname(std::string realname);
		void setPassOk(bool ok);
		void setQuit(bool quit);
		void setHost(const std::string& host);
		void setRegistered();

		void enqueue(const std::string &msg);
		void eraseOut(size_t n);

		// allowed-cmds list
		void addCmd(const std::string& cmd);		// no duplicates
		void removeCmd(const std::string& cmd);
		bool hasCmd(const std::string& cmd) const;
};


#endif
