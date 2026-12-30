#include "Commands.hpp"
#include "Server.hpp"
#include "Client.hpp"

// longest nick we accept (RFC 1459 says 9, modern servers allow more)
#define MAX_NICK_LEN 30

// longest topic we keep. an outgoing line has at most 510 chars and a TOPIC line
// also carries ":nick!user@host TOPIC #channel :" (about 140 chars at most), so 300 fits
#define MAX_TOPIC_LEN 300

// error texts only the channel-operator cmds use (the others are in Server.hpp)
#define ERR_USERNOTINCHANNEL    "They aren't on that channel"   // 441
#define ERR_USERONCHANNEL       "is already on channel"         // 443
#define ERR_UNKNOWNMODE         "is unknown mode char to me"    // 472
#define ERR_CHANOPRIVSNEEDED    "You're not channel operator"   // 482

// sends one IRC line to a client (adds the \r\n)
// TODO: same as Server.cpp reply(): should use an output buffer
static void reply(Client& client, const std::string& msg)
{
	// numerics are server-originated: give them the server prefix. relayed
	// messages (e.g. ":nick!user@host PRIVMSG ...") already carry their own.
	std::string out = msg;
	if (!out.empty() && out[0] >= '0' && out[0] <= '9')
		out = ":ft_irc " + out;
	client.enqueue(out);
}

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

// a nick starts with a letter or one of  [ ] \ ` _ ^ { | }  and goes on with
// letters, digits, those characters or '-'. 1 to MAX_NICK_LEN chars.
// so "#chan", "a,b", "1abc", "!error" are not valid (RFC 1459, 2.3.1)
static bool validNick(const std::string& nick)
{
	const std::string special = "[]\\`_^{|}";

	if (nick.empty() || nick.size() > MAX_NICK_LEN)
		return false;
	for (size_t i = 0; i < nick.size(); i++)
	{
		char c = nick[i];
		bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
		bool digit = (c >= '0' && c <= '9');
		bool other = special.find(c) != std::string::npos;

		if (i == 0 && !letter && !other)
			return false;
		if (!letter && !digit && !other && c != '-')
			return false;
	}
	return true;
}

// a username has no space or control char, and no '@' or '!': they would break
// the "nick!user@host" prefix that the other clients receive
static bool validUser(const std::string& user)
{
	if (user.empty())
		return false;
	for (size_t i = 0; i < user.size(); i++)
	{
		unsigned char c = static_cast<unsigned char>(user[i]);
		if (c <= 32 || c == 127 || c == '@' || c == '!')
			return false;
	}
	return true;
}

// what a client receives right after joining: the topic (if any) and the list
// of members, operators marked with '@'. real clients use this to fill the
// channel window
static void sendJoinInfo(Server& srv, Client& client, const Channel& ch)
{
	const std::string& name = ch.getName();

	// if (!ch.getTopic().empty())
	// 	reply(client, "332 " + client.getNick() + " " + name + " :" + ch.getTopic());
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

// the checks every operator cmd starts with: the channel exists (403) and the
// sender is in it (442). sends the error and returns NULL if one fails
static Channel* channelForMember(Server& srv, Client& client, const std::string& name)
{
	Channel* ch = srv.find_channel(name);
	if (!ch)
	{
		srv.sendError(client, 403, name, ERR_NOSUCHCHANNEL);
		return NULL;
	}
	if (!ch->isMember(client.getFd()))
	{
		srv.sendError(client, 442, name, ERR_NOTONCHANNEL);
		return NULL;
	}
	return ch;
}

// registration cmds

// PASS <password>: only remembers that the password was right (_passOk).
// the client is registered by Server::exec_line once PASS, NICK and USER are all done
void Pass::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 461, "PASS", ERR_NEEDMOREPARAMS);
	if (args[0] != srv.get_pass())
		return srv.sendError(client, 464, "", ERR_PASSWDMISMATCH);
	client.setPassOk(true);
}

// NICK <nick>: sets the nick if it is valid (432 otherwise) and nobody else has
// it (433 otherwise). also works after registration, to rename: then the client
// itself and everyone who shares a channel with it receive
// ":oldnick!user@host NICK :newnick", which is how clients learn about the change
void Nick::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 431, "", ERR_NONICKNAMEGIVEN);
	if (!validNick(args[0]))
		return srv.sendError(client, 432, args[0], ERR_ERRONEUSNICKNAME);
	// find_by_nick is case-insensitive: "Bob" is taken if "bob" exists
	Client* other = srv.find_by_nick(args[0]);
	if (other && other != &client) // re-sending your own nick is fine
		return srv.sendError(client, 433, args[0], ERR_NICKNAMEINUSE);
	if (client.getNick() == args[0])
		return ; // exactly the same nick: nothing changes

	std::string oldPrefix = client.getPrefix(); // must be taken before the change
	client.setNick(args[0]);
	if (client.getSigned()) // before registering nobody knows this client yet
	{
		std::string msg = oldPrefix + " NICK :" + args[0];
		srv.queue(client.getFd(), msg);
		srv.notify_peers(client.getFd(), msg);
	}
}

