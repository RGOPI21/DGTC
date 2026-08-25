#compiler config
CC = gcc
CFLAGS = -Wall -Wextra -O2 -I. $(shell pkg-config --cflags libavcodec libavutil libavformat libavfilter)
LIBS = $(shell pkg-config --libs libavcodec libavutil libavformat libavfilter)

#Target exec
TARGET = video_transcoder

#Src files
SRCS = src/main.c src/media_pipeline.c src/hw_encoder.c src/output_muxer.c
OBJS = src/main.o src/media_pipeline.o src/hw_encoder.o	src/output_muxer.o

all: $(TARGET)

$(TARGET): $(OBJS)
		$(CC) $(OBJS) -o $(TARGET) $(LIBS)

%.o: %.c
		$(CC) $(CFLAGS) -c $< -o $@

clean:
		rm -f $(OBJS) $(TARGET)

