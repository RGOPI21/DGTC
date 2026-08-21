#ifndef MEDIA_PIPELINE_H
#define MEDIA_PIPELINE_H

#include <stdio.h>
#include <inttypes.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavformat/avformat.h>
#include <libavutil/buffer.h>

AVBufferRef* init_cuda_hardware_context(void);

AVCodecContext* open_media_stream(const char *filename, AVFormatContext **pFormatContext, AVBufferRef *hw_ctx);

int packets_and_frame_alloc(AVCodecContext *pCodecContext, AVFormatContext *pFormatContext, int video_stream_index);

int decode_packets(AVPacket *pPacket, AVCodecContext *pCodecContext, AVFrame *pFrame);

#endif