// USER <username> <hostname> <servername> :<realname>
// hostname and servername are required by the protocol but ignored
void User::execute(Server& srv, Client& client, const Args& args)
{
	if (args.size() < 4)
		return srv.sendError(client, 461, "USER", ERR_NEEDMOREPARAMS);
	if (!validUser(args[0]))
		return srv.sendError(client, 461, "USER", "Invalid username");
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

// PING <token>: the client checks the connection is alive (HexChat sends it
// on its own for the lag meter). answer PONG with the same token.
// allowed before registration too (see the Client ctor)
void Ping::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 409, "", "No origin specified");
	srv.queue(client.getFd(), ":ft_irc PONG ft_irc :" + args[0]);
}

// registered cmds

// JOIN <#chan>[,<#chan>...] [<key>[,<key>...]]
// the n-th key goes with the n-th channel. a channel that doesn't exist is
// created and the client becomes its operator. an existing channel checks its
// modes first: +i (invited only), +k (key), +l (member limit)
void Join::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 461, "JOIN", ERR_NEEDMOREPARAMS);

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
			srv.sendError(client, 403, name, ERR_NOSUCHCHANNEL);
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
				srv.sendError(client, 473, name, ERR_INVITEONLYCHAN);
				continue ;
			}
			if (!ch->getKey().empty() && key != ch->getKey())
			{
				srv.sendError(client, 475, name, ERR_BADCHANNELKEY);
				continue ;
			}
			if (ch->getLimit() > 0 && ch->memberCount() >= ch->getLimit())
			{
				srv.sendError(client, 471, name, ERR_CHANNELISFULL);
				continue ;
			}
			ch->addMember(fd);
			ch->uninvite(fd); // an invite is used up once it lets you in
		}

		// everyone in the channel (the new member included) sees the JOIN
		srv.channel_send(*ch, client.getPrefix() + " JOIN " + ch->getName(), -1);
		sendJoinInfo(srv, client, *ch);
	}
}

// PART <#chan>[,<#chan>...] [:<reason>]
// leaves the channels. the last one out deletes the channel
void Part::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 461, "PART", ERR_NEEDMOREPARAMS);

	std::string reason = (args.size() > 1) ? args[1] : "";
	std::vector<std::string> names = splitComma(args[0]);
	int fd = client.getFd();

	for (size_t i = 0; i < names.size(); i++)
	{
		const std::string& name = names[i];
		Channel* ch = srv.find_channel(name);
		if (!ch)
		{
			srv.sendError(client, 403, name, ERR_NOSUCHCHANNEL);
			continue ;
		}
		if (!ch->isMember(fd))
		{
			srv.sendError(client, 442, name, ERR_NOTONCHANNEL);
			continue ;
		}

		std::string msg = client.getPrefix() + " PART " + ch->getName();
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
		return srv.sendError(client, 411, "", ERR_NORECIPIENT);
	if (args.size() < 2 || args[1].empty())
		return srv.sendError(client, 412, "", ERR_NOTEXTTOSEND);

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
				srv.sendError(client, 403, target, ERR_NOSUCHCHANNEL);
				continue ;
			}
			if (!ch->isMember(client.getFd()))
			{
				srv.sendError(client, 404, target, ERR_CANNOTSENDTOCHAN);
				continue ;
			}
			srv.channel_send(*ch, prefix + " PRIVMSG " + ch->getName() + " :" + args[1], client.getFd());
			continue ;
		}

		Client* dest = srv.find_by_nick(target);
		if (!dest || !dest->getSigned())
		{
			srv.sendError(client, 401, target, ERR_NOSUCHNICK);
			continue ;
		}
		reply(*dest, prefix + " PRIVMSG " + dest->getNick() + " :" + args[1]);
	}
}

// channel operator cmds

