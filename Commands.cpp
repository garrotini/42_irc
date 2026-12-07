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

// "a,b,,c" -> ["a", "b", "c"] (empty parts are skipped)
static std::vector<std::string> splitComma(const std::string& s)
{
	std::vector<std::string> parts;
	std::istringstream iss(s);
	std::string part;
	while (std::getline(iss, part, ','))
		if (!part.empty())
			parts.push_back(part);
	return parts;
}

// a channel name starts with '#' or '&', is 2 to 50 chars long and has no
// space, comma or ^G (RFC 1459, 1.3)
static bool validChannelName(const std::string& name)
{
	if (name.size() < 2 || name.size() > 50)
		return false;
	if (name[0] != '#' && name[0] != '&')
		return false;
	for (size_t i = 0; i < name.size(); i++)
		if (name[i] == ' ' || name[i] == ',' || name[i] == '\a')
			return false;
	return true;
}

// what a client receives right after joining: the topic (if any) and the list
// of members, operators marked with '@'. real clients use this to fill the
// channel window
static void sendJoinInfo(Server& srv, Client& client, const Channel& ch)
{
	const std::string& name = ch.getName();

	if (!ch.getTopic().empty())
		reply(client, "332 " + client.getNick() + " " + name + " :" + ch.getTopic());

	std::string names;
	const std::set<int>& members = ch.getMembers();
	for (std::set<int>::const_iterator it = members.begin(); it != members.end(); ++it)
	{
		Client* m = srv.find_by_fd(*it);
		if (!m)
			continue ;
		if (!names.empty())
			names += " ";
		if (ch.isOperator(*it))
			names += "@";
		names += m->getNick();
	}
	reply(client, "353 " + client.getNick() + " = " + name + " :" + names);
	reply(client, "366 " + client.getNick() + " " + name + " :End of /NAMES list");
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

// NICK <nick>: sets the nick if nobody else has it (433 otherwise).
// also works after registration, to rename
void Nick::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "431 :No nickname given");
	// TODO: check nick is valid (allowed characters, length) and compare
	// case-insensitively (IRC treats "Bob" and "bob" as the same nick)
	Client* other = srv.find_by_nick(args[0]);
	if (other && other != &client) // re-sending your own nick is fine
		return reply(client, "433 " + args[0] + " :Nickname is already in use");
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

// registered cmds

// JOIN <#chan>[,<#chan>...] [<key>[,<key>...]]
// the n-th key goes with the n-th channel. a channel that doesn't exist is
// created and the client becomes its operator. an existing channel checks its
// modes first: +i (invited only), +k (key), +l (member limit)
void Join::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "461 JOIN :Not enough parameters. Usage: JOIN <#channel>[,<#channel>...] [<key>[,<key>...]] (e.g. JOIN #general)");

	std::vector<std::string> names = splitComma(args[0]);
	std::vector<std::string> keys;
	if (args.size() > 1)
		keys = splitComma(args[1]);

	int fd = client.getFd();
	for (size_t i = 0; i < names.size(); i++)
	{
		const std::string& name = names[i];
		if (!validChannelName(name))
		{
			reply(client, "403 " + name + " :No such channel. Channel names start with '#' (e.g. JOIN #general)");
			continue ;
		}
		std::string key = (i < keys.size()) ? keys[i] : "";

		Channel* ch = srv.find_channel(name);
		if (!ch)
		{
			// new channel: the creator is its first operator
			ch = &srv.create_channel(name);
			ch->addMember(fd);
			ch->addOperator(fd);
		}
		else
		{
			if (ch->isMember(fd))
				continue ; // already in, nothing to do
			if (ch->isInviteOnly() && !ch->isInvited(fd))
			{
				reply(client, "473 " + name + " :Cannot join channel (+i), you need an INVITE");
				continue ;
			}
			if (!ch->getKey().empty() && key != ch->getKey())
			{
				reply(client, "475 " + name + " :Cannot join channel (+k), wrong key. Usage: JOIN " + name + " <key>");
				continue ;
			}
			if (ch->getLimit() > 0 && ch->memberCount() >= ch->getLimit())
			{
				reply(client, "471 " + name + " :Cannot join channel (+l), channel is full");
				continue ;
			}
			ch->addMember(fd);
			ch->uninvite(fd); // an invite is used up once it lets you in
		}

		// everyone in the channel (the new member included) sees the JOIN
		srv.channel_send(*ch, client.getPrefix() + " JOIN " + name, -1);
		sendJoinInfo(srv, client, *ch);
	}
}

// PART <#chan>[,<#chan>...] [:<reason>]
// leaves the channels. the last one out deletes the channel
void Part::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "461 PART :Not enough parameters. Usage: PART <#channel>[,<#channel>...] [:<reason>]");

	std::string reason = (args.size() > 1) ? args[1] : "";
	std::vector<std::string> names = splitComma(args[0]);
	int fd = client.getFd();

	for (size_t i = 0; i < names.size(); i++)
	{
		const std::string& name = names[i];
		Channel* ch = srv.find_channel(name);
		if (!ch)
		{
			reply(client, "403 " + name + " :No such channel");
			continue ;
		}
		if (!ch->isMember(fd))
		{
			reply(client, "442 " + name + " :You're not on that channel");
			continue ;
		}

		std::string msg = client.getPrefix() + " PART " + name;
		if (!reason.empty())
			msg += " :" + reason;
		srv.channel_send(*ch, msg, -1); // the one leaving sees it too

		ch->removeMember(fd);
		if (ch->empty())
			srv.remove_channel(name); // ch is invalid after this line
	}
}

// PRIVMSG <target>[,<target>...] :<text>   (a target is a nick or a #channel)
void Privmsg::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return reply(client, "411 :No recipient given. Usage: PRIVMSG <nick|#channel>[,...] :<message> (e.g. PRIVMSG bob :hello there)");
	if (args.size() < 2 || args[1].empty())
		return reply(client, "412 :No text to send. Usage: PRIVMSG <nick|#channel>[,...] :<message> (the ':' is needed before the text)");

	// what the receiver sees: who sent it, to whom, and the text
	std::string prefix = client.getPrefix();

	// targets can be a comma separated list: "bob,alice"
	std::istringstream targets(args[0]);
	std::string target;
	while (std::getline(targets, target, ','))
	{
		if (target.empty())
			continue ;

		// channel: goes to every member except the sender
		if (target[0] == '#' || target[0] == '&')
		{
			Channel* ch = srv.find_channel(target);
			if (!ch)
			{
				reply(client, "403 " + target + " :No such channel");
				continue ;
			}
			if (!ch->isMember(client.getFd()))
			{
				reply(client, "404 " + target + " :Cannot send to channel, JOIN it first");
				continue ;
			}
			srv.channel_send(*ch, prefix + " PRIVMSG " + target + " :" + args[1], client.getFd());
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
