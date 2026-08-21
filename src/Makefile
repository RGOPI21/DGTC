#compiler config
CC = gcc
CFLAGS = -Wall -Wextra -O2 $(shell pkg-config --cflags libavcodec libavutil)
LIBS = $(shell pkg-config --libs libavcodec libavutil)

#Target exec
TARGET = gpu_init

#Src files
SRCS = 01_gpu_init.c
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
		$(CC) $(OBJS) -o $(TARGET) $(LIBS)

%.o: %.c
		$(CC) $(CFLAGS) -c $< -o $@

clean:
		rm -f $(OBJS) $(TARGET)