// KICK <#chan> <nick>[,<nick>...] [:<reason>]
// only an operator can kick. everyone in the channel (the kicked one included)
// sees the KICK, then the kicked client is removed
void Kick::execute(Server& srv, Client& client, const Args& args)
{
	if (args.size() < 2)
		return srv.sendError(client, 461, "KICK", ERR_NEEDMOREPARAMS);

	const std::string& name = args[0];
	Channel* ch = channelForMember(srv, client, name);
	if (!ch)
		return ;
	if (!ch->isOperator(client.getFd()))
		return srv.sendError(client, 482, name, ERR_CHANOPRIVSNEEDED);

	// default reason = the kicker's nick, like most servers do
	std::string reason = (args.size() > 2 && !args[2].empty()) ? args[2] : client.getNick();
	std::vector<std::string> nicks = splitComma(args[1]);

	for (size_t i = 0; i < nicks.size(); i++)
	{
		Client* target = srv.find_by_nick(nicks[i]);
		if (!target)
		{
			srv.sendError(client, 401, nicks[i], ERR_NOSUCHNICK);
			continue ;
		}
		if (!ch->isMember(target->getFd()))
		{
			srv.sendError(client, 441, nicks[i] + " " + name, ERR_USERNOTINCHANNEL);
			continue ;
		}
		srv.channel_send(*ch, client.getPrefix() + " KICK " + ch->getName() + " "
			+ target->getNick() + " :" + reason, -1);
		ch->removeMember(target->getFd());
	}
	// only possible if the operator kicked themselves and was the last one
	if (ch->empty())
		srv.remove_channel(name);
}

// INVITE <nick> <#chan>
// lets <nick> join the channel even if it is +i. on a +i channel only an
// operator can invite. the invite is used up by the JOIN (see Join::execute)
void Invite::execute(Server& srv, Client& client, const Args& args)
{
	if (args.size() < 2)
		return srv.sendError(client, 461, "INVITE", ERR_NEEDMOREPARAMS);

	const std::string& nick = args[0];
	const std::string& name = args[1];

	Client* target = srv.find_by_nick(nick);
	if (!target || !target->getSigned())
		return srv.sendError(client, 401, nick, ERR_NOSUCHNICK);
	Channel* ch = channelForMember(srv, client, name);
	if (!ch)
		return ;
	if (ch->isInviteOnly() && !ch->isOperator(client.getFd()))
		return srv.sendError(client, 482, name, ERR_CHANOPRIVSNEEDED);
	if (ch->isMember(target->getFd()))
		return srv.sendError(client, 443, target->getNick() + " " + name, ERR_USERONCHANNEL);

	ch->invite(target->getFd());
	// 341 RPL_INVITING confirms to the inviter, the target gets the INVITE
	reply(client, "341 " + client.getNick() + " " + target->getNick() + " " + ch->getName());
	reply(*target, client.getPrefix() + " INVITE " + target->getNick() + " :" + ch->getName());
}

// TOPIC <#chan>            -> shows the topic (331 none / 332 topic)
// TOPIC <#chan> :<topic>   -> sets it ("TOPIC #chan :" clears it)
// with mode +t only operators can set it
void Topic::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 461, "TOPIC", ERR_NEEDMOREPARAMS);

	const std::string& name = args[0];
	Channel* ch = channelForMember(srv, client, name);
	if (!ch)
		return ;

	// only reading the topic
	if (args.size() < 2)
	{
		if (ch->getTopic().empty())
			reply(client, "331 " + client.getNick() + " " + ch->getName() + " :No topic is set");
		else
			reply(client, "332 " + client.getNick() + " " + ch->getName() + " :" + ch->getTopic());
		return ;
	}

	if (ch->isTopicRestricted() && !ch->isOperator(client.getFd()))
		return srv.sendError(client, 482, name, ERR_CHANOPRIVSNEEDED);

	// a longer topic is cut (see MAX_TOPIC_LEN)
	std::string topic = args[1].substr(0, MAX_TOPIC_LEN);
	ch->setTopic(topic);
	srv.channel_send(*ch, client.getPrefix() + " TOPIC " + ch->getName() + " :" + topic, -1);
}

// "+itk secret" style string with the channel's current modes, for 324
static std::string currentModes(const Channel& ch)
{
	std::string modes = "+";
	std::string params;

	if (ch.isInviteOnly())
		modes += "i";
	if (ch.isTopicRestricted())
		modes += "t";
	if (!ch.getKey().empty())
	{
		modes += "k";
		params += " " + ch.getKey();
	}
	if (ch.getLimit() > 0)
	{
		std::ostringstream oss;
		oss << ch.getLimit();
		modes += "l";
		params += " " + oss.str();
	}
	return modes + params;
}

