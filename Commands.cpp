#include "Commands.hpp"
#include "Server.hpp"
#include "Client.hpp"

// helpers

// splits ONE line (the \r\n may still be on it) into the cmd name and its args.
// a word starting with ':' is the "trailing" argument: it takes the rest of the
// line, spaces included. returns false for an empty line
bool parseLine(const std::string& line, std::string& cmd, Args& args)
{
	std::string s = line;

	// strip trailing \r\n
	while (!s.empty() && (s[s.size() - 1] == '\n' || s[s.size() - 1] == '\r'))
		s.erase(s.size() - 1);

	cmd.clear();
	args.clear();

	std::istringstream iss(s);
	if (!(iss >> cmd))
		return false;

	std::string word;
	while (iss >> word)
	{
		if (word[0] == ':')
		{
			// trailing param: the rest of the line, spaces included
			std::string rest = word.substr(1);
			std::string tail;
			std::getline(iss, tail);
			args.push_back(rest + tail);
			break ;
		}
		args.push_back(word);
	}
	return true;
}

// sends one IRC line to a client (adds the \r\n)
// TODO: same as Server.cpp reply(): should use an output buffer
static void reply(Client& client, const std::string& msg)
{
	std::string out = msg + "\r\n";
	send(client.getFd(), out.c_str(), out.size(), MSG_NOSIGNAL);
}

static void notImplemented(Client& client, const std::string& name)
{
	reply(client, name + ": not implemented yet");
}

// registration cmds

// PASS <password>: only remembers that the password was right (_passOk).
// the client is registered by Server::exec_line once PASS, NICK and USER are all done
void Pass::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "461 PASS :Not enough parameters");
	if (args[0] != srv.get_pass())
		return reply(client, "464 :Password incorrect. Authenticate with the server's password: PASS <password>");
	client.setPassOk(true);
}

// NICK <nick>: sets the nick. also works after registration, to rename
// NOTE: nicks are NOT checked for uniqueness, two clients can have the same one
void Nick::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv;
	if (args.empty())
		return reply(client, "431 :No nickname given");
	// TODO: check nick is valid (allowed characters, length)
	client.setNick(args[0]);
}

// USER <username> <hostname> <servername> :<realname>
// hostname and servername are required by the protocol but ignored
void User::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv;
	if (args.size() < 4)
		return reply(client, "461 USER :Not enough parameters. Usage: USER <username> <hostname> <servername> :<realname> (e.g. USER bob 0 * :Bob Smith)");
	client.setUser(args[0]);
	// args[1] (hostname) and args[2] (servername) are ignored by modern servers
	client.setRealname(args[3]);
}

// QUIT: only raises a flag. Server::recv_cmd sees it after this cmd returns
// and disconnects the client (disconnecting here would erase the client mid-cmd)
void Quit::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	// the server disconnects the client once this cmd returns
	client.setQuit(true);
}

// registered cmds (stubs)

void Join::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "JOIN");
}

void Part::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "PART");
}

// PRIVMSG <target>[,<target>...] :<text>
void Privmsg::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "411 :No recipient given. Usage: PRIVMSG <nick>[,<nick>...] :<message> (e.g. PRIVMSG bob :hello there)");
	if (args.size() < 2 || args[1].empty())
		return reply(client, "412 :No text to send. Usage: PRIVMSG <nick>[,<nick>...] :<message> (the ':' is needed before the text)");

	// what the receiver sees: who sent it, to whom, and the text
	// TODO: use the client's real host instead of "localhost"
	std::string prefix = ":" + client.getNick() + "!" + client.getUser() + "@localhost";

	// targets can be a comma separated list: "bob,alice"
	std::istringstream targets(args[0]);
	std::string target;
	while (std::getline(targets, target, ','))
	{
		if (target.empty())
			continue ;

		// TODO: channels (#chan) once Channel + JOIN exist
		if (target[0] == '#' || target[0] == '&')
		{
			reply(client, "403 " + target + " :No such channel");
			continue ;
		}

		Client* dest = srv.find_by_nick(target);
		if (!dest || !dest->getSigned())
		{
			reply(client, "401 " + target + " :No such nick");
			continue ;
		}
		reply(*dest, prefix + " PRIVMSG " + target + " :" + args[1]);
	}
}

void Kick::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "KICK");
}

void Invite::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "INVITE");
}

void Topic::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "TOPIC");
}

void Mode::execute(Server& srv, Client& client, const Args& args)
{
	(void)srv; (void)args;
	notImplemented(client, "MODE");
}

// registry

CmdMap buildCommands()
{
	CmdMap cmds;

	cmds["PASS"] = new Pass();
	cmds["NICK"] = new Nick();
	cmds["USER"] = new User();
	cmds["QUIT"] = new Quit();
	cmds["JOIN"] = new Join();
	cmds["PART"] = new Part();
	cmds["PRIVMSG"] = new Privmsg();
	cmds["KICK"] = new Kick();
	cmds["INVITE"] = new Invite();
	cmds["TOPIC"] = new Topic();
	cmds["MODE"] = new Mode();
	return cmds;
}

void freeCommands(CmdMap& cmds)
{
	for (CmdMap::iterator it = cmds.begin(); it != cmds.end(); ++it)
		delete it->second;
	cmds.clear();
}
