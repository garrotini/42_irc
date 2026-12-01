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
#include <sstream>

#include "Client.hpp"
#include "Commands.hpp"

#define BUFF_SIZE 4096

class Server
{
	private:
		std::string 		_pass;
		int 				_port;
		int 				_sockfd;
		// fds of every connected client, in connection order. loop() walks this
		// list to see which clients have data; recv_cmd/disconnect take an index into it
		std::vector<int> 	_clients;
		// fd -> Client object (nick, user, allowed cmds, input buffer, ...).
		// the key is the fd because it is the only thing select() gives us;
		// the nick is just a field inside Client (see find_by_nick)
		std::map<int, Client> _clientMap;
		// cmd name ("JOIN", "PRIVMSG"...) -> the object that runs it. built in the
		// constructor (buildCommands) and freed in the destructor (freeCommands)
		CmdMap 				_commands;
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
		bool recv_cmd(int i);						// recv() + split into lines. true if the client was removed
		void exec_line(Client& client, const std::string& line);	// parse one line, check permission, run the cmd
		void broadcast(Client& from, const std::string& text);	// old chat: text to every other registered client
		void disconnect(int i);						// close fd and forget the client at index i of _clients

		Client* find_by_nick(const std::string& nick); // NULL if nobody has it

		std::string get_pass();
		int get_sockfd();
		int get_port();
};


#endif

