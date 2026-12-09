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
		// names of the cmds this client may use right now. starts with
		// PASS NICK USER QUIT; setRegistered() swaps it to the full set.
		// Server::exec_line refuses any cmd that is not in this list
		std::vector<std::string> _cmds;
		bool		_passOk;	// sent the right PASS
		bool		_quit;		// sent QUIT, server disconnects it after the cmd
		std::string _buf;		// partial line waiting for its \n
		std::string _host;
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
		// ":nick!user@host", what other clients see in front of this client's messages
		std::string getPrefix();
		std::string getHost();

		void setNick(std::string nick);
		void setUser(std::string user);
		void setRealname(std::string realname);
		void setPassOk(bool ok);
		void setQuit(bool quit);
		void setHost(const std::string& host);

		// allowed-cmds list
		void addCmd(const std::string& cmd);		// no duplicates
		void removeCmd(const std::string& cmd);
		bool hasCmd(const std::string& cmd) const;
		// marks the client as registered: _signed = true, drops PASS/USER (can't be
		// sent twice), adds JOIN PART PRIVMSG KICK INVITE TOPIC MODE
		void setRegistered();
};


#endif
