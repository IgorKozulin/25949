CC = gcc
CFLAGS = -O2 -DDEBUG
TARGET = myshell
OBJS = shell.o promptline.o parseline.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

shell.o: shell.c shell.h
	$(CC) $(CFLAGS) -c shell.c -o shell.o

promptline.o: promptline.c shell.h
	$(CC) $(CFLAGS) -c promptline.c -o promptline.o

parseline.o: parseline.c shell.h
	$(CC) $(CFLAGS) -c parseline.c -o parseline.o

clean:
	rm -f $(TARGET) $(OBJS)
