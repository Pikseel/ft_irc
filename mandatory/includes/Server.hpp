#ifndef SERVER_HPP
#define SERVER_HPP

#include <string>
#include <map>
#include <vector>
#include <poll.h>
#include "Client.hpp"
#include "Channel.hpp"

#define DEFAULT_PORT 6667

struct Message
{
	std::string					command;
	std::vector<std::string>	params;
	bool						hasTrailing;
	Message() : hasTrailing(false) {}
};

class Server
{
	private:
		int							_listenFd;
		unsigned int				_port;
		std::string					_password;
		std::string					_name;
		bool						_running;
		std::map<int, Client*>		_clients;
		std::map<std::string, Channel*>	_channels;
		std::vector<struct pollfd>	_pfds;
		static Server				*_instance;

		Server(const Server &other);
		Server &operator=(const Server &other);

		void	setupSocket();
		void	addPollFd(int fd, short events);
		void	removePollFd(int fd);
		void	setPollOut(int fd, bool on);
		void	acceptClient();
		void	readClient(int fd);
		void	writeClient(int fd);
		void	queueSend(Client *c, const std::string &msg);
		void	processBuffer(Client *c);
		void	disconnect(Client *c, const std::string &reason);

		Client		*findByNick(const std::string &nick);
		Channel		*findChannel(const std::string &name);
		Channel		*getOrCreateChannel(const std::string &name);
		void		removeChannelIfEmpty(Channel *ch);
		void		numeric(Client *c, const std::string &code, const std::string &text);
		void		tryRegister(Client *c);
		void		broadcast(Channel *ch, const std::string &msg, Client *except);

		Message	parse(const std::string &line) const;
		void	dispatch(Client *c, Message &m);

		void	cmdPass(Client *c, Message &m);
		void	cmdNick(Client *c, Message &m);
		void	cmdUser(Client *c, Message &m);
		void	cmdPing(Client *c, Message &m);
		void	cmdQuit(Client *c, Message &m);
		void	cmdJoin(Client *c, Message &m);
		void	cmdPart(Client *c, Message &m);
		void	cmdPrivmsg(Client *c, Message &m, bool notice);
		void	cmdKick(Client *c, Message &m);
		void	cmdInvite(Client *c, Message &m);
		void	cmdTopic(Client *c, Message &m);
		void	cmdMode(Client *c, Message &m);
		void	cmdNames(Client *c, Message &m);
		void	cmdList(Client *c, Message &m);
		void	sendNames(Client *c, Channel *ch);

	public:
		Server(unsigned int port, const std::string &password);
		~Server();

		void			run();
		void			stop();
		static void		signalHandler(int sig);
};

#endif
