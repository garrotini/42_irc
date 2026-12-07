# Channels - how they work in our server

This explains the channel code: the `Channel` class, where channels are created and
deleted, and what `JOIN`, `PART`, `PRIVMSG #chan` and a disconnect do.
Files: `Channel.hpp` / `Channel.cpp`, `Server.cpp`, `Commands.cpp`.

> Written with the help of an AI assistant (Claude Code), from our code as of 2026-12-07.

---

## 1. The idea in one paragraph

A channel is a named group (`#general`). Clients `JOIN` it, and anything sent to the
channel goes to every client inside. In IRC there is no "create channel" command: the
**first `JOIN`** with a new name creates it, and the channel is **deleted when the last
member leaves**. The creator becomes the channel's **operator** (`@`).

---

## 2. Start simple: JOIN and PART only

Before reading the real code, here is the same logic with nothing extra (no topic, no
modes, no operators). This is all a channel really is:

```cpp
class Channel
{
    std::string   _name;      // "#general"
    std::set<int> _members;   // fds of the clients inside (a set never repeats an fd)
public:
    Channel() {}
    Channel(const std::string& name) : _name(name) {}
    void addMember(int fd)         { _members.insert(fd); }
    void removeMember(int fd)      { _members.erase(fd); }
    bool isMember(int fd) const    { return _members.count(fd) > 0; }
    bool empty() const             { return _members.empty(); }
    const std::set<int>& getMembers() const { return _members; }
};

std::map<int, Client>          clients;   // fd     -> Client
std::map<std::string, Channel> channels;  // "#name" -> Channel

void join(Client& client, const std::string& name)
{
    if (name.size() < 2 || name[0] != '#')                    // 0. valid name?
        return sendTo(client.fd, "403 " + name + " :No such channel");

    if (channels.find(name) == channels.end())                // 1. doesn't exist -> create
        channels[name] = Channel(name);
    Channel& ch = channels[name];

    if (ch.isMember(client.fd))                               // 2. already inside -> nothing
        return;
    ch.addMember(client.fd);                                  // 3. put the client inside
    sendToChannel(ch, ":" + client.nick + " JOIN " + name);   // 4. tell everyone, new one included
}

void part(Client& client, const std::string& name)
{
    std::map<std::string, Channel>::iterator it = channels.find(name);
    if (it == channels.end())                                 // 1. must exist
        return sendTo(client.fd, "403 " + name + " :No such channel");
    Channel& ch = it->second;
    if (!ch.isMember(client.fd))                              // 2. must be inside
        return sendTo(client.fd, "442 " + name + " :You're not on that channel");

    sendToChannel(ch, ":" + client.nick + " PART " + name);   // 3. tell everyone BEFORE removing
    ch.removeMember(client.fd);                               // 4. take the client out
    if (ch.empty())                                           // 5. nobody left -> delete
        channels.erase(it);
}
```

Everything below is this, plus more checks.

| simple version | real project |
|---|---|
| `Channel` (name + members) | `Channel.hpp` (adds topic, key, limit, operators, invites) |
| `clients`, `channels` | `Server::_clientMap`, `Server::_channels` |
| `sendToChannel()` | `Server::channel_send()` |
| `join()` | `Join::execute` in `Commands.cpp` |
| `part()` | `Part::execute` in `Commands.cpp` |

---

## 3. The `Channel` class (`Channel.hpp` / `Channel.cpp`)

It only **stores** data. It never sends anything and never decides anything: the
commands in `Commands.cpp` do that.

| field | type | meaning |
|---|---|---|
| `_name` | `std::string` | `"#chan"`, with the `#` |
| `_topic` | `std::string` | `""` = no topic (used by `TOPIC`, not written yet) |
| `_key` | `std::string` | mode `k`: password to join. `""` = none |
| `_limit` | `size_t` | mode `l`: max members. `0` = no limit |
| `_inviteOnly` | `bool` | mode `i`: only invited clients can join |
| `_topicRestricted` | `bool` | mode `t`: only operators change the topic |
| `_members` | `std::set<int>` | fds of everyone inside |
| `_operators` | `std::set<int>` | fds of the operators (always also members) |
| `_invited` | `std::set<int>` | fds invited with `INVITE` (for mode `i`) |