// MODE <#chan>                          -> shows the modes (324)
// MODE <#chan> <+|-modes> [params...]   -> changes them (operators only)
//   i        invite only               (no param)
//   t        only ops change the topic (no param)
//   k <key>  channel password          (+k needs the key, -k removes it)
//   o <nick> give / take operator      (always needs a nick)
//   l <n>    member limit              (+l needs the number, -l removes it)
// e.g. "MODE #c +ik-l secret": +i, +k with key "secret", -l
// the params are used in order, one per mode that needs one. everyone in the
// channel sees one MODE line with the changes that really happened
void Mode::execute(Server& srv, Client& client, const Args& args)
{
	if (args.empty())
		return srv.sendError(client, 461, "MODE", ERR_NEEDMOREPARAMS);

	const std::string& name = args[0];

	// user modes ("MODE bob +i", sent automatically by clients like HexChat)
	// are not part of the subject: ignored
	if (name[0] != '#' && name[0] != '&')
		return ;

	Channel* ch = srv.find_channel(name);
	if (!ch)
		return srv.sendError(client, 403, name, ERR_NOSUCHCHANNEL);

	// only members can see or change the modes (the key is in the 324 reply)
	if (!ch->isMember(client.getFd()))
		return srv.sendError(client, 442, name, ERR_NOTONCHANNEL);

	// only asking for the modes
	if (args.size() < 2)
		return reply(client, "324 " + client.getNick() + " " + ch->getName() + " " + currentModes(*ch));

	// clients ask for the ban list on join ("MODE #c b"): we have no bans, the list is empty
	if (args[1] == "b" || args[1] == "+b")
		return reply(client, "368 " + client.getNick() + " " + ch->getName() + " :End of channel ban list");

	if (!ch->isOperator(client.getFd()))
		return srv.sendError(client, 482, name, ERR_CHANOPRIVSNEEDED);

	const std::string& modes = args[1];
	size_t next = 2;			// index in args of the next mode param
	bool adding = true;			// last sign seen: '+' or '-'
	char lastSign = 0;			// last sign written to 'applied'
	std::string applied;		// changes that happened, e.g. "+o-k"
	std::string appliedParams;	// their params, e.g. " bob"

	for (size_t i = 0; i < modes.size(); i++)
	{
		char m = modes[i];
		if (m == '+' || m == '-')
		{
			adding = (m == '+');
			continue ;
		}

		std::string param;
		if (m == 'i')
			ch->setInviteOnly(adding);
		else if (m == 't')
			ch->setTopicRestricted(adding);
		else if (m == 'k')
		{
			if (adding)
			{
				if (next >= args.size() || args[next].empty())
				{
					srv.sendError(client, 461, "MODE +k", ERR_NEEDMOREPARAMS);
					continue ;
				}
				param = args[next++];
				ch->setKey(param);
			}
			else
			{
				if (next < args.size())
					next++;		// "-k <key>": clients often send the key, skip it
				ch->setKey("");
			}
		}
		else if (m == 'l')
		{
			if (adding)
			{
				if (next >= args.size())
				{
					srv.sendError(client, 461, "MODE +l", ERR_NEEDMOREPARAMS);
					continue ;
				}
				long limit = std::atol(args[next++].c_str());
				if (limit <= 0)
					continue ;	// "+l 0" or "+l abc": ignored
				std::ostringstream oss;
				oss << limit;
				param = oss.str();
				ch->setLimit(limit);
			}
			else
				ch->setLimit(0);
		}
		else if (m == 'o')
		{
			if (next >= args.size())
			{
				srv.sendError(client, 461, "MODE o", ERR_NEEDMOREPARAMS);
				continue ;
			}
			std::string nick = args[next++];
			Client* target = srv.find_by_nick(nick);
			if (!target)
			{
				srv.sendError(client, 401, nick, ERR_NOSUCHNICK);
				continue ;
			}
			if (!ch->isMember(target->getFd()))
			{
				srv.sendError(client, 441, nick + " " + name, ERR_USERNOTINCHANNEL);
				continue ;
			}
			if (adding)
				ch->addOperator(target->getFd());
			else
				ch->removeOperator(target->getFd());
			param = target->getNick();
		}
		else
		{
			srv.sendError(client, 472, std::string(1, m), ERR_UNKNOWNMODE);
			continue ;
		}

		// remember the change so the members can be told about it
		char sign = adding ? '+' : '-';
		if (sign != lastSign)
		{
			applied += sign;
			lastSign = sign;
		}
		applied += m;
		if (!param.empty())
			appliedParams += " " + param;
	}

	if (!applied.empty())
		srv.channel_send(*ch, client.getPrefix() + " MODE " + ch->getName() + " " + applied + appliedParams, -1);
}

// registry

CmdMap buildCommands()
{
	CmdMap cmds;

	cmds["PASS"] = new Pass();
	cmds["NICK"] = new Nick();
	cmds["USER"] = new User();
	cmds["QUIT"] = new Quit();
	cmds["PING"] = new Ping();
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
