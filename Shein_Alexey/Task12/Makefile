CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O2 -DDEBUG
SRCS = shell.c promptline.c parseline.c

all: myshell

myshell: $(SRCS) shell.h
	$(CC) $(CFLAGS) -o myshell $(SRCS)

clean:
	rm -f myshell

.PHONY: all clean
