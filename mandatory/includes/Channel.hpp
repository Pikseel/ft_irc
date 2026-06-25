#ifndef CHANNEL_HPP
#define CHANNEL_HPP

#include <string>
#include <map>
#include <set>

class Client;

class Channel
{
	private:
		std::string				_name;
		std::string				_topic;
		std::string				_key;
		std::map<int, Client*>	_members;
		std::set<int>			_ops;
		std::set<int>			_invited;
		bool					_inviteOnly;
		bool					_topicLocked;
		bool					_hasKey;
		bool					_hasLimit;
		size_t					_limit;

		Channel(const Channel &other);
		Channel &operator=(const Channel &other);

	public:
		Channel(const std::string &name);
		~Channel();

		const std::string	&getName() const;
		const std::string	&getTopic() const;
		const std::string	&getKey() const;
		void				setTopic(const std::string &t);
		void				setKey(const std::string &k);

		void	addMember(Client *c, bool op);
		void	removeMember(int fd);
		bool	hasMember(int fd) const;
		bool	isOperator(int fd) const;
		void	addOperator(int fd);
		void	removeOperator(int fd);

		void	invite(int fd);
		bool	isInvited(int fd) const;
		void	removeInvite(int fd);

		bool	isEmpty() const;
		const std::map<int, Client*>	&members() const;

		bool	inviteOnly() const;	 void setInviteOnly(bool v);
		bool	topicLocked() const; void setTopicLocked(bool v);
		bool	hasKey() const;		 void setHasKey(bool v);
		bool	hasLimit() const;	 size_t limit() const;
		void	setLimit(size_t l);	 void clearLimit();

		std::string	modeString() const;
};

#endif
