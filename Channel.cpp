#include "Channel.hpp"

// canonical form

Channel::Channel()
	: _name(""), _topic(""), _key(""), _limit(0), _inviteOnly(false), _topicRestricted(false) {}

Channel::Channel(const std::string& name)
	: _name(name), _topic(""), _key(""), _limit(0), _inviteOnly(false), _topicRestricted(false) {}

Channel::Channel(const Channel& other) { *this = other; }

Channel& Channel::operator=(const Channel& other)
{
	if (this != &other)
	{
		_name = other._name;
		_topic = other._topic;
		_key = other._key;
		_limit = other._limit;
		_inviteOnly = other._inviteOnly;
		_topicRestricted = other._topicRestricted;
		_members = other._members;
		_operators = other._operators;
		_invited = other._invited;
	}
	return *this;
}

Channel::~Channel() {}

const std::string& Channel::getName() const { return _name; }

// topic

const std::string& Channel::getTopic() const { return _topic; }
void Channel::setTopic(const std::string& topic) { _topic = topic; }

// modes

const std::string& Channel::getKey() const { return _key; }
void Channel::setKey(const std::string& key) { _key = key; }
size_t Channel::getLimit() const { return _limit; }
void Channel::setLimit(size_t limit) { _limit = limit; }
bool Channel::isInviteOnly() const { return _inviteOnly; }
void Channel::setInviteOnly(bool on) { _inviteOnly = on; }
bool Channel::isTopicRestricted() const { return _topicRestricted; }
void Channel::setTopicRestricted(bool on) { _topicRestricted = on; }

// members

void Channel::addMember(int fd) { _members.insert(fd); }

void Channel::removeMember(int fd)
{
	_members.erase(fd);
	_operators.erase(fd);
}

bool Channel::isMember(int fd) const { return _members.count(fd) > 0; }
size_t Channel::memberCount() const { return _members.size(); }
bool Channel::empty() const { return _members.empty(); }
const std::set<int>& Channel::getMembers() const { return _members; }

// operators

void Channel::addOperator(int fd) { _operators.insert(fd); }
void Channel::removeOperator(int fd) { _operators.erase(fd); }
bool Channel::isOperator(int fd) const { return _operators.count(fd) > 0; }

// invites

void Channel::invite(int fd) { _invited.insert(fd); }
void Channel::uninvite(int fd) { _invited.erase(fd); }
bool Channel::isInvited(int fd) const { return _invited.count(fd) > 0; }

void Channel::forget(int fd)
{
	_members.erase(fd);
	_operators.erase(fd);
	_invited.erase(fd);
}
