#ifndef HW_ENCODER_H
#define HW_ENCODER_H


#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/log.h>
#include <libavutil/buffer.h>

AVCodecContext* init_hw_encoder(const char *codec_name, AVBufferRef *hw_device_ctx,
                                int width, int height, int64_t bitrate);


#endif

