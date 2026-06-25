#include "Client.hpp"

Client::Client(int fd, const std::string &host)
	: _fd(fd), _host(host), _passOk(false), _nickSet(false),
	  _userSet(false), _registered(false)
{
}

Client::~Client() {}

int					Client::getFd() const		{ return _fd; }
const std::string	&Client::getNick() const	{ return _nick; }
const std::string	&Client::getUser() const	{ return _user; }
const std::string	&Client::getReal() const	{ return _real; }
const std::string	&Client::getHost() const	{ return _host; }
std::string			&Client::inBuf()			{ return _inBuf; }
std::string			&Client::outBuf()			{ return _outBuf; }

bool	Client::passOk() const			{ return _passOk; }
bool	Client::nickSet() const			{ return _nickSet; }
bool	Client::userSet() const			{ return _userSet; }
bool	Client::isRegistered() const	{ return _registered; }

void	Client::setNick(const std::string &n)	{ _nick = n; _nickSet = true; }
void	Client::setUser(const std::string &u)	{ _user = u; _userSet = true; }
void	Client::setReal(const std::string &r)	{ _real = r; }
void	Client::setPassOk(bool v)				{ _passOk = v; }
void	Client::setRegistered(bool v)			{ _registered = v; }

std::string	Client::prefix() const
{
	return _nick + "!" + _user + "@" + _host;
}
