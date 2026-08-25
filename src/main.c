#include "media_pipeline.h"
#include "hw_encoder.h"

AVFilterContext *buffersrc_ctx  = NULL;
AVFilterContext *buffersink_ctx = NULL;
AVFilterContext *global_sinks[3] = {NULL, NULL, NULL};
AVCodecContext *global_encoders[3] = {NULL, NULL, NULL};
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

    const char *parallel_filter_descr = "split=3[v1][v2][v3]; "
                                        "[v1]scale_cuda=1920:1080[out_1080]; "
                                        "[v2]scale_cuda=1280:720[out_720]; "
                                        "[v3]scale_cuda=854:480[out_480]"; 
    int filter_init_ret = init_cuda_filters(dec_ctx, parallel_filter_descr);
    if (filter_init_ret < 0) {
        av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to intialize parallel CUDA filterGraph configurations.\n");
        avcodec_free_context(&dec_ctx);
        avformat_close_input(&fmt_ctx);
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    int target_widths[3] = {1920, 1280, 854};
    int target_heights[3] = {1080, 720, 480};
    int64_t target_bitrates[3] = {5000000, 2500000, 1000000};

    av_log(NULL, AV_LOG_INFO, "Initializing parallel CUDA hardware encoders..\n");

    for (int i = 0; i < 3; i++) {
        global_encoders[i] = init_hw_encoder("h264_nvenc", hw_ctx,
                                             target_widths[i],
                                             target_heights[i],
                                             target_bitrates[i]);
        if (!global_encoders[i]) {
            av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to initialize hardware encoder at index %d\n", i);
            avcodec_free_context(&dec_ctx);
            avformat_close_input(&fmt_ctx);
            av_buffer_unref(&hw_ctx);
            return 1;
        }
    }

    av_log(NULL, AV_LOG_INFO, "Parallel hardware encoders have been setup.\n");

    av_log(NULL, AV_LOG_INFO, "Hardware stream chunk processing using zero-copy filter lane...\n\n");

    int result = packets_and_frame_alloc(dec_ctx, fmt_ctx, video_stream_index);
    
    if (result < 0) {
        av_log(NULL, AV_LOG_ERROR, "Worker pipelining process interrupted by an error.\n");    
    } else {
        av_log(NULL, AV_LOG_INFO, "Stream block decoding and filtering completed with no errors.\n");
    }
    
    for (int i = 0; i < 3; i++) {
        if (global_encoders[i]) {
            avcodec_free_context(&global_encoders[i]);
        }
    }

    if (!filter_graph) {
       avfilter_graph_free(&filter_graph); 
    }
    avcodec_free_context(&dec_ctx);
    avformat_close_input(&fmt_ctx);
    av_buffer_unref(&hw_ctx);

    return 0;
}

