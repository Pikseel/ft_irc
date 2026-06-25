#include "Channel.hpp"
#include "Client.hpp"
#include <sstream>

Channel::Channel(const std::string &name)
	: _name(name), _inviteOnly(false), _topicLocked(false),
	  _hasKey(false), _hasLimit(false), _limit(0)
{
}

Channel::~Channel() {}

const std::string	&Channel::getName() const	{ return _name; }
const std::string	&Channel::getTopic() const	{ return _topic; }
const std::string	&Channel::getKey() const	{ return _key; }
void	Channel::setTopic(const std::string &t)	{ _topic = t; }
void	Channel::setKey(const std::string &k)	{ _key = k; }

void	Channel::addMember(Client *c, bool op)
{
	_members[c->getFd()] = c;
	if (op)
		_ops.insert(c->getFd());
	_invited.erase(c->getFd());
}

void	Channel::removeMember(int fd)
{
	_members.erase(fd);
	_ops.erase(fd);
	_invited.erase(fd);
}

bool	Channel::hasMember(int fd) const	{ return _members.count(fd) != 0; }
bool	Channel::isOperator(int fd) const	{ return _ops.count(fd) != 0; }
void	Channel::addOperator(int fd)		{ if (hasMember(fd)) _ops.insert(fd); }
void	Channel::removeOperator(int fd)		{ _ops.erase(fd); }

void	Channel::invite(int fd)				{ _invited.insert(fd); }
bool	Channel::isInvited(int fd) const	{ return _invited.count(fd) != 0; }
void	Channel::removeInvite(int fd)		{ _invited.erase(fd); }

bool	Channel::isEmpty() const					{ return _members.empty(); }
const std::map<int, Client*>	&Channel::members() const	{ return _members; }

bool	Channel::inviteOnly() const		{ return _inviteOnly; }
void	Channel::setInviteOnly(bool v)	{ _inviteOnly = v; }
bool	Channel::topicLocked() const	{ return _topicLocked; }
void	Channel::setTopicLocked(bool v)	{ _topicLocked = v; }
bool	Channel::hasKey() const			{ return _hasKey; }
void	Channel::setHasKey(bool v)		{ _hasKey = v; if (!v) _key.clear(); }
bool	Channel::hasLimit() const		{ return _hasLimit; }
size_t	Channel::limit() const			{ return _limit; }
void	Channel::setLimit(size_t l)		{ _hasLimit = true; _limit = l; }
void	Channel::clearLimit()			{ _hasLimit = false; _limit = 0; }

std::string	Channel::modeString() const
{
	std::string	flags = "+";
	std::string	args;

	if (_inviteOnly)
		flags += "i";
	if (_topicLocked)
		flags += "t";
	if (_hasKey)
	{
		flags += "k";
		args += " " + _key;
	}
	if (_hasLimit)
	{
		std::ostringstream	oss;
		oss << _limit;
		flags += "l";
		args += " " + oss.str();
	}
	return flags + args;
}
