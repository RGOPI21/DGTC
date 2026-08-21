#compiler config
CC = gcc
CFLAGS = -Wall -Wextra -O2 $(shell pkg-config --cflags libavcodec libavutil libavformat)
LIBS = $(shell pkg-config --libs libavcodec libavutil libavformat)

#Target exec
TARGET = gpu_init

#Src files
SRCS = src/01_gpu_init.c
OBJS = src/01_gpu_init.o

all: $(TARGET)

$(TARGET): $(OBJS)
		$(CC) $(OBJS) -o $(TARGET) $(LIBS)

%.o: %.c
		$(CC) $(CFLAGS) -c $< -o $@

clean:
		rm -f $(OBJS) $(TARGET)

