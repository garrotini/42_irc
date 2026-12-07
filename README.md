
# ft_irc

## basic usage

server side:
`./ircserv <port> <passwd>`

client side:
`telnet localhost <port>` or `nc -C localhost <port>`

for fast tests use:
`make t`, `make c` (to compile the program and immediatly run it on 5555-5557 ports)

## notes:

- very basic program (parsing is still a joke!)
- `make t` rule re-compiles and runs the program as `./ircserver 5555 pass`
- `make c` rule creates a standard client as `telnet localhost 5555`
- updated: multiple clients can connect to server, send messages to it and be broadcast to everyone in the chat
- server_init() is separated from main function (on server.cpp)
- updated: every client can leave the server gracefully with `:q!` and server continues to serve to everyone else

## next (older notes, mostly done. The up to date list is "Next steps" in the 2026-12-01 changelog below):

- start to organize classes: Server, Client (and Channel later on)
- separate the clients section from main function
- parser (that returns a int=port and string=passwd, that will be used in server_init() )
    - read Server.cpp (there's cues/tips there!)
    - Client hpp and cpp has been created but still not in use
- first argument parser/check: `./ircserver 5555 <passwd>`

## changelog

### 2026-12-07 - channels: `Channel` class, JOIN, PART, PRIVMSG to a channel (branch `cmds`)

> This change was made with the help of an AI assistant (Claude Code). Read it before building on it.
> It replaces the "JOIN / PART not implemented yet" and "channels not done" notes in the 2026-12-01 entry below.

#### What works now

- `JOIN #chan` creates the channel if it doesn't exist; the creator becomes its **operator**. Joining an existing channel makes you a regular member.
- `JOIN #a,#b key1,key2` joins several channels at once; the n-th key goes with the n-th channel.
- Joining checks the channel modes: `+i` (only invited clients), `+k` (key), `+l` (member limit). The checks are written, but **nothing can turn the modes on yet** (that is `MODE`, next step).
- After joining you get the topic (`332`, if one is set) and the member list (`353` + `366`, operators marked with `@`). Real clients use these to fill the channel window.
- Every member sees `:<nick>!<user>@localhost JOIN #chan` when someone joins.
- `PRIVMSG #chan :text` goes to every member except the sender. You must be a member (`404` otherwise).
- `PART #chan [:reason]` leaves; everyone in the channel sees it. The last member out deletes the channel.
- When a client quits or its connection drops, it is removed from all its channels and the other members get `:<nick>!<user>@localhost QUIT :Client Quit` (once, even if they share several channels). Empty channels are deleted.

Still stubs: `KICK`, `INVITE`, `TOPIC`, `MODE`. The `Channel` class already stores everything they need.

#### The `Channel` class (`Channel.hpp` / `Channel.cpp`, NEW)

It only **stores** data; the commands in `Commands.cpp` decide what to do with it.

| field | meaning |
|---|---|
| `_name` | `"#chan"`, with the `#` |
| `_topic` | `""` = no topic |
| `_key` | mode `k`, `""` = no key |
| `_limit` | mode `l`, `0` = no limit |
| `_inviteOnly` / `_topicRestricted` | modes `i` and `t` |
| `_members`, `_operators`, `_invited` | `std::set<int>` of **fds**, same key as `Server::_clientMap`. A set never holds the same fd twice. |

Members are stored as fds and not as nicks because a nick can change (`NICK`) but the fd of a connection never does. To get a member's nick: `srv.find_by_fd(fd)->getNick()`.

`forget(fd)` removes an fd from members, operators **and** invites. It is called when a client disconnects, because the OS reuses fd numbers: without it, the next client that gets the same fd would inherit the old client's invite or operator status.

#### Changes per file

| file | change |
|---|---|
| `Channel.hpp` / `Channel.cpp` (NEW) | the class above |
| `Server.hpp` / `Server.cpp` | new member `std::map<std::string, Channel> _channels` (name -> Channel). new functions `find_by_fd()`, `find_channel()`, `create_channel()`, `remove_channel()`, `channel_send()` (send to every member, optionally except one fd). `disconnect()` now removes the client from its channels and sends `QUIT` to the others. `reply()` moved to the top of the file so `disconnect()` can use it. |
| `Commands.cpp` | `Join::execute` and `Part::execute` written, `Privmsg::execute` handles `#channel` targets. helpers `splitComma()`, `validChannelName()`, `sendJoinInfo()`. |
| `Client.hpp` / `Client.cpp` | `getPrefix()` returns `:nick!user@localhost`, the text in front of every message a client sends to others. |
| `Makefile` | `Channel.cpp` added to `SRC`. |

#### New replies

| code | when |
|---|---|
| `332` | after JOIN, if the channel has a topic: `332 <nick> <chan> :<topic>` |
| `353` / `366` | after JOIN, the member list: `353 <nick> = <chan> :@op member ...` then `366 <nick> <chan> :End of /NAMES list` |
| `403` | JOIN with a bad channel name (must start with `#` or `&`), PART/PRIVMSG to a channel that doesn't exist |
| `404` | PRIVMSG to a channel you are not in |
| `442` | PART from a channel you are not in |
| `461` | JOIN / PART without parameters (usage hint included) |
| `471` / `473` / `475` | JOIN refused by `+l` (full) / `+i` (not invited) / `+k` (wrong key) |

#### How to test

```
# 3 terminals registered as alice, bob, carol (see "How to test" in the 2026-12-01 entry)
alice: JOIN #general          -> alice gets JOIN + "353 alice = #general :@alice" + 366
bob:   JOIN #general          -> alice sees ":bob!bob@localhost JOIN #general"
bob:   PRIVMSG #general :hi   -> alice gets it, bob does not get his own message back
carol: PRIVMSG #general :hey  -> 404 (carol is not in the channel)
alice: PART #general :bye     -> alice and bob see the PART
then close carol's / bob's terminal with ctrl+C -> the others see a QUIT
```

#### Known limitations / next steps

- `KICK`, `INVITE`, `TOPIC`, `MODE` (`i t k o l`) - next step. The data is ready in `Channel`.
- `NICK` while in channels doesn't tell the other members about the new nick yet (`:old!user@host NICK new`).
- The `QUIT` reason is always `Client Quit` (`QUIT :reason` is not stored yet).
- Channel names are case-sensitive (`#Chan` and `#chan` are different); IRC says they are the same.
- An invite lets you past `+i` only, not past `+k` or `+l`.
- If the last operator leaves, the channel stays without operator (same as real IRC servers).
- `JOIN 0` (leave all channels) is not supported.
- Replies still have no `:servername` prefix, and the old `SOCKET #fd says:` broadcast chat still goes to every registered client, channels or not.

### 2026-12-01 - command system, registration, PRIVMSG to a nick (branch `cmds`)

#### 1. What works now

- A client connects, sends `PASS <password>`, `NICK <nick>`, `USER <user> 0 * :<realname>` and is registered (the server answers `001`).
- Before registering a client can only use `PASS NICK USER QUIT`. Anything else is refused.
- `NICK` rejects a nick that is already in use (`433`), and can be used again later to rename. Re-sending your own nick is allowed. The comparison is still case-sensitive (`Bob` and `bob` count as different nicks).
- `QUIT` disconnects the client.
- `PRIVMSG <nick>[,<nick>...] :<text>` sends a private message to one or more users.
- Commands that are not written yet (`JOIN PART KICK INVITE TOPIC MODE`) exist as stubs that answer "not implemented yet".
- Partial data is handled: a line that arrives in pieces (`com^Dman^Dd` test of the subject) is rebuilt before it is executed, and several lines in one packet are all executed.

NOT done yet: channels, operators, KICK/INVITE/TOPIC/MODE, non-blocking sockets, signals (see "Next steps").

#### 2. How the server works now (read this first)

```
client types "PRIVMSG bob :hi"
        |
select() in Server::loop()     "which fds have something to read?"
        |
        +-- listening socket ready --> Server::new_conn()   accept(), create the Client object
        |
        +-- a client fd ready -------> Server::recv_cmd()   recv() the bytes, append them to the client's
                                            |               buffer, cut the buffer in complete lines (at '\n')
                                            v
                                       Server::exec_line()  for ONE line:
                                            |                 1. parseLine()  -> cmd="PRIVMSG" args=["bob","hi"]
                                            |                 2. cmd not in _commands          -> 421
                                            |                 3. client.hasCmd(cmd) is false   -> 451 / 462
                                            |                 4. _commands["PRIVMSG"]->execute(server, client, args)
                                            |                 5. PASS+NICK+USER all done?      -> setRegistered() + 001
                                            v
                                       Privmsg::execute()   find the receiver with find_by_nick(), send the message
```

The three layers are separate on purpose:
- `recv_cmd` only knows about bytes and lines (sockets, partial data).
- `parseLine` only knows how to cut ONE line in a command and its arguments. It knows nothing about sockets.
- `exec_line` decides if the command is allowed and runs it.

**The two maps in `Server`** (a `std::map` is a dictionary: key -> value):

| member | key -> value | used for |
|---|---|---|
| `_clientMap` (`std::map<int, Client>`) | fd -> the Client object | `select()` gives us an fd, this gives us the client. The nick is only a field inside `Client`, so finding a client by nick needs `find_by_nick()` (it loops over the map). |
| `_commands` (`CmdMap` = `std::map<std::string, Command*>`) | "JOIN" -> the `Join` object | turns the text typed by the client into the object that runs it, instead of a long `if/else` chain. |

`loop()` walks `_clientMap` directly to see which clients have data (there used to be a separate `std::vector<int> _clients` with the same fds; it was removed so the fds live in only one place). `Client::_fd` is still needed: it is the other direction (Client -> fd), used to `send()` replies. `Client::_cmds` is the list of commands that client is allowed to use right now.

#### 3. Changes per file

| file | change |
|---|---|
| `Commands.hpp` / `Commands.cpp` (NEW) | `Command` base class with a pure virtual `execute(Server&, Client&, const Args&)` and one child class per command (`Pass Nick User Quit Join Part Privmsg Kick Invite Topic Mode`). All of them live in these two files. Also `parseLine()` and the registry `buildCommands()` / `freeCommands()`. |
| `Client.hpp` / `Client.cpp` | new fields: `_realname`, `_cmds` (allowed commands), `_passOk`, `_quit`, `_buf` (partial line). new methods: `addCmd removeCmd hasCmd setRegistered getBuf getPassOk setPassOk getQuit setQuit getRealname setRealname getCmds`. `setRegistered()` sets `_signed`, removes `PASS`/`USER` (can't be sent twice) and adds `JOIN PART PRIVMSG KICK INVITE TOPIC MODE`. |
| `Server.hpp` / `Server.cpp` | new members `_clientMap` and `_commands` (the old `_clients` vector was removed, `loop()` iterates the map). new functions `exec_line()`, `disconnect()`, `find_by_nick()`. `recv_cmd()` rewritten (buffer + lines + dispatch, returns true if the client was removed). `new_conn()` now only accepts and creates the Client. `approve_client()` was DELETED. |
| `Makefile` | `Commands.cpp` added to `SRC`. |

#### 4. Behaviour that was removed or changed

- **The broadcast chat is kept**, but only for *registered* clients: if the first word of a line is not a known command, `exec_line` calls `Server::broadcast()` and the whole line goes to every other registered client. Unregistered clients get `421 <word> :Unknown command` instead (they have not given the password, so they must not receive or send chat). Careful: a line that STARTS with a real command name (`JOIN the party`, `MODE ...`) is run as that command, not as chat.
- **`:q!` is gone**, use `QUIT`. A registered client typing `:q!` now just broadcasts the text `:q!`.
- **Registration no longer blocks the server.** The old `approve_client()` looped on `recv()` while one client typed, so nobody else was served. Now registration happens inside the normal `select()` loop like any other command.
- **`PASS` is really checked** (it used to accept anything), and `NICK`/`USER` store what the client sent (they used to store the hardcoded `"nice_nick"` / `"nice_user"`).
- Order does not matter: `PASS`, `NICK`, `USER` can arrive in any order, registration completes when all three are there.

#### 5. Replies the server sends

| code | when | text |
|---|---|---|
| `001` | registration finished | `001 <nick> :Welcome to IRC!` |
| `401` | PRIVMSG to a nick that does not exist | `401 <nick> :No such nick` |
| `403` | PRIVMSG to `#channel` (channels not done) | `403 <chan> :No such channel` |
| `411` / `412` | PRIVMSG without target / without text | usage hint included |
| `421` | unknown command, from an unregistered client (registered clients broadcast it as chat) | `421 <cmd> :Unknown command` |
| `431` | NICK without a nick | `431 :No nickname given` |
| `433` | NICK with a nick another client already has | `433 <nick> :Nickname is already in use` |
| `451` | command used before registering | `451 :You have not registered` |
| `461` | not enough parameters (PASS, USER) | usage hint included |
| `462` | PASS/USER after registering | `462 :You may not reregister` |
| `464` | wrong password | explains to use `PASS <password>` |

Note: these replies are still simplified. A real IRC server writes `:servername 001 nick :...` (with the server prefix). See Next steps.

#### 7. How to test 

```
./ircserv 6667 pw                  # terminal 0: the server (use the same password in PASS)

nc -C localhost 6667               # terminal 1 (-C sends \r\n like a real client)
PASS pw
NICK alice
USER alice 0 * :Alice Liddell

nc -C localhost 6667               # terminal 2
PASS pw
NICK bob
USER bob 0 * :Bob

PRIVMSG bob :hello bob             # typed in terminal 1 -> terminal 2 shows:
                                   #   :alice!alice@localhost PRIVMSG bob :hello bob
```

## sources:

- check the RFC_1459.md file in the root dir

- man pages for socket, bind, listen, accept, write, send, recv
	- take in consideration the libraries! `man 2 socket` != `man 7 socket`
- [man 2 bind](https://man7.org/linux/man-pages/man2/bind.2.html)
	- here there's a complete code demo on how to socket(), bind(), listen(), accept(), close()
- [man 7 socket](https://man7.org/linux/man-pages/man7/socket.7.html)
	- it has a good resume on all syscalls related to networking
- [yt - Tony btw - Basics of a webserver](https://youtu.be/RwSv24LpRJ0)
	- basics of a webserver, but nice explanation and search through man pages
- [yt - Sloan Kelly - Creating a TCP Server in C++ Linux](https://youtu.be/cNdlrbZSkyQ)
	- creates a basic 1 client to server chat
- [yt - Sloan Kelly - Multiple Chat Clients: One Thread](https://youtu.be/dquxuXeZXgo)
	- probably next step on our program!
- [yt - Jacob Sorber - how one thread listens to many sockers with select()](https://youtu.be/Y6pFtgRdUts)
    - explanation on select(2)

- [yt - Jacob Sorber - getaddrinfo](https://youtu.be/yN6EGfv5Dew)
    - we might need it for later!

