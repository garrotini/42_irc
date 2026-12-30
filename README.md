*This project has been created as part of the 42 curriculum by cmanuel-, seilkiv, vaires-m.*

# ft_irc

## Description

An IRC server written in C++98. Clients connect with a real IRC client (our reference client is **HexChat**) or with `nc`, register with a password, chat privately or in channels, and channel operators can moderate their channels.

- One process, no `fork`, one `select()` for every read, write and new connection.
- All sockets are non-blocking (`fcntl(fd, F_SETFL, O_NONBLOCK)` only).
- Partial data is handled: a command that arrives in pieces is rebuilt before it runs.
- Input lines are capped at the IRC 512-byte limit (`MAX_LINE`); an overlong line disconnects the client.
- No server-to-server communication, no client (not allowed by the subject).

## Instructions

### Build and run

```
make                       # builds ./ircserv (c++ -Wall -Wextra -Werror -std=c++98)
./ircserv <port> <password>
```

- `port`: 1024 to 65535
- `password`: any non-empty string, clients send it with `PASS`

### Connect

**With nc** (`-C` sends `\r\n` like a real client):

```
nc -C localhost 6667
PASS <password>
NICK alice
USER alice 0 * :Alice Liddell
```

**With HexChat:** add a network with server `localhost/<port>`, set the server password to `<password>`, and connect.

### Makefile shortcuts (for testing)

| rule | does |
|---|---|
| `make t` | rebuild and run `./ircserv 5555 pass` |
| `make p` | same, in "promiscuous mode": the server prints every command it receives |
| `make v` | same, under `valgrind` |
| `make c` | open a raw client: `nc -C localhost 5555` |
| `make a` / `b` / `d` | client already registered as `ana` / `bob` / `dri` |
| `make aa` / `bb` / `dd` | same, then `JOIN #test` and say `hi` |

## Features

### Commands

| command | who | what it does |
|---|---|---|
| `PASS <password>` | before registering | gives the server password |
| `NICK <nick>` | anyone | sets or changes the nick: 1 to 30 chars, starts with a letter or `[ ] \ ` _ ^ { | }`, then letters, digits, those or `-` (`432` if invalid, `433` if taken) |
| `USER <user> 0 * :<realname>` | before registering | sets the username and real name (the username cannot have spaces, `@` or `!`) |
| `QUIT [:reason]` | anyone | disconnects |
| `PING <token>` | anyone | the server answers `PONG` with the same token |
| `JOIN #chan[,#chan2] [key[,key2]]` | registered | enters a channel, creating it if needed (the creator becomes operator) |
| `PART #chan[,#chan2] [:reason]` | registered | leaves; the last one out deletes the channel |
| `PRIVMSG <nick\|#chan>[,...] :text` | registered | private message, or message to every other member of a channel |
| `KICK #chan nick[,nick2] [:reason]` | channel operator | removes someone from the channel |
| `INVITE nick #chan` | member (operator if `+i`) | lets `nick` join an invite-only channel |
| `TOPIC #chan [:text]` | member (operator if `+t`) | shows the topic, or changes it (a topic longer than 300 chars is cut) |
| `MODE #chan [+/-modes] [params]` | operator to change | shows or changes the channel modes |

A client is **registered** once it has sent `PASS` (correct), `NICK` and `USER`, in any order. The server then answers `001`. Before that, only `PASS NICK USER QUIT PING` are accepted (`451` otherwise).

### Channel modes

| mode | meaning |
|---|---|
| `+i` / `-i` | invite only on / off |
| `+t` / `-t` | only operators can change the topic on / off |
| `+k key` / `-k` | set / remove the channel password (`JOIN #chan key`) |
| `+o nick` / `-o nick` | give / take operator |
| `+l n` / `-l` | set / remove the member limit |

Several at once work: `MODE #c +ik-l secret`.

### Example session

```
alice: JOIN #general           alice creates the channel, she is operator
bob:   JOIN #general
bob:   PRIVMSG #general :hi    alice receives ":bob!bob@127.0.0.1 PRIVMSG #general :hi"
alice: MODE #general +i        invite only
carol: JOIN #general           -> 473 Cannot join channel (+i)
alice: INVITE carol #general
carol: JOIN #general           works now
alice: KICK #general bob :bye  bob is out
```

