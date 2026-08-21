#include "media_pipeline.h"

int main(int argc, char *argv[])
{
    if(argc < 2) {
        fprintf(stderr,"Usage: %s <input_video_file>\n", argv[0]);
        return 1;
    }    

    AVBufferRef *hw_ctx = init_cuda_hardware_context();
    if (!hw_ctx) {
        fprintf(stderr,"Fatal: GPU hardware accelerator context dropped.\n");
        return 1;
    }

    AVFormatContext *fmt_ctx = NULL;
    AVCodecContext *dec_ctx = open_media_stream(argv[1], &fmt_ctx, hw_ctx);
    if (!dec_ctx) {
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    int video_stream_index = -1;
    for (unsigned int i = 0; i < fmt_ctx->nb_streams; i++) {
        if (fmt_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            video_stream_index = (int)i;
            break;
        }
    }

    printf("Successfully mapped media stream to target decode context!\n");
    printf("Beginning hardware stream chunk processing...\n\n");

    int result = packets_and_frame_alloc(dec_ctx, fmt_ctx, video_stream_index);
    
    if (result < 0) {
        fprintf(stderr,"Worker process interrupted.\n");    
    } else {
        printf("\nStream block decoding completed with no errors.\n");
    }

    avcodec_free_context(&dec_ctx);
    avformat_close_input(&fmt_ctx);
    av_buffer_unref(&hw_ctx);

    return 0;
}

