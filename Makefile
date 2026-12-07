
NAME = ircserv
SRC	= Channel.cpp Client.cpp Commands.cpp Server.cpp main.cpp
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

.PHONY: all fclean clean re t v c p