**Why fds and not nicks?** A nick can change (`NICK`), the fd of a connection never does.
And the fd is already the key of `Server::_clientMap`, so from a member's fd you get the
whole client: `srv.find_by_fd(fd)->getNick()`.

**Why `std::set`?** Adding the same fd twice does nothing, and `count(fd)` tells quickly if
someone is inside.

Useful methods:
- `addMember / removeMember / isMember / memberCount / empty / getMembers`
- `addOperator / removeOperator / isOperator` - `removeMember` also takes away operator.
- `invite / uninvite / isInvited`
- `forget(fd)` - removes the fd from members, operators **and** invites. Used on disconnect
  (see section 8).

---

## 4. Where channels live: `Server::_channels`

```cpp
std::map<std::string, Channel> _channels;   // "#general" -> Channel
```

Helpers in `Server.cpp`:

| function | what it does |
|---|---|
| `find_channel(name)` | pointer to the channel, or `NULL` if it doesn't exist |
| `create_channel(name)` | `_channels[name] = Channel(name);` and returns a reference to the one in the map |
| `remove_channel(name)` | `_channels.erase(name);` |
| `channel_send(ch, msg, except_fd)` | sends `msg` to every member except `except_fd` (`-1` = everyone) |
| `find_by_fd(fd)` | pointer to the `Client` with that fd, or `NULL` |

A pointer or reference to a channel inside the map stays valid when **other** channels are
added or erased (`std::map` never moves its elements). It becomes invalid only when **that**
channel is erased.

---

## 5. Where a channel is CREATED

Only in `JOIN`, when the name doesn't exist yet. Two steps:

**`Join::execute` (Commands.cpp) decides:**
```cpp
Channel* ch = srv.find_channel(name);   // look for it
if (!ch)                                // NULL = doesn't exist
{
    ch = &srv.create_channel(name);     // create it
    ch->addMember(fd);
    ch->addOperator(fd);                // the creator becomes operator
}
```

**`Server::create_channel` (Server.cpp) stores it:**
```cpp
Channel& Server::create_channel(const std::string& name)
{
    _channels[name] = Channel(name);   // build an empty Channel, store it under its name
    return _channels[name];            // reference to the copy INSIDE the map
}
```
It returns the copy inside the map (not the temporary `Channel(name)`), so when `JOIN` adds
the member it changes the stored channel.

---

## 6. Where a channel is DELETED

When its **last member leaves**. A member can leave in two ways, so there are two places.

**a) The last member sends `PART` - `Part::execute` (Commands.cpp):**
```cpp
ch->removeMember(fd);
if (ch->empty())
    srv.remove_channel(name);   // ch is invalid after this line
```
which calls
```cpp
void Server::remove_channel(const std::string& name)
{
    _channels.erase(name);
}
```

**b) The last member disconnects (`QUIT` or connection dropped) - `Server::disconnect` (Server.cpp):**
```cpp
ch.forget(fd);
if (ch.empty())
    _channels.erase(it++);      // last one out: delete the channel
else
    ++it;
```
This is inside a loop over **all** channels, because the client may have been the last
member of several. `erase(it++)` moves the iterator forward first, then erases the old
position: erasing `it` and then doing `++it` would use an iterator that no longer exists.

Why two different ways? `PART` names the channel, so it erases by name. `disconnect` doesn't
know which channels the client was in, so it walks all of them.

---

## 7. JOIN in detail - `Join::execute`

```
JOIN #a,#b key1,key2        the n-th key goes with the n-th channel
```

For each channel name:
1. **Valid name?** starts with `#` or `&`, 2 to 50 chars, no space / comma / ^G -> else `403`.
2. **Find it.** Doesn't exist -> create it, add the client as member **and operator**.
3. **Exists:**
   - already a member -> nothing happens
   - `+i` and not invited -> `473`
   - `+k` and wrong key -> `475`
   - `+l` and full -> `471`
   - otherwise add the client as member, and use up its invite (`uninvite`).