## How it works

### Files

| file | contains |
|---|---|
| `main.cpp` | checks the arguments, creates the `Server` |
| `Server.hpp/.cpp` | sockets, the `select()` loop, reading lines, sending, the client and channel maps |
| `Client.hpp/.cpp` | one connected client: nick, user, host, registration state, input and output buffers |
| `Channel.hpp/.cpp` | one channel: members, operators, invites, topic, modes (data only) |
| `Commands.hpp/.cpp` | one class per IRC command, `parseLine()`, the command registry |
| `Signals.hpp/.cpp` | Ctrl+C / SIGQUIT / SIGTERM stop the server cleanly, SIGPIPE is ignored |

More detail on channels: [`channels.md`](channels.md).

### A message coming in

```
client types "PRIVMSG bob :hi"
        |
select() in Server::loop()     "which fds are ready to read / to write?"
        |
        +-- listening socket ready --> new_conn()   accept(), create the Client
        |
        +-- a client fd readable ----> recv_cmd()   recv() the bytes, add them to the client's
                                            |       input buffer, cut it into complete lines
                                            v
                                       exec_line()  for ONE line:
                                            |         1. parseLine()  -> cmd="PRIVMSG" args=["bob","hi"]
                                            |         2. cmd not in _commands          -> 421
                                            |         3. client.hasCmd(cmd) is false   -> 451 / 462
                                            |         4. _commands["PRIVMSG"]->execute(server, client, args)
                                            |         5. PASS+NICK+USER all done?      -> setRegistered() + 001
                                            v
                                       Privmsg::execute()   find bob, queue() the message for him
```

### A message going out (queue -> select -> flush)

No command calls `send()` directly. Every reply goes through three steps:

| step | function | what it does | variables it touches |
|---|---|---|---|
| 1. store it | `Server::queue(fd, msg)` / `Client::enqueue(msg)` | adds the line (+ `\r\n`) to the client's output buffer. Nothing goes on the network yet. `queue()` is `enqueue()` for when you only have the fd | reads `_clientMap`, **writes `Client::_outBuf`** |
| 2. wait | `select()` in `loop()` | the loop puts in `_writeSet` only the clients with `hasOut()`. `select()` sleeps until a socket is readable or writable (or 1s passes) and leaves only the ready fds in the sets | reads `_maxFd`, `timeout`; **reads and changes `_master_dup` and `_writeSet`** |
| 3. send it | `Server::flush(fd)` | the only `send()` in the program. Sends what fits, `eraseOut(n)` removes what went out, the rest waits for the next round | reads and **empties `Client::_outBuf`** |

```
alice: PING :hi
round 1: select -> alice readable -> recv_cmd -> Ping::execute -> queue(alice, "PONG ...")
round 2: alice.hasOut() -> alice in _writeSet -> select -> alice writable -> flush -> send()
```

Why:
- the subject requires `select()` to report a socket writable **before** each `send()`
- a slow or stopped (`^Z`) client can't block the server: its messages pile up in its `_outBuf` and go out when it wakes up
- messages leave in order, and a partial `send()` loses nothing

### The main variables in `Server`

| member | what it is |
|---|---|
| `_clientMap` (`std::map<int, Client>`) | fd -> client. `select()` gives an fd, this gives the client. Finding by nick loops over it (`find_by_nick()`) |
| `_channels` (`std::map<std::string, Channel>`) | channel name -> channel |
| `_commands` (`std::map<std::string, Command*>`) | `"JOIN"` -> the `Join` object, instead of a long `if/else` chain |
| `_master` (`fd_set`) | every connected fd (one bit per fd). Changed only by `new_conn()` (`FD_SET`) and `disconnect()` (`FD_CLR`) |
| `_master_dup` (`fd_set`) | copy of `_master` given to `select()` each round, because `select()` overwrites the sets it gets |
| `_writeSet` (`fd_set`) | rebuilt every round (`FD_ZERO` + `FD_SET`) with the clients that have output waiting |

