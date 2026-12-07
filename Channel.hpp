#ifndef CHANNEL_HPP
#define CHANNEL_HPP

#include <string>
#include <set>

// one IRC channel (#name). it only stores data: who is in it, who is operator,
// who was invited, the topic and the modes. the commands (JOIN, PART, KICK...)
// live in Commands.cpp and use this class.
//
// clients are stored by fd, the same key as Server::_clientMap, so to get a
// member's nick: srv.find_by_fd(fd)->getNick()
class Channel
{
	private:
		std::string		_name;				// "#chan", includes the '#'
		std::string		_topic;				// "" = no topic set
		std::string		_key;				// mode k: password to join, "" = none
		size_t			_limit;				// mode l: max members, 0 = no limit
		bool			_inviteOnly;		// mode i: only invited clients can join
		bool			_topicRestricted;	// mode t: only operators can change the topic
		std::set<int>	_members;			// fds of everyone in the channel
		std::set<int>	_operators;			// fds of the operators (always also members)
		std::set<int>	_invited;			// fds invited with INVITE, used by mode i

	public:
		Channel();
		Channel(const std::string& name);
		Channel(const Channel& other);
		Channel& operator=(const Channel& other);
		~Channel();

		const std::string& getName() const;

		// topic
		const std::string& getTopic() const;
		void setTopic(const std::string& topic);

		// modes
		const std::string& getKey() const;
		void setKey(const std::string& key);		// "" removes the key
		size_t getLimit() const;
		void setLimit(size_t limit);				// 0 removes the limit
		bool isInviteOnly() const;
		void setInviteOnly(bool on);
		bool isTopicRestricted() const;
		void setTopicRestricted(bool on);

		// members
		void addMember(int fd);
		void removeMember(int fd);					// also takes away operator
		bool isMember(int fd) const;
		size_t memberCount() const;
		bool empty() const;
		const std::set<int>& getMembers() const;

		// operators
		void addOperator(int fd);
		void removeOperator(int fd);
		bool isOperator(int fd) const;

		// invites
		void invite(int fd);
		void uninvite(int fd);
		bool isInvited(int fd) const;

		// removes fd from members, operators AND invites. used when a client
		// disconnects: its fd can be reused by a new client, which must not
		// inherit an old invite or operator status
		void forget(int fd);
};

#endif
