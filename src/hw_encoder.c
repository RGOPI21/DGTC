#include "hw_encoder.h"

AVCodecContext* init_hw_encoder(const char *codec_name, AVBufferRef *hw_device_ctx,
                                int width, int height, int64_t bitrate, AVFilterContext *sink_ctx)
{
    int ret;

    const AVCodec* encoder = avcodec_find_encoder_by_name(codec_name);
    if (!encoder) {
        av_log(NULL, AV_LOG_ERROR, " Target hardware encoder '%s' is not found.\n", codec_name);
        return NULL;
    }

    AVCodecContext *enc_ctx = avcodec_alloc_context3(encoder);
    if (!enc_ctx) {
        av_log(NULL, AV_LOG_ERROR, "Failed to allocate memory for encoder context.\n");
        return NULL;
    }

    enc_ctx->width = width;
    enc_ctx->height = height;
    enc_ctx->bit_rate = bitrate;

    enc_ctx->time_base = (AVRational){1, 30};
    enc_ctx->framerate = (AVRational){30, 1};

    enc_ctx->gop_size = 60;
    enc_ctx->keyint_min = 60;

    enc_ctx->max_b_frames = 0;

    enc_ctx->pix_fmt = AV_PIX_FMT_CUDA;

   if (sink_ctx) {
        AVBufferRef *sink_frames_ctx = av_buffersink_get_hw_frames_ctx(sink_ctx);
        if (sink_frames_ctx) {
            enc_ctx->hw_frames_ctx = av_buffer_ref(sink_frames_ctx);
        }
   } 

    if (!enc_ctx->hw_frames_ctx && hw_device_ctx) {
        enc_ctx->hw_device_ctx = av_buffer_ref(hw_device_ctx);
    }
    
    if (!enc_ctx->hw_frames_ctx && !enc_ctx->hw_device_ctx) {
        av_log(NULL, AV_LOG_ERROR, "Failed to configure hardware backing pool for encoder.\n");
        avcodec_free_context(&enc_ctx);
        return NULL;
    }

    AVDictionary *enc_opts = NULL;
    av_dict_set(&enc_opts, "g","60", 0);
    av_dict_set(&enc_opts, "forced-idr", "1", 0);

    ret = avcodec_open2(enc_ctx, encoder, NULL);
    if (ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Unable to open hardware encoder initialization lane.\n");
        avcodec_free_context(&enc_ctx);
        return NULL;
    }

    return enc_ctx;
}
