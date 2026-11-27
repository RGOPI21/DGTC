#ifndef OUTPUT_MUXER_H
#define OUTPUT_MUXER_H

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>

typedef struct HlsMuxerContext {
    AVFormatContext *format_context;
    AVStream *video_stream;
} HlsMuxerContext;

extern HlsMuxerContext global_muxers[3];

int init_hls_muxers(const char *base_directory, AVCodecContext *encoder_ctxs[]);

void close_hls_muxers(void);

int write_encoded_packet(int stream_index, AVPacket *packet, AVRational encoder_timebase);

int generate_master_manifest(const char *base_directory, const HlsMuxerContext *ctx_array, const int64_t *bitrates, const char **stream_names);

#endif