4. **Tell everyone inside** (new member included): `:nick!user@localhost JOIN #chan`
5. **Send the new member the channel info** (`sendJoinInfo`):
   - `332 <nick> <chan> :<topic>` if there is a topic
   - `353 <nick> = <chan> :@alice bob carol` - the member list, operators with `@`
   - `366 <nick> <chan> :End of /NAMES list`

   Real IRC clients use 353/366 to fill the member list of the channel window.

Note: the `+i +k +l` checks are written, but nothing can turn those modes on until `MODE` exists.

---

## 8. PART, PRIVMSG and disconnect

**PART - `Part::execute`**
```
PART #a,#b [:reason]
```
For each channel: doesn't exist -> `403`, not a member -> `442`. Otherwise everyone inside
(the one leaving included) gets `:nick!user@localhost PART #chan :reason`, then the client is
removed, then the channel is deleted if empty. The message is sent **before** removing, so the
one leaving sees it too.

**PRIVMSG to a channel - `Privmsg::execute`**
```
PRIVMSG #chan :text
```
Channel doesn't exist -> `403`. Not a member -> `404` (you must JOIN first).
Otherwise `channel_send(*ch, msg, client.getFd())`: every member **except the sender** gets
`:nick!user@localhost PRIVMSG #chan :text`.

**Disconnect - `Server::disconnect`**

Called on `QUIT` and when the connection drops. Before closing the socket it:
1. walks every channel; if the client is in it, adds the other members to a `std::set<int> peers`
2. calls `ch.forget(fd)` on every channel and deletes the ones that became empty
3. sends `:nick!user@localhost QUIT :Client Quit` to each peer **once** (the set avoids
   sending it 3 times to someone who shared 3 channels)

**Why `forget()` removes invites and operator status too:** the operating system reuses fd
numbers. If carol (fd 6) disconnects and dave connects, dave may get fd 6. Without `forget`,
dave would inherit carol's invite or operator status.

---

## 9. Replies

| code | when |
|---|---|
| `332` | after JOIN, if the channel has a topic |
| `353` / `366` | after JOIN, the member list |
| `403` | bad channel name on JOIN; PART / PRIVMSG to a channel that doesn't exist |
| `404` | PRIVMSG to a channel you are not in |
| `442` | PART from a channel you are not in |
| `461` | JOIN / PART without parameters (with a usage hint) |
| `471` / `473` / `475` | JOIN refused: full (`+l`) / not invited (`+i`) / wrong key (`+k`) |

---

## 10. Try it

```
./ircserv 6667 pw
# 3 terminals: nc -C localhost 6667, then PASS pw / NICK x / USER x 0 * :x

alice: JOIN #general          -> JOIN + "353 alice = #general :@alice" + 366
bob:   JOIN #general          -> alice sees ":bob!bob@localhost JOIN #general"
bob:   PRIVMSG #general :hi   -> alice gets it, bob does not get his own message back
carol: PRIVMSG #general :hey  -> 404, carol is not in the channel
alice: PART #general :bye     -> alice and bob see the PART
bob:   PART #general          -> bob was the last one: #general is deleted
close a terminal with ctrl+C  -> the others in its channels see a QUIT
```

---

## 11. Not done yet

- `KICK`, `INVITE`, `TOPIC`, `MODE` (`i t k o l`) are still stubs. `Channel` already stores
  what they need.
- `NICK` while in channels doesn't tell the other members (`:old!user@host NICK new`).
- The `QUIT` reason is always `Client Quit`.
- Channel names are case-sensitive (`#Chan` != `#chan`); IRC says they are the same.
- An invite lets you past `+i` only, not past `+k` or `+l`.
- If the last operator leaves, the channel stays without operator (same as real servers).
- `JOIN 0` (leave every channel) is not supported.
