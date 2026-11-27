#ifndef MEDIA_PIPELINE_H
#define MEDIA_PIPELINE_H

#include <stdio.h>
#include <inttypes.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>

#include <libavutil/hwcontext.h>
#include <libavutil/buffer.h>
#include <libavutil/opt.h>

#include <libavfilter/avfilter.h>
#include <libavfilter/buffersrc.h>
#include <libavfilter/buffersink.h>

#define OUTPUT_COUNT 3

extern AVFilterContext *buffersrc_ctx;
extern AVFilterGraph *filter_graph;

extern AVFilterContext *global_sinks[3];
extern AVCodecContext *global_encoders[3];

typedef struct {
    int width;
    int height;
    int64_t bitrate;
} OutputProfile;

AVBufferRef* init_cuda_hardware_context(void);



enum AVPixelFormat get_cuda_format(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmt);

AVCodecContext* open_media_stream(const char *filename, AVFormatContext **pFormatContext, AVBufferRef *hw_ctx, int *video_stream_index);

int packets_and_frame_alloc(AVCodecContext *pCodecContext, AVFormatContext *pFormatContext, int video_stream_index);

int decode_packets(AVPacket *pPacket, AVCodecContext *pCodecContext, AVFrame *pFrame);

int init_cuda_filters(AVCodecContext *pCodecContext, const char *filters_descr);

int process_filter_graph (AVFrame *pFrame);

#endif
