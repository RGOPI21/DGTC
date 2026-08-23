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


extern AVFilterContext *buffersrc_ctx;
extern AVFilterContext *buffersink_ctx;
extern AVFilterGraph *filter_graph;

AVBufferRef* init_cuda_hardware_context(void);

enum AVPixelFormat get_cuda_format(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmt);

AVCodecContext* open_media_stream(const char *filename, AVFormatContext **pFormatContext, AVBufferRef *hw_ctx, int *video_stream_index);

int packets_and_frame_alloc(AVCodecContext *pCodecContext, AVFormatContext *pFormatContext, int video_stream_index);

int decode_packets(AVPacket *pPacket, AVCodecContext *pCodecContext, AVFrame *pFrame, AVFrame *pFilteredFrame);

int init_cuda_filters(AVCodecContext *pCodecContext, const char *filters_descr);

int process_filter_graph (AVFrame *pFrame, AVFrame *pFilteredFrame);

#endif
