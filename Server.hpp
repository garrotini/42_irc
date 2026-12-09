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

#include "Client.hpp"
#include "Commands.hpp"
#include "Channel.hpp"

#define BUFF_SIZE 4096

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
		// every connected client: fd -> Client object (nick, user, allowed cmds,
		// input buffer, ...). the key is the fd because it is the only thing
		// select() gives us. loop() walks this map to see which clients have data.
		// the nick is just a field inside Client (see find_by_nick)
		std::map<int, Client> _clientMap;
		// cmd name ("JOIN", "PRIVMSG"...) -> the object that runs it. built in the
		// constructor (buildCommands) and freed in the destructor (freeCommands)
		CmdMap 				_commands;
		// channel name ("#general") -> Channel. a channel is created by the first
		// JOIN and erased when its last member leaves
		std::map<std::string, Channel> _channels;
		int 				_maxFd;		// highest fd in use, select() needs it (+1)
		bool 				_running;
		fd_set 				_master;	// every fd we watch: listening socket + all clients
		fd_set 				_master_dup;	// copy of _master that select() overwrites each round
		// std::map<int, std::string> _list; // this would be a client list, key-value pairs with unique keys, each fd(int) will obligatory have a different nick(string)

	public:
		Server();
		Server(const Server &other);
		Server& operator=(const Server &other);
		~Server();

		void init(int port, std::string passwd);	// socket, bind, listen
		void loop();								// select() loop, runs until the server stops

		// how data travels:  loop -> new_conn / recv_cmd -> exec_line -> Command::execute
		void new_conn();							// accept a new client and create its Client object
		void recv_cmd(int fd);						// recv() + split into lines + run them (may disconnect fd)
		void exec_line(Client& client, const std::string& line);	// parse one line, check permission, run the cmd
		void sendError(Client& client, int code, const std::string& params, const std::string& msg);
		void broadcast(Client& from, const std::string& text);	// old chat: text to every other registered client
		void disconnect(int fd);					// close fd and erase its Client from _clientMap

		Client* find_by_nick(const std::string& nick); // NULL if nobody has it
		Client* find_by_fd(int fd);					// NULL if no client has that fd

		// channels (used by JOIN, PART, PRIVMSG...)
		Channel* find_channel(const std::string& name);	// NULL if it doesn't exist
		Channel& create_channel(const std::string& name);
		void remove_channel(const std::string& name);		// pointers to it become invalid
		// sends msg to every member of ch except except_fd (-1 = send to everyone)
		void channel_send(const Channel& ch, const std::string& msg, int except_fd);

		std::string get_pass();
		int get_sockfd();
		int get_port();
};


#endif

