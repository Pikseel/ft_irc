#include "Server.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

Server	*Server::_instance = NULL;

Server::Server(unsigned int port, const std::string &password)
	: _listenFd(-1), _port(port), _password(password), _name("ircserv"),
	  _running(false)
{
	_instance = this;
	setupSocket();
}

Server::~Server()
{
	for (std::map<int, Client*>::iterator it = _clients.begin(); it != _clients.end(); ++it)
	{
		close(it->first);
		delete it->second;
	}
	for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it)
		delete it->second;
	if (_listenFd != -1)
		close(_listenFd);
	_instance = NULL;
}

void	Server::setupSocket()
{
	_listenFd = socket(AF_INET, SOCK_STREAM, 0);
	if (_listenFd < 0)
		throw std::runtime_error("socket() failed");

	int	yes = 1;
	if (setsockopt(_listenFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0)
		throw std::runtime_error("setsockopt() failed");
	if (fcntl(_listenFd, F_SETFL, O_NONBLOCK) < 0)
		throw std::runtime_error("fcntl() failed");

	struct sockaddr_in	addr;
	std::memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY;
	addr.sin_port = htons(static_cast<uint16_t>(_port));

	if (bind(_listenFd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0)
		throw std::runtime_error("bind() failed (port in use?)");
	if (listen(_listenFd, SOMAXCONN) < 0)
		throw std::runtime_error("listen() failed");

	addPollFd(_listenFd, POLLIN);
	std::cout << "Server listening on port " << _port << "..." << std::endl;
}

void	Server::addPollFd(int fd, short events)
{
	struct pollfd	pfd;
	pfd.fd = fd;
	pfd.events = events;
	pfd.revents = 0;
	_pfds.push_back(pfd);
}

void	Server::removePollFd(int fd)
{
	for (std::vector<struct pollfd>::iterator it = _pfds.begin(); it != _pfds.end(); ++it)
	{
		if (it->fd == fd)
		{
			_pfds.erase(it);
			return;
		}
	}
}

void	Server::setPollOut(int fd, bool on)
{
	for (std::vector<struct pollfd>::iterator it = _pfds.begin(); it != _pfds.end(); ++it)
	{
		if (it->fd == fd)
		{
			if (on)
				it->events |= POLLOUT;
			else
				it->events &= ~POLLOUT;
			return;
		}
	}
}

void	Server::run()
{
	_running = true;
	std::signal(SIGINT, Server::signalHandler);
	std::signal(SIGTERM, Server::signalHandler);
	std::signal(SIGPIPE, SIG_IGN);

	while (_running)
	{
		int	ready = poll(&_pfds[0], _pfds.size(), -1);
		if (ready < 0)
		{
			// poll() can only fail here because it was interrupted by a signal.
			// If that signal was our shutdown handler it cleared _running, so we
			// leave the loop; otherwise the interruption is harmless and we poll
			// again. We never branch on errno: control flow stays poll-driven.
			if (!_running)
				break;
			continue;
		}
		// A handler (e.g. QUIT, KICK, a disconnect) may add or remove entries
		// from _pfds mid-iteration, which would invalidate indices/iterators.
		// Iterating a copy keeps this pass stable; the next poll() sees the
		// updated set. Every fd access below is still re-validated via _clients.
		std::vector<struct pollfd>	snapshot = _pfds;
		for (size_t i = 0; i < snapshot.size(); ++i)
		{
			int		fd = snapshot[i].fd;
			short	re = snapshot[i].revents;
			if (re == 0)
				continue;
			if (fd == _listenFd)
			{
				acceptClient();
				continue;
			}
			if (re & (POLLHUP | POLLERR | POLLNVAL))
			{
				std::map<int, Client*>::iterator it = _clients.find(fd);
				if (it != _clients.end())
					disconnect(it->second, "Connection error");
				continue;
			}
			if (re & POLLIN)
				readClient(fd);
			// readClient may have disconnected and freed this fd, so confirm the
			// client still exists before draining its write buffer.
			if (_clients.count(fd) && (re & POLLOUT))
				writeClient(fd);
		}
	}
}

void	Server::stop()
{
	_running = false;
}

void	Server::signalHandler(int sig)
{
	(void)sig;
	if (_instance)
		_instance->stop();
}

void	Server::acceptClient()
{
	struct sockaddr_in	addr;
	socklen_t			len = sizeof(addr);
	int	fd = accept(_listenFd, reinterpret_cast<struct sockaddr*>(&addr), &len);
	if (fd < 0)
		return;
	if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
	{
		close(fd);
		return;
	}
	std::string	host = inet_ntoa(addr.sin_addr);
	_clients[fd] = new Client(fd, host);
	addPollFd(fd, POLLIN);
	std::cout << "Client connected (fd " << fd << ", " << host << ")" << std::endl;
}

void	Server::readClient(int fd)
{
	std::map<int, Client*>::iterator it = _clients.find(fd);
	if (it == _clients.end())
		return;
	Client	*c = it->second;

	char	buf[4096];
	ssize_t	n = recv(fd, buf, sizeof(buf), 0);
	if (n <= 0)
	{
		// recv() == 0 means the peer closed; < 0 means a read error. In both
		// cases (we only read after POLLIN) we drop the client.
		disconnect(c, "Client closed connection");
		return;
	}
	c->inBuf().append(buf, n);
	if (c->inBuf().size() > 65536)
	{
		// A client that never sends a newline must not grow our memory forever.
		disconnect(c, "Input buffer overflow");
		return;
	}
	processBuffer(c);
}

void	Server::writeClient(int fd)
{
	std::map<int, Client*>::iterator it = _clients.find(fd);
	if (it == _clients.end())
		return;
	Client	*c = it->second;
	std::string	&out = c->outBuf();
	if (out.empty())
	{
		setPollOut(fd, false);
		return;
	}
	ssize_t	n = send(fd, out.c_str(), out.size(), 0);
	if (n < 0)
	{
		disconnect(c, "send() failed");
		return;
	}
	// Only what was actually sent is removed; the rest is retried on next POLLOUT.
	out.erase(0, n);
	if (out.empty())
		setPollOut(fd, false);
}

void	Server::queueSend(Client *c, const std::string &msg)
{
	c->outBuf().append(msg);
	setPollOut(c->getFd(), true);
}

void	Server::processBuffer(Client *c)
{
	int			fd = c->getFd();
	std::string	&in = c->inBuf();
	size_t		pos;
	// Execute every complete line currently buffered. Bytes after the last
	// newline stay in the buffer until the rest of that command arrives.
	while ((pos = in.find('\n')) != std::string::npos)
	{
		std::string	line = in.substr(0, pos);
		in.erase(0, pos + 1);
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		if (line.empty())
			continue;
		Message	m = parse(line);
		if (!m.command.empty())
			dispatch(c, m);
		// QUIT (or a fatal error) inside dispatch() can delete this client; if
		// its fd is gone we must stop touching c and its buffer immediately.
		if (_clients.find(fd) == _clients.end())
			return;
	}
}

void	Server::disconnect(Client *c, const std::string &reason)
{
	int	fd = c->getFd();
	std::cout << "Client disconnected (fd " << fd << "): " << reason << std::endl;

	std::string	quit = ":" + c->prefix() + " QUIT :" + reason + "\r\n";
	std::vector<Channel*>	toClean;
	for (std::map<std::string, Channel*>::iterator it = _channels.begin(); it != _channels.end(); ++it)
	{
		Channel	*ch = it->second;
		if (ch->hasMember(fd))
		{
			ch->removeMember(fd);
			broadcast(ch, quit, NULL);
			toClean.push_back(ch);
		}
	}
	// Delete now-empty channels only after the loop, so we never erase from
	// _channels while iterating it.
	for (size_t i = 0; i < toClean.size(); ++i)
		removeChannelIfEmpty(toClean[i]);

	removePollFd(fd);
	_clients.erase(fd);
	close(fd);
	delete c;
}

Client	*Server::findByNick(const std::string &nick)
{
	for (std::map<int, Client*>::iterator it = _clients.begin(); it != _clients.end(); ++it)
	{
		if (it->second->getNick() == nick)
			return it->second;
	}
	return NULL;
}

// Channel names are case-insensitive in IRC, so we key the map by a lowercased
// name while keeping the original spelling inside the Channel object.
static std::string	toLower(const std::string &s)
{
	std::string	r = s;
	for (size_t i = 0; i < r.size(); ++i)
		if (r[i] >= 'A' && r[i] <= 'Z')
			r[i] = static_cast<char>(r[i] - 'A' + 'a');
	return r;
}

Channel	*Server::findChannel(const std::string &name)
{
	std::map<std::string, Channel*>::iterator it = _channels.find(toLower(name));
	if (it != _channels.end())
		return it->second;
	return NULL;
}

Channel	*Server::getOrCreateChannel(const std::string &name)
{
	std::string	key = toLower(name);
	std::map<std::string, Channel*>::iterator it = _channels.find(key);
	if (it != _channels.end())
		return it->second;
	Channel	*ch = new Channel(name);
	_channels[key] = ch;
	return ch;
}

void	Server::removeChannelIfEmpty(Channel *ch)
{
	if (ch->isEmpty())
	{
		_channels.erase(toLower(ch->getName()));
		delete ch;
	}
}

void	Server::numeric(Client *c, const std::string &code, const std::string &text)
{
	// Numeric replies are addressed to the client's nick, or "*" before one is set.
	std::string	nick = c->getNick().empty() ? "*" : c->getNick();
	queueSend(c, ":" + _name + " " + code + " " + nick + " " + text + "\r\n");
}

void	Server::broadcast(Channel *ch, const std::string &msg, Client *except)
{
	const std::map<int, Client*>	&mem = ch->members();
	for (std::map<int, Client*>::const_iterator it = mem.begin(); it != mem.end(); ++it)
	{
		if (it->second != except)
			queueSend(it->second, msg);
	}
}

void	Server::tryRegister(Client *c)
{
	if (c->isRegistered() || !c->nickSet() || !c->userSet())
		return;
	if (!c->passOk())
	{
		// NICK and USER are set but the password was wrong: report it and stay
		// unregistered. A later correct PASS can still complete registration.
		numeric(c, "464", ":Password incorrect");
		return;
	}
	c->setRegistered(true);
	numeric(c, "001", ":Welcome to the ft_irc network, " + c->getNick());
	numeric(c, "002", ":Your host is " + _name + ", running ft_irc");
	numeric(c, "003", ":This server is running ft_irc");
	numeric(c, "004", _name + " ft_irc o itklo");
	numeric(c, "375", ":- " + _name + " Message of the day -");
	numeric(c, "372", ":- Welcome to ft_irc. Enjoy your stay!");
	numeric(c, "376", ":End of /MOTD command");
}

// Parse one IRC line of the form "[:prefix] COMMAND [params...] [:trailing]".
// Any client-supplied prefix is ignored. The trailing parameter (everything
// after " :") keeps its spaces and is stored as the final entry of params.
Message	Server::parse(const std::string &line) const
{
	Message		m;
	std::string	s = line;
	size_t		i = 0;

	if (!s.empty() && s[0] == ':')
	{
		size_t sp = s.find(' ');
		if (sp == std::string::npos)
			return m;
		i = sp + 1;
	}
	while (i < s.size() && s[i] == ' ')
		++i;

	size_t	start = i;
	while (i < s.size() && s[i] != ' ')
		++i;
	m.command = s.substr(start, i - start);

	while (i < s.size())
	{
		while (i < s.size() && s[i] == ' ')
			++i;
		if (i >= s.size())
			break;
		if (s[i] == ':')
		{
			m.params.push_back(s.substr(i + 1));
			m.hasTrailing = true;
			break;
		}
		start = i;
		while (i < s.size() && s[i] != ' ')
			++i;
		m.params.push_back(s.substr(start, i - start));
	}
	return m;
}
