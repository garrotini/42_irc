#ifndef SERVER_HPP
#define SERVER_HPP

#include <asm-generic/socket.h>
#include <cstdio>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <netinet/in.h>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
#include <set>
#include <sstream>
#include <arpa/inet.h>
#include <fcntl.h>

#include "Client.hpp"
#include "Commands.hpp"
#include "Channel.hpp"

#define BUFF_SIZE 4096
#define MAX_LINE  512

// lowercase under the RFC 1459 casemapping, used to compare nicks and channel
// names ("#Chan" == "#chan", "Bob" == "bob")
std::string ircLower(const std::string& s);

#ifndef PROMISCUOUS_MODE
#define PROMISCUOUS_MODE 0
#endif

#define ERR_NOSUCHNICK          "No such nick/channel"      // 401
#define ERR_NOSUCHCHANNEL       "No such channel"           // 403
#define ERR_CANNOTSENDTOCHAN    "Cannot send to channel"    // 404
#define ERR_NORECIPIENT         "No recipient given"        // 411
#define ERR_NOTEXTTOSEND        "No text to send"           // 412
#define ERR_UNKNOWNCOMMAND      "Unknown command"           // 421
#define ERR_NONICKNAMEGIVEN     "No nickname given"         // 431
#define ERR_ERRONEUSNICKNAME    "Erroneous nickname"        // 432
#define ERR_NICKNAMEINUSE       "Nickname is already in use"// 433
#define ERR_NOTONCHANNEL        "You're not on that channel"// 442
#define ERR_NOTREGISTERED       "You have not registered"   // 451
#define ERR_NEEDMOREPARAMS      "Not enough parameters"     // 461
#define ERR_ALREADYREGISTRED    "You may not reregister"    // 462
#define ERR_PASSWDMISMATCH      "Password incorrect"        // 464
#define ERR_CHANNELISFULL       "Cannot join channel (+l)"  // 471
#define ERR_INVITEONLYCHAN      "Cannot join channel (+i)"  // 473
#define ERR_BADCHANNELKEY       "Cannot join channel (+k)"  // 475

class Server
{
	private:
		std::string 		_pass;
		int 				_port;
		int 				_sockfd;
		std::map<int, Client> _clientMap;
		CmdMap 				_commands;
		std::map<std::string, Channel> _channels;
		int 				_maxFd;
		bool 				_running;
		fd_set 				_master;
		fd_set 				_master_dup;
		fd_set				_writeSet;
		
		// copy ctor and operator= kept in private,
		// because they cannot be duplicated!
		Server(const Server &other);
		Server& operator=(const Server &other);

	public:
		Server();
		~Server();

		bool init(int port, std::string passwd);
		void loop();

		// how data travels:  loop -> new_conn / recv_cmd -> exec_line -> Command::execute
		void new_conn();
		void recv_cmd(int fd);
		void exec_line(Client& client, const std::string& line);
		void sendError(Client& client, int code, const std::string& params, const std::string& msg);
		void disconnect(int fd);

		void queue(int fd, const std::string &msg);
		void flush(int fd);

		Client* find_by_nick(const std::string& nick); // NULL if nobody has it
		Client* find_by_fd(int fd);					// NULL if no client has that fd

		// channels (used by JOIN, PART, PRIVMSG...)
		Channel* find_channel(const std::string& name);	// NULL if it doesn't exist
		Channel& create_channel(const std::string& name);
		void remove_channel(const std::string& name);		// pointers to it become invalid
		// sends msg to every member of ch except except_fd (-1 = send to everyone)
		void channel_send(const Channel& ch, const std::string& msg, int except_fd);
		// sends msg once to every client that shares a channel with fd (fd not included)
		void notify_peers(int fd, const std::string& msg);

		std::string get_pass();
		int get_sockfd();
		int get_port();
};


#endif