`select()` knows nothing about IRC: it watches every connected fd (registered or not) and returns only the ready ones.

### Replies

Every server reply starts with `:ft_irc <code> <nick>`.

| code | when |
|---|---|
| `001` | registration finished |
| `324` | `MODE #chan`: current modes |
| `331` / `332` | `TOPIC`: no topic / the topic (332 also on JOIN) |
| `341` | `INVITE` sent |
| `353` / `366` | member list after `JOIN` |
| `368` | end of ban list (HexChat asks for it, we have no bans) |
| `401` | no such nick |
| `403` | no such channel / invalid channel name |
| `404` | `PRIVMSG` to a channel you are not in |
| `409` | `PING` without a token |
| `411` / `412` | `PRIVMSG` without target / without text |
| `421` | unknown command |
| `431` / `432` / `433` | `NICK` without a nick / invalid nick / nick already in use |
| `441` / `442` / `443` | target not in the channel / you are not in it / target already in it |
| `451` | command used before registering |
| `461` | not enough parameters |
| `462` | `PASS` / `USER` after registering |
| `464` | wrong password |
| `471` / `473` / `475` | channel full (`+l`) / invite only (`+i`) / wrong key (`+k`) |
| `472` | unknown mode |
| `482` | you are not channel operator |

## Known issues

- None open from the issues review (see [`20261211_issues.md`](20261211_issues.md)).

## Resources

- [RFC 1459](rfc1459.txt) (also summarised in [`RFC_1459.md`](RFC_1459.md)), the IRC protocol
- man pages for `socket`, `bind`, `listen`, `accept`, `send`, `recv`, `select`. Careful with sections: `man 2 socket` != `man 7 socket`
- [man 2 bind](https://man7.org/linux/man-pages/man2/bind.2.html): full demo of `socket()`, `bind()`, `listen()`, `accept()`, `close()`
- [man 7 socket](https://man7.org/linux/man-pages/man7/socket.7.html): summary of the networking syscalls
- [Tony btw - Basics of a webserver](https://youtu.be/RwSv24LpRJ0)
- [Sloan Kelly - Creating a TCP Server in C++ Linux](https://youtu.be/cNdlrbZSkyQ)
- [Sloan Kelly - Multiple Chat Clients: One Thread](https://youtu.be/dquxuXeZXgo)
- [Jacob Sorber - How one thread listens to many sockets with select()](https://youtu.be/Y6pFtgRdUts)
- [Jacob Sorber - getaddrinfo](https://youtu.be/yN6EGfv5Dew)

### AI Usage

- clarifying the demands of the project subject comparing it with old/modern real IRC servers
- suggesting how to split the work between group members
- private tutor explaining networking syscalls and specific aspects of RFC1459 protocol
- review and debug code finding bugs and optimizations
- draft and proofread this README file

## Changelog

- **2026-12-30**: `NICK` is validated (`432`) and a rename is announced to the client and to its channel mates (`:old!user@host NICK :new`); `USER` refuses `@`, `!` and spaces in the username; `TOPIC` is cut at 300 chars and every outgoing line is cut at 510 chars + `\r\n`; shutdown message typo fixed.
- **2026-12-11**: input line cap (`MAX_LINE`) and `make ff` test; `Server` non-copyable; README known issues refreshed.
- **2026-12-10**: `PING` command; README cleaned up.
- **2026-12-09**: channel operator commands `KICK`, `INVITE`, `TOPIC`, `MODE` (`i t k o l`).
- **2026-12-09**: non-blocking sockets, one `select()` for read and write, per-client output buffer (`flush()` is the only `send()`), real client prefix `nick!user@ip`, signals.
- **2026-12-07**: channels: `JOIN`, `PART`, `PRIVMSG #chan`, channel deleted when empty.
- **2026-12-01**: command system (one class per command), registration with `PASS`/`NICK`/`USER`, `QUIT`, `PRIVMSG` to nicks, partial data handled. `:q!` and the old blocking `approve_client()` were removed.
