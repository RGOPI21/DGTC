#compiler config
CC = gcc
CFLAGS = -Wall -Wextra -O2 -I. $(shell pkg-config --cflags libavcodec libavutil libavformat)
LIBS = $(shell pkg-config --libs libavcodec libavutil libavformat)

#Target exec
TARGET = cdn_worker

#Src files
SRCS = src/main.c src/media_pipeline.c
OBJS = src/main.o src/media_pipeline.o

all: $(TARGET)

$(TARGET): $(OBJS)
		$(CC) $(OBJS) -o $(TARGET) $(LIBS)

%.o: %.c
		$(CC) $(CFLAGS) -c $< -o $@

clean:
		rm -f $(OBJS) $(TARGET)

