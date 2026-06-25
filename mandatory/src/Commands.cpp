#include "Server.hpp"
#include <sstream>
#include <cstdlib>
#include <cctype>

static std::string	upper(const std::string &s)
{
	std::string	r = s;
	for (size_t i = 0; i < r.size(); ++i)
		if (r[i] >= 'a' && r[i] <= 'z')
			r[i] = static_cast<char>(r[i] - 'a' + 'A');
	return r;
}

static std::vector<std::string>	split(const std::string &s, char d)
{
	std::vector<std::string>	out;
	std::string					cur;
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] == d)
		{
			out.push_back(cur);
			cur.clear();
		}
		else
			cur += s[i];
	}
	out.push_back(cur);
	return out;
}

static bool	validNick(const std::string &n)
{
	if (n.empty() || n.size() > 30)
		return false;
	if (std::isdigit(static_cast<unsigned char>(n[0])) || n[0] == '#' || n[0] == ':')
		return false;
	for (size_t i = 0; i < n.size(); ++i)
	{
		char	ch = n[i];
		if (!std::isalnum(static_cast<unsigned char>(ch)) &&
			std::string("-_[]{}\\`|^").find(ch) == std::string::npos)
			return false;
	}
	return true;
}

static bool	validChanName(const std::string &n)
{
	if (n.size() < 2 || (n[0] != '#' && n[0] != '&'))
		return false;
	if (n.find(' ') != std::string::npos || n.find(',') != std::string::npos)
		return false;
	return true;
}

void	Server::dispatch(Client *c, Message &m)
{
	std::string	cmd = upper(m.command);

	if (cmd == "CAP")
	{
		if (!m.params.empty() && upper(m.params[0]) == "LS")
			queueSend(c, ":" + _name + " CAP * LS :\r\n");
		else if (!m.params.empty() && upper(m.params[0]) == "REQ")
			queueSend(c, ":" + _name + " CAP * NAK :" + (m.params.size() > 1 ? m.params[1] : "") + "\r\n");
		return;
	}
	if (cmd == "PASS")	return cmdPass(c, m);
	if (cmd == "NICK")	return cmdNick(c, m);
	if (cmd == "USER")	return cmdUser(c, m);
	if (cmd == "QUIT")	return cmdQuit(c, m);
	if (cmd == "PING")	return cmdPing(c, m);
	if (cmd == "PONG")	return;

	// Every command past this point requires a completed PASS/NICK/USER handshake.
	if (!c->isRegistered())
		return numeric(c, "451", ":You have not registered");

	if (cmd == "JOIN")		return cmdJoin(c, m);
	if (cmd == "PART")		return cmdPart(c, m);
	if (cmd == "PRIVMSG")	return cmdPrivmsg(c, m, false);
	if (cmd == "NOTICE")	return cmdPrivmsg(c, m, true);
	if (cmd == "KICK")		return cmdKick(c, m);
	if (cmd == "INVITE")	return cmdInvite(c, m);
	if (cmd == "TOPIC")		return cmdTopic(c, m);
	if (cmd == "MODE")		return cmdMode(c, m);
	if (cmd == "NAMES")		return cmdNames(c, m);
	if (cmd == "LIST")		return cmdList(c, m);

	numeric(c, "421", cmd + " :Unknown command");
}

void	Server::cmdPass(Client *c, Message &m)
{
	if (c->isRegistered())
		return numeric(c, "462", ":You may not reregister");
	if (m.params.empty())
		return numeric(c, "461", "PASS :Not enough parameters");
	c->setPassOk(m.params[0] == _password);
	tryRegister(c);
}

void	Server::cmdNick(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "431", ":No nickname given");
	std::string	nick = m.params[0];
	if (!validNick(nick))
		return numeric(c, "432", nick + " :Erroneous nickname");

	Client	*existing = findByNick(nick);
	if (existing && existing != c)
		return numeric(c, "433", nick + " :Nickname is already in use");
	if (existing == c)
		return;

	if (c->isRegistered())
	{
		// A registered client renaming itself: announce the change to itself and
		// to every channel it shares, then update the stored nick.
		std::string	msg = ":" + c->prefix() + " NICK :" + nick + "\r\n";
		queueSend(c, msg);
		for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it)
			if (it->second->hasMember(c->getFd()))
				broadcast(it->second, msg, c);
		c->setNick(nick);
		return;
	}
	c->setNick(nick);
	tryRegister(c);
}

