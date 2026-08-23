#include "media_pipeline.h"

AVFilterContext *buffersrc_ctx  = NULL;
AVFilterContext *buffersink_ctx = NULL;
AVFilterGraph   *filter_graph   = NULL;

int main(int argc, char *argv[])
{
    av_log_set_level(AV_LOG_INFO);

    if(argc < 2) {
        av_log(NULL, AV_LOG_ERROR, "Usage: %s <input_video_file>\n", argv[0]);
        return 1;
    }    

    AVBufferRef *hw_ctx = init_cuda_hardware_context();
    if (!hw_ctx) {
        av_log(NULL, AV_LOG_FATAL, "Fatal: GPU hardware accelerator context dropped.\n");
        return 1;
    }
    
    int video_stream_index = -1;
    AVFormatContext *fmt_ctx = NULL;

    AVCodecContext *dec_ctx = open_media_stream(argv[1], &fmt_ctx, hw_ctx, &video_stream_index);
    if (!dec_ctx) {
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    av_log(dec_ctx, AV_LOG_INFO, "Mapped media stream to target decode context (Stream Index: %d).\n", video_stream_index);

    const char *filters_descr = "scale_cuda:1920:1080";
    int filter_init_ret = init_cuda_filters(dec_ctx, filters_descr);
    if (filter_init_ret < 0) {
        av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to intialize CUDA filterGraph configurations.\n");
        avcodec_free_context(&dec_ctx);
        avformat_close_input(&fmt_ctx);
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    av_log(NULL, AV_LOG_INFO, "Hardware stream chunk processing using zero-copy filter lane...\n\n");

    int result = packets_and_frame_alloc(dec_ctx, fmt_ctx, video_stream_index);
    
    if (result < 0) {
        av_log(NULL, AV_LOG_ERROR, "Worker pipelining process interrupted by an error.\n");    
    } else {
        av_log(NULL, AV_LOG_INFO, "Stream block decoding and filtering completed with no errors.\n");
    }
    if (!filter_graph) {
       avfilter_graph_free(&filter_graph); 
    }
    avcodec_free_context(&dec_ctx);
    avformat_close_input(&fmt_ctx);
    av_buffer_unref(&hw_ctx);

    return 0;
}

