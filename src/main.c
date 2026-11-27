#include "media_pipeline.h"
#include "hw_encoder.h"
#include "output_muxer.h"

AVFilterContext *buffersrc_ctx  = NULL;
AVFilterContext *buffersink_ctx = NULL;
AVFilterContext *global_sinks[OUTPUT_COUNT] = {NULL, NULL, NULL};
AVCodecContext *global_encoders[OUTPUT_COUNT] = {NULL, NULL, NULL};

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

    const char *multi_resolution_filter_descr = "split=3[v1][v2][v3]; "
                                                "[v1]scale_cuda=w=1920:h=1080,format=cuda[out_1080]; "
                                                "[v2]scale_cuda=w=1280:h=720,format=cuda[out_720]; "
                                                 "[v3]scale_cuda=w=854:h=480,format=cuda[out_480]";  
    
    int filter_init_ret = init_cuda_filters(dec_ctx, multi_resolution_filter_descr) ;
    if (filter_init_ret < 0) {
        av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to intialize parallel CUDA filterGraph configurations.\n");
        avcodec_free_context(&dec_ctx);
        avformat_close_input(&fmt_ctx);
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    OutputProfile output_profiles[3] = {
        {1920, 1080, 5000000},
        {1280, 720,  2500000},
        {854,  480,  1000000}
    };
    

    av_log(NULL, AV_LOG_INFO, "Initializing parallel CUDA hardware encoders..\n");

    for (int i = 0; i < 3; i++) {
        global_encoders[i] = init_hw_encoder("h264_nvenc", hw_ctx,
                                             output_profiles[i].width,
                                             output_profiles[i].height,
                                             output_profiles[i].bitrate,
                                             global_sinks[i]);
        if (!global_encoders[i]) {
            av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to initialize hardware encoder at index %d\n", i);
            avcodec_free_context(&dec_ctx);
            avformat_close_input(&fmt_ctx);
            av_buffer_unref(&hw_ctx);
            return 1;
        }
    }
        /*if (global_sinks[i]) {
            AVBufferRef *sink_frames_ctx = av_buffersink_get_hw_frames_ctx(global_sinks[i]);
            if (sink_frames_ctx) {
                if (global_encoders[i]->hw_frames_ctx) {
                    av_buffer_unref(&global_encoders[i]->hw_frames_ctx);
                }
                global_encoders[i]->hw_frames_ctx = av_buffer_ref(sink_frames_ctx);
            }
        }*/
    

    av_log(NULL, AV_LOG_INFO, "Parallel hardware encoders have been setup.\n");

    int muxer_ret = init_hls_muxers("output_directory", global_encoders);
    if (muxer_ret < 0) {
        av_log(NULL, AV_LOG_FATAL, "Fatal: Failed to initialize HLS output folders.\n");

        for (int i = 0; i < 3; i++) {if (global_encoders[i]) avcodec_free_context(&global_encoders[i]);}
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

    close_hls_muxers();
    
    for (int i = 0; i < 3; i++) {
        if (global_encoders[i]) {
            avcodec_free_context(&global_encoders[i]);
        }
    }

    if (filter_graph) {
       avfilter_graph_free(&filter_graph); 
    }
    avcodec_free_context(&dec_ctx);
    avformat_close_input(&fmt_ctx);
    av_buffer_unref(&hw_ctx);

    return 0;
}

