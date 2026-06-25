*This project has been created as part of the 42 curriculum by mecavus and emrozmen.*

# ft_irc

## Description

`ft_irc` is an **Internet Relay Chat (IRC) server** written in C++98. It lets real
IRC clients connect over TCP/IP, authenticate with a password, register a
nickname and username, join channels, exchange private and channel messages, and
manage channels through operator commands.

The server is single-threaded and fully non-blocking: a **single `poll()`** call
multiplexes the listening socket and every client socket for both reading and
writing. No forking is used, and the server is designed never to crash — partial
input is buffered and reassembled, and abrupt client disconnections are handled
gracefully.

### Features

- Password authentication (`PASS`) and registration (`NICK`, `USER`)
- Channels with operators and regular users
- Messaging: `PRIVMSG`, `NOTICE` (to users and channels)
- Channel management: `JOIN`, `PART`, `TOPIC`, `KICK`, `INVITE`, `NAMES`, `LIST`
- Channel modes via `MODE`:
  - `i` — invite-only
  - `t` — topic settable by operators only
  - `k` — channel key (password)
  - `o` — grant/revoke operator privilege
  - `l` — user limit
- Session control: `PING`/`PONG`, `QUIT`
- Standard IRC numeric replies

## Instructions

### Compilation

```bash
make          # builds the ./ircserv executable
make clean    # removes object files
make fclean   # removes object files and the executable
make re       # full rebuild
```

The project compiles with `c++ -Wall -Wextra -Werror -std=c++98`.

### Execution

```bash
./ircserv <port> <password>
```

- `port` — TCP port to listen on (1–65535)
- `password` — password every client must send with `PASS`

Example:

```bash
./ircserv 6667 mysecret
```

### Connecting

Use any IRC client (the reference client for evaluation is **irssi**), or test
manually with `nc`:

```bash
nc -C 127.0.0.1 6667
PASS mysecret
NICK alice
USER alice 0 * :Alice Example
JOIN #general
PRIVMSG #general :Hello everyone!
```

With irssi:

```bash
irssi
/connect 127.0.0.1 6667 mysecret
/nick alice
/join #general
```

## Usage examples

```text
MODE #general +i              # make channel invite-only
INVITE bob #general           # invite bob
MODE #general +o bob          # give bob operator status
MODE #general +k secret       # set a channel key
MODE #general +l 20           # limit channel to 20 users
TOPIC #general :Welcome!      # set the topic
KICK #general bob :spamming   # remove bob from the channel
```

## Technical choices

- **One `poll()` for all I/O.** Each client owns an input buffer (incoming bytes
  are accumulated until a full `\r\n`/`\n`-terminated line is available) and an
  output buffer (drained only when the socket is writable, signalled by
  `POLLOUT`). This guarantees non-blocking behaviour with a single multiplexer.
- **Non-blocking sockets** via `fcntl(fd, F_SETFL, O_NONBLOCK)`.
- **No memory leaks / no crashes**: verified with `valgrind` under multi-client
  load, partial input, and abrupt disconnects.
- Source layout:
  - `mandatory/main.cpp` — entry point and argument parsing
  - `mandatory/includes/` — `Server.hpp`, `Client.hpp`, `Channel.hpp`
  - `mandatory/src/` — `Server.cpp` (poll loop / I/O), `Commands.cpp` (command
    handlers), `Client.cpp`, `Channel.cpp`

## Resources

- [RFC 1459 — Internet Relay Chat Protocol](https://datatracker.ietf.org/doc/html/rfc1459)
- [RFC 2812 — IRC Client Protocol](https://datatracker.ietf.org/doc/html/rfc2812)
- [Modern IRC documentation](https://modern.ircdocs.horse/)
- `man poll`, `man 2 socket`, `man 7 ip`
- [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/)

### Use of AI

AI assistance was used to review the project architecture, to help simplify and
consolidate the codebase while preserving behaviour, and to draft test scenarios
(multi-client sessions, partial-data delivery, and memory-safety checks under
`valgrind`). All generated suggestions were reviewed, tested, and adapted before
being kept.