void	Server::cmdUser(Client *c, Message &m)
{
	if (c->isRegistered())
		return numeric(c, "462", ":You may not reregister");
	if (m.params.size() < 4)
		return numeric(c, "461", "USER :Not enough parameters");
	c->setUser(m.params[0]);
	c->setReal(m.params[3]);
	tryRegister(c);
}

void	Server::cmdPing(Client *c, Message &m)
{
	std::string	token = m.params.empty() ? "" : m.params[0];
	queueSend(c, ":" + _name + " PONG " + _name + " :" + token + "\r\n");
}

void	Server::cmdQuit(Client *c, Message &m)
{
	std::string	reason = m.params.empty() ? "Client quit" : m.params.back();
	disconnect(c, "Quit: " + reason);
}

void	Server::cmdJoin(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "461", "JOIN :Not enough parameters");

	// JOIN takes parallel comma-separated lists: channels and their keys.
	std::vector<std::string>	names = split(m.params[0], ',');
	std::vector<std::string>	keys;
	if (m.params.size() > 1)
		keys = split(m.params[1], ',');

	for (size_t i = 0; i < names.size(); ++i)
	{
		const std::string	&cn = names[i];
		std::string			key = (i < keys.size()) ? keys[i] : "";
		if (!validChanName(cn))
		{
			numeric(c, "403", cn + " :No such channel");
			continue;
		}
		Channel	*ch = getOrCreateChannel(cn);
		if (ch->hasMember(c->getFd()))
			continue;
		if (ch->inviteOnly() && !ch->isInvited(c->getFd()))
		{
			numeric(c, "473", cn + " :Cannot join channel (+i)");
			continue;
		}
		if (ch->hasKey() && key != ch->getKey())
		{
			numeric(c, "475", cn + " :Cannot join channel (+k)");
			continue;
		}
		if (ch->hasLimit() && ch->members().size() >= ch->limit())
		{
			numeric(c, "471", cn + " :Cannot join channel (+l)");
			continue;
		}
		bool	first = ch->isEmpty();
		ch->addMember(c, first);	// the client that creates a channel is its first operator

		broadcast(ch, ":" + c->prefix() + " JOIN :" + ch->getName() + "\r\n", NULL);
		if (ch->getTopic().empty())
			numeric(c, "331", ch->getName() + " :No topic is set");
		else
			numeric(c, "332", ch->getName() + " :" + ch->getTopic());
		sendNames(c, ch);
	}
}

void	Server::cmdPart(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "461", "PART :Not enough parameters");
	std::string	reason = m.hasTrailing ? m.params.back() : "";
	std::vector<std::string>	names = split(m.params[0], ',');

	for (size_t i = 0; i < names.size(); ++i)
	{
		Channel	*ch = findChannel(names[i]);
		if (!ch)
		{
			numeric(c, "403", names[i] + " :No such channel");
			continue;
		}
		if (!ch->hasMember(c->getFd()))
		{
			numeric(c, "442", names[i] + " :You're not on that channel");
			continue;
		}
		std::string	msg = ":" + c->prefix() + " PART " + ch->getName();
		if (!reason.empty())
			msg += " :" + reason;
		msg += "\r\n";
		broadcast(ch, msg, NULL);
		ch->removeMember(c->getFd());
		removeChannelIfEmpty(ch);
	}
}

