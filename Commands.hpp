#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include <map>
#include <string>
#include <vector>

class Server;
class Client;

// the parameters of a cmd, already split. "USER bob 0 * :Bob Smith" -> ["bob","0","*","Bob Smith"]
typedef std::vector<std::string> Args;

// splits a raw line into cmd + args, e.g. "PRIVMSG #c :hello world"
// -> cmd = "PRIVMSG", args = ["#c", "hello world"]
bool parseLine(const std::string& line, std::string& cmd, Args& args);

// base class: one child per IRC command. Server::exec_line looks the cmd name up in
// the CmdMap and calls execute(). To add a new command: write a child class,
// implement execute(), add one line in buildCommands() and, if clients must be
// allowed to use it, add its name in Client::setRegistered() (or the Client ctor)
class Command
{
	public:
		virtual ~Command() {}
		// srv: the server (other clients, channels later) / client: who sent the cmd
		virtual void execute(Server& srv, Client& client, const Args& args) = 0;
};

// registration
class Pass : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Nick : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class User : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Quit : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Ping : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

// registered clients
class Join : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Part : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Privmsg : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Kick : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Invite : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Topic : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

class Mode : public Command
{
	public:
		void execute(Server& srv, Client& client, const Args& args);
};

// registry: name -> command instance (one shared instance per command)
typedef std::map<std::string, Command*> CmdMap;

CmdMap	buildCommands();
void	freeCommands(CmdMap& cmds);

#endif
