#ifndef CLIENT_HPP
#define CLIENT_HPP

#include <string>

class Client
{
	private:
		int			_fd;
		std::string	_nick;
		std::string	_user;
		std::string	_real;
		std::string	_host;
		std::string	_inBuf;
		std::string	_outBuf;
		bool		_passOk;
		bool		_nickSet;
		bool		_userSet;
		bool		_registered;

		Client(const Client &other);
		Client &operator=(const Client &other);

	public:
		Client(int fd, const std::string &host);
		~Client();

		int					getFd() const;
		const std::string	&getNick() const;
		const std::string	&getUser() const;
		const std::string	&getReal() const;
		const std::string	&getHost() const;
		std::string			&inBuf();
		std::string			&outBuf();

		bool	passOk() const;
		bool	nickSet() const;
		bool	userSet() const;
		bool	isRegistered() const;

		void	setNick(const std::string &n);
		void	setUser(const std::string &u);
		void	setReal(const std::string &r);
		void	setPassOk(bool v);
		void	setRegistered(bool v);

		std::string	prefix() const;
};

#endif