void	Server::cmdPrivmsg(Client *c, Message &m, bool notice)
{
	// NOTICE behaves like PRIVMSG but must never generate error replies.
	if (m.params.empty())
	{
		if (!notice)
			numeric(c, "411", ":No recipient given");
		return;
	}
	if (m.params.size() < 2)
	{
		if (!notice)
			numeric(c, "412", ":No text to send");
		return;
	}
	std::string	target = m.params[0];
	std::string	text = m.params.back();
	std::string	verb = notice ? "NOTICE" : "PRIVMSG";

	if (validChanName(target))
	{
		Channel	*ch = findChannel(target);
		if (!ch)
		{
			if (!notice)
				numeric(c, "403", target + " :No such channel");
			return;
		}
		if (!ch->hasMember(c->getFd()))
		{
			if (!notice)
				numeric(c, "404", target + " :Cannot send to channel");
			return;
		}
		broadcast(ch, ":" + c->prefix() + " " + verb + " " + ch->getName() + " :" + text + "\r\n", c);
		return;
	}
	Client	*dst = findByNick(target);
	if (!dst)
	{
		if (!notice)
			numeric(c, "401", target + " :No such nick/channel");
		return;
	}
	queueSend(dst, ":" + c->prefix() + " " + verb + " " + target + " :" + text + "\r\n");
}

void	Server::cmdKick(Client *c, Message &m)
{
	if (m.params.size() < 2)
		return numeric(c, "461", "KICK :Not enough parameters");
	Channel	*ch = findChannel(m.params[0]);
	if (!ch)
		return numeric(c, "403", m.params[0] + " :No such channel");
	if (!ch->hasMember(c->getFd()))
		return numeric(c, "442", m.params[0] + " :You're not on that channel");
	if (!ch->isOperator(c->getFd()))
		return numeric(c, "482", m.params[0] + " :You're not channel operator");

	Client	*target = findByNick(m.params[1]);
	if (!target || !ch->hasMember(target->getFd()))
		return numeric(c, "441", m.params[1] + " " + m.params[0] + " :They aren't on that channel");

	std::string	reason = (m.params.size() > 2) ? m.params.back() : c->getNick();
	broadcast(ch, ":" + c->prefix() + " KICK " + ch->getName() + " " + target->getNick() + " :" + reason + "\r\n", NULL);
	ch->removeMember(target->getFd());
	removeChannelIfEmpty(ch);
}

void	Server::cmdInvite(Client *c, Message &m)
{
	if (m.params.size() < 2)
		return numeric(c, "461", "INVITE :Not enough parameters");
	Client	*target = findByNick(m.params[0]);
	Channel	*ch = findChannel(m.params[1]);
	if (!ch)
		return numeric(c, "403", m.params[1] + " :No such channel");
	if (!ch->hasMember(c->getFd()))
		return numeric(c, "442", m.params[1] + " :You're not on that channel");
	if (!ch->isOperator(c->getFd()))
		return numeric(c, "482", m.params[1] + " :You're not channel operator");
	if (!target)
		return numeric(c, "401", m.params[0] + " :No such nick/channel");
	if (ch->hasMember(target->getFd()))
		return numeric(c, "443", target->getNick() + " " + ch->getName() + " :is already on channel");

	ch->invite(target->getFd());
	numeric(c, "341", target->getNick() + " " + ch->getName());
	queueSend(target, ":" + c->prefix() + " INVITE " + target->getNick() + " :" + ch->getName() + "\r\n");
}

void	Server::cmdTopic(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "461", "TOPIC :Not enough parameters");
	Channel	*ch = findChannel(m.params[0]);
	if (!ch)
		return numeric(c, "403", m.params[0] + " :No such channel");
	if (!ch->hasMember(c->getFd()))
		return numeric(c, "442", m.params[0] + " :You're not on that channel");

	// No new topic argument means the client only wants to read the topic.
	if (m.params.size() < 2 && !m.hasTrailing)
	{
		if (ch->getTopic().empty())
			numeric(c, "331", ch->getName() + " :No topic is set");
		else
			numeric(c, "332", ch->getName() + " :" + ch->getTopic());
		return;
	}
	if (ch->topicLocked() && !ch->isOperator(c->getFd()))
		return numeric(c, "482", ch->getName() + " :You're not channel operator");

	ch->setTopic(m.params.back());
	broadcast(ch, ":" + c->prefix() + " TOPIC " + ch->getName() + " :" + ch->getTopic() + "\r\n", NULL);
}

