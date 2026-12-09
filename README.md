
# ft_irc

## basic usage

server side:
`./ircserv <port> <passwd>`

client side:
`telnet localhost <port>` or `nc -C localhost <port>`

for fast tests use:
`make t`, `make c` (to compile the program and immediatly run it on 5555-5557 ports)

## command guide

How to read the syntax: `<x>` = you must give it, `[x]` = optional, `a,b` = you can give a list separated by commas (no spaces).
An argument that starts with `:` takes **the rest of the line, spaces included** (that's how you send a message with spaces). Only the last argument can use it.

Every example below is what you type in `nc -C localhost <port>`. The lines starting with `->` are what the server sends back.

### 1. Registering (you must do this first)

Before registering you can only use `PASS`, `NICK`, `USER` and `QUIT`. The order doesn't matter; when all three are done the server answers `001`.

| command | what it does |
|---|---|
| `PASS <password>` | the password given to `./ircserv`. Wrong one -> `464` |
| `NICK <nick>` | your public name. Taken -> `433`. You can use it again later to rename |
| `USER <username> 0 * :<real name>` | your username and real name. The `0` and `*` are required by the protocol but ignored |
| `QUIT [:message]` | disconnect (works before and after registering) |

```
PASS pw
NICK alice
USER alice 0 * :Alice Liddell
-> :ft_irc 001 alice :Welcome to our ft_irc!
```

### 2. Messages

`PRIVMSG <target>[,<target>...] :<text>`: the target is a nick (private message) or a `#channel` (everyone in it except you, you must have joined).

```
PRIVMSG bob :hi bob               -> bob gets   :alice!alice@127.0.0.1 PRIVMSG bob :hi bob
PRIVMSG #general :hello all       -> everyone else in #general gets the same kind of line
PRIVMSG bob,carol :hi both        -> two private messages
```

Errors: `401` no such nick, `403` no such channel, `404` you're not in that channel, `411` no target, `412` no text.

### 3. Channels

| command | what it does |
|---|---|
| `JOIN <#chan>[,<#chan>] [<key>[,<key>]]` | enter a channel. If it doesn't exist it is created and **you become its operator** (`@`). The n-th key goes with the n-th channel |
| `PART <#chan>[,<#chan>] [:reason]` | leave. The last one out deletes the channel |

```
JOIN #general
-> :alice!alice@127.0.0.1 JOIN #general
-> :ft_irc 353 alice = #general :@alice        (members, @ = operator)
-> :ft_irc 366 alice #general :End of /NAMES list
JOIN #secret mykey                              (channel with a key, see MODE +k)
PART #general :bye
```

Errors: `403` bad/unknown channel, `442` not in it, `471` full (`+l`), `473` invite only (`+i`), `475` wrong key (`+k`).

### 4. Operator commands

Only a channel **operator** can use them (otherwise `482 You're not channel operator`). The creator of a channel is its first operator; they can give it to others with `MODE #chan +o <nick>`.

**KICK: throw someone out**

`KICK <#chan> <nick>[,<nick>] [:reason]`

```
KICK #general bob :spamming
-> everyone in #general (bob too): :alice!alice@127.0.0.1 KICK #general bob :spamming
```

Without a reason, your nick is used. bob can join again unless the channel is `+i`. Errors: `401` no such nick, `441` they aren't in the channel.

**INVITE: let someone into an invite-only channel**

`INVITE <nick> <#chan>`

```
INVITE bob #general
-> you:  :ft_irc 341 alice bob #general
-> bob:  :alice!alice@127.0.0.1 INVITE bob :#general
```

You must be in the channel. If the channel is `+i`, only operators can invite. The invite is used up when bob joins. Errors: `401` no such nick, `442` you aren't in the channel, `443` bob is already in it.

**TOPIC: see or change the channel's topic**

| typed | result |
|---|---|
| `TOPIC #general` | shows it: `332 ... :<topic>`, or `331 ... :No topic is set` |
| `TOPIC #general :we talk about C++` | sets it, everyone in the channel sees the `TOPIC` line |
| `TOPIC #general :` | clears it |

Anyone in the channel can change the topic, unless the channel is `+t` (then operators only).

**MODE: channel settings**

`MODE <#chan>` shows the current modes (`324 ... #general +itk mykey`).
`MODE <#chan> <+|-><letters> [params...]` changes them: `+` turns on, `-` turns off.

| mode | meaning | example |
|---|---|---|
| `i` | invite only: you need an `INVITE` to join | `MODE #g +i` / `MODE #g -i` |
| `t` | only operators can change the topic | `MODE #g +t` / `MODE #g -t` |
| `k` | channel password, needed in `JOIN #g <key>` | `MODE #g +k mykey` / `MODE #g -k` |
| `o` | give / take operator | `MODE #g +o bob` / `MODE #g -o bob` |
| `l` | max number of members | `MODE #g +l 10` / `MODE #g -l` |

You can combine them in one line. The params are taken in order, one for each mode that needs one (`+k`, `+l`, `+o`, `-o`):

```
MODE #g +itk mykey          -> invite only + topic locked + key "mykey"
MODE #g +o-l bob            -> bob becomes operator, limit removed
-> everyone in #g: :alice!alice@127.0.0.1 MODE #g +o-l bob
```

Errors: `461` missing param (e.g. `+k` without a key), `472` unknown mode letter, `441` the `+o` nick isn't in the channel.

### 5. Full example (3 terminals)

```
alice: JOIN #g                 alice creates #g and is operator
alice: MODE #g +i              only invited people now
bob:   JOIN #g                 -> 473 Cannot join channel (+i)
alice: INVITE bob #g
bob:   JOIN #g                 works
alice: MODE #g +t              topic locked
bob:   TOPIC #g :hi            -> 482 You're not channel operator
alice: MODE #g +o bob          bob is operator now
bob:   TOPIC #g :hi            works
alice: KICK #g bob :bye        bob is out
```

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

### 2026-12-09 - operator commands (branch `cmds`)

> Made with the help of an AI assistant (Claude Code).

- `KICK`, `INVITE`, `TOPIC` and `MODE` (`i t k o l`) are implemented in `Commands.cpp`. How to use them: see "command guide" at the top.
- Only `Commands.cpp` changed. The new error texts (`441 443 472 482`) are defined at the top of that file.
- Clients like HexChat send `MODE <nick> ...` (user modes) and `MODE #chan b` (ban list) on their own: the first is ignored, the second gets an empty list.
- Decisions to know: an invited client still needs the key on a `+ik` channel; if the last operator leaves, the channel stays without one; `+l 0` / `+l abc` are ignored silently.

### 2026-12-07 - channels (branch `cmds`)

> Made with the help of an AI assistant (Claude Code). The full explanation is in [`channels.md`](channels.md).

**How it works**

- A channel is a named group, like `#general`. Anything sent to it goes to everyone inside.
- There is no "create channel" command: the **first `JOIN`** with a new name creates it, and that client becomes the channel's **operator** (`@`).
- When the **last member leaves** (`PART`, `QUIT` or the connection drops), the channel is deleted.
- The code is in `Channel.hpp` / `Channel.cpp`: a `Channel` only stores data (name, members, operators, topic, modes). The server keeps every channel in `std::map<std::string, Channel> _channels` (name -> channel), and the commands in `Commands.cpp` use it.

**Commands**

| command | what it does |
|---|---|
| `JOIN #chan` | enter the channel (creates it if needed). Everyone inside sees you join, and you get the list of members |
| `PRIVMSG #chan :text` | send a message to everyone in the channel except you. You must have joined it |
| `PART #chan [:reason]` | leave the channel. Everyone inside sees it |

**Try it** (two registered clients, see "How to test" below)

```
alice: JOIN #general
bob:   JOIN #general
bob:   PRIVMSG #general :hi everyone   -> alice receives ":bob!bob@localhost PRIVMSG #general :hi everyone"
alice: PART #general
```

**Operator commands:** `KICK`, `INVITE`, `TOPIC` and `MODE` were added on 2026-12-09, see above.

### 2026-12-01 - command system, registration, PRIVMSG to a nick (branch `cmds`)

#### 1. What works now

- A client connects, sends `PASS <password>`, `NICK <nick>`, `USER <user> 0 * :<realname>` and is registered (the server answers `001`).
- Before registering a client can only use `PASS NICK USER QUIT`. Anything else is refused.
- `NICK` rejects a nick that is already in use (`433`), and can be used again later to rename. Re-sending your own nick is allowed. The comparison is still case-sensitive (`Bob` and `bob` count as different nicks).
- `QUIT` disconnects the client.
- `PRIVMSG <nick>[,<nick>...] :<text>` sends a private message to one or more users.
- Commands that are not written yet (`JOIN PART KICK INVITE TOPIC MODE`) exist as stubs that answer "not implemented yet".
- Partial data is handled: a line that arrives in pieces (`com^Dman^Dd` test of the subject) is rebuilt before it is executed, and several lines in one packet are all executed.

NOT done yet: KICK/INVITE/TOPIC/MODE, non-blocking sockets, signals. (Channels were added on 2026-12-07, see above.)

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
| `403` | channel that doesn't exist (see 2026-12-07) | `403 <chan> :No such channel` |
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

