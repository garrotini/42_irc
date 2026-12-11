
NAME = ircserv
SRC	= Channel.cpp Client.cpp Commands.cpp Server.cpp Signals.cpp main.cpp
OBJ	= $(SRC:.cpp=.o)
CFLAGS 	= -Wall -Wextra -Werror -std=c++98
CXX	= c++

all: $(OBJ) $(NAME)

$(NAME): $(OBJ)
	$(CXX) $(CFLAGS) $(OBJ) -o $(NAME)

%.o: %.cpp 
	$(CXX) $(CFLAGS) -c $< -o $@

fclean: clean
	rm -f $(NAME)

clean:
	rm -f $(OBJ)

re: fclean all

t: re clean
	./$(NAME) 5555 pass

p: re clean
	$(CXX) $(CFLAGS) -DPROMISCUOUS_MODE=1 $(SRC) -o $(NAME)
	./$(NAME) 5555 pass

v: re clean
	valgrind ./$(NAME) 5555 pass

c:
	nc -C localhost 5555

a:
	{ printf 'PASS pass\nNICK ana\nUSER ana 0 * :ana\n'; cat; } | nc -C localhost 5555

aa:
	{ printf 'PASS pass\nNICK ana\nUSER ana 0 * :ana\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; printf 'PRIVMSG #test :hi\n'; \
	  cat; } | nc -C localhost 5555

b:
	{ printf 'PASS pass\nNICK bob\nUSER bob 0 * :bob\n'; cat; } | nc -C localhost 5555

bb:
	{ printf 'PASS pass\nNICK bob\nUSER bob 0 * :bob\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; printf 'PRIVMSG #test :hi\n'; \
	  cat; } | nc -C localhost 5555

d:
	{ printf 'PASS pass\nNICK dri\nUSER dri 0 * :dri\n'; cat; } | nc -C localhost 5555

dd:
	{ printf 'PASS pass\nNICK dri\nUSER dri 0 * :dri\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; printf 'PRIVMSG #test :hi\n'; \
	  cat; } | nc -C localhost 5555

e:
	{ printf 'PASS pass\nNICK !error\nUSER dri 0 * :dri\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; printf 'PRIVMSG #test :hi\n'; \
	  cat; } | nc -C localhost 5555

f:
	{ printf 'PASS pass\nNICK for\nUSER for 0 * :for\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; \
	  i=1; while [ $$i -le 42 ]; do \
	    printf 'PRIVMSG #test :send %d\n' "$$i"; \
	    i=$$((i + 1)); \
	    sleep 0.25; \
	  done; \
	  sleep 1; } | nc -C 127.0.0.1 5555

ff:
	{ printf 'PASS pass\nNICK ff\nUSER ff 0 * :ff\n'; \
	  sleep 0.3; printf 'JOIN #test\n'; \
	  sleep 0.3; \
	  printf 'PRIVMSG #test :'; \
	  printf '%600s' '' | tr ' ' 'A'; \
	  printf '\n'; \
	  sleep 1; } | nc -C 127.0.0.1 5555

.PHONY: all fclean clean re t v c p a aa b bb e f ff
