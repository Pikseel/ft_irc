# **************************************************************************** #
#                                                                              #
#                                                         :::      ::::::::    #
#    Makefile                                           :+:      :+:    :+:     #
#                                                     +:+ +:+         +:+       #
#    ft_irc - Internet Relay Chat server                                       #
#                                                                              #
# **************************************************************************** #

NAME        := ircserv

CXX         := c++
CXXFLAGS    := -Wall -Wextra -Werror -std=c++98
INCLUDES    := -I mandatory/includes

SRC_DIR     := mandatory
OBJ_DIR     := objs

SRCS        := $(shell find $(SRC_DIR) -type f -name "*.cpp")
OBJS        := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))

GREEN       := \033[32m
RESET       := \033[0m

all: $(NAME)

$(NAME): $(OBJS)
	@$(CXX) $(CXXFLAGS) $(INCLUDES) $(OBJS) -o $(NAME)
	@echo "$(GREEN)✓ $(NAME) compiled$(RESET)"

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	@$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

clean:
	@rm -rf $(OBJ_DIR)

fclean: clean
	@rm -f $(NAME)

re: fclean all

.PHONY: all clean fclean re
