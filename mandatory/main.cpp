#include <iostream>
#include <cstdlib>
#include <string>
#include "Server.hpp"

static bool parsePort(const char *str, unsigned int &port)
{
	char	*end = NULL;
	long	value = std::strtol(str, &end, 10);

	if (*end != '\0' || value < 1 || value > 65535)
		return false;
	port = static_cast<unsigned int>(value);
	return true;
}

int main(int argc, char **argv)
{
	if (argc != 3)
	{
		std::cerr << "Usage: " << argv[0] << " <port> <password>" << std::endl;
		return EXIT_FAILURE;
	}

	unsigned int	port;
	if (!parsePort(argv[1], port))
	{
		std::cerr << "Error: invalid port (expected 1-65535)." << std::endl;
		return EXIT_FAILURE;
	}

	std::string	password(argv[2]);
	if (password.empty())
	{
		std::cerr << "Error: password must not be empty." << std::endl;
		return EXIT_FAILURE;
	}

	try
	{
		Server	server(port, password);
		server.run();
	}
	catch (const std::exception &e)
	{
		std::cerr << "Fatal: " << e.what() << std::endl;
		return EXIT_FAILURE;
	}
	std::cout << "Server stopped gracefully." << std::endl;
	return EXIT_SUCCESS;
}