void	Server::cmdMode(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "461", "MODE :Not enough parameters");
	std::string	target = m.params[0];

	if (!validChanName(target))
	{
		// User modes are not implemented: only allow querying your own.
		if (findByNick(target) == c)
			numeric(c, "221", "+");
		else
			numeric(c, "502", ":Cannot change mode for other users");
		return;
	}

	Channel	*ch = findChannel(target);
	if (!ch)
		return numeric(c, "403", target + " :No such channel");

	if (m.params.size() < 2)
		return numeric(c, "324", ch->getName() + " " + ch->modeString());

	if (!ch->isOperator(c->getFd()))
		return numeric(c, "482", ch->getName() + " :You're not channel operator");

	// Walk the mode string left to right. '+'/'-' flips the current direction;
	// k, l and o each consume the next positional parameter (argIdx). We rebuild
	// doneFlags/doneArgs so the broadcast echoes exactly the changes applied.
	std::string	modes = m.params[1];
	size_t		argIdx = 2;
	bool		adding = true;
	std::string	doneFlags;
	std::string	doneArgs;
	char		lastSign = 0;

	for (size_t i = 0; i < modes.size(); ++i)
	{
		char	mc = modes[i];
		if (mc == '+' || mc == '-')
		{
			adding = (mc == '+');
			continue;
		}
		char	sign = adding ? '+' : '-';
		switch (mc)
		{
			case 'i':
				ch->setInviteOnly(adding);
				break;
			case 't':
				ch->setTopicLocked(adding);
				break;
			case 'k':
				if (adding)
				{
					if (argIdx >= m.params.size())
						continue;
					ch->setHasKey(true);
					ch->setKey(m.params[argIdx]);
					doneArgs += " " + m.params[argIdx++];
				}
				else
					ch->setHasKey(false);
				break;
			case 'l':
				if (adding)
				{
					if (argIdx >= m.params.size())
						continue;
					long	lim = std::strtol(m.params[argIdx].c_str(), NULL, 10);
					if (lim <= 0)
						continue;
					ch->setLimit(static_cast<size_t>(lim));
					doneArgs += " " + m.params[argIdx++];
				}
				else
					ch->clearLimit();
				break;
			case 'o':
			{
				if (argIdx >= m.params.size())
					continue;
				Client	*t = findByNick(m.params[argIdx]);
				if (!t || !ch->hasMember(t->getFd()))
				{
					numeric(c, "441", m.params[argIdx] + " " + ch->getName() + " :They aren't on that channel");
					argIdx++;
					continue;
				}
				if (adding)
					ch->addOperator(t->getFd());
				else
					ch->removeOperator(t->getFd());
				doneArgs += " " + m.params[argIdx++];
				break;
			}
			default:
				numeric(c, "472", std::string(1, mc) + " :is unknown mode char to me");
				continue;
		}
		if (sign != lastSign)
		{
			doneFlags += sign;
			lastSign = sign;
		}
		doneFlags += mc;
	}
	if (!doneFlags.empty())
		broadcast(ch, ":" + c->prefix() + " MODE " + ch->getName() + " " + doneFlags + doneArgs + "\r\n", NULL);
}

void	Server::sendNames(Client *c, Channel *ch)
{
	std::string	list;
	const std::map<int, Client*>	&mem = ch->members();
	for (std::map<int, Client*>::const_iterator it = mem.begin(); it != mem.end(); ++it)
	{
		if (!list.empty())
			list += " ";
		if (ch->isOperator(it->first))
			list += "@";	// operators are prefixed with '@' in the NAMES list
		list += it->second->getNick();
	}
	numeric(c, "353", "= " + ch->getName() + " :" + list);
	numeric(c, "366", ch->getName() + " :End of /NAMES list");
}

void	Server::cmdNames(Client *c, Message &m)
{
	if (m.params.empty())
		return numeric(c, "366", "* :End of /NAMES list");
	Channel	*ch = findChannel(m.params[0]);
	if (!ch)
		return numeric(c, "366", m.params[0] + " :End of /NAMES list");
	sendNames(c, ch);
}

void	Server::cmdList(Client *c, Message &m)
{
	(void)m;
	numeric(c, "321", "Channel :Users  Name");
	for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it)
	{
		Channel	*ch = it->second;
		std::ostringstream	oss;
		oss << ch->members().size();
		numeric(c, "322", ch->getName() + " " + oss.str() + " :" + ch->getTopic());
	}
	numeric(c, "323", ":End of /LIST");
}
