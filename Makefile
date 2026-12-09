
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

.PHONY: all fclean clean re t v c p a aa b bb
