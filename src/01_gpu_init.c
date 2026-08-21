#include <stdio.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavformat/avformat.h>

AVBufferRef* init_cuda_hardware_context(void)
{
    enum AVHWDeviceType type_name;
    type_name = av_hwdevice_find_type_by_name("cuda");

    if (type_name == AV_HWDEVICE_TYPE_NONE) {
        fprintf(stderr, "CUDA hardware device type not found.\n");
        return NULL;
    }

    AVBufferRef *hw_device_ctx = NULL;
    int response_status;

    response_status = av_hwdevice_ctx_create(&hw_device_ctx, type_name, NULL, NULL, 0);
    if (response_status < 0) {
        fprintf(stderr, "Failed to create specified HW device.\n");
        return NULL ;
    }

    printf("CUDA hardware context intialized successfully.\n");

    return hw_device_ctx;
}

AVCodecContext* open_media_stream(const char *filename, AVFormatContext **pFormatContext, AVBufferRef *hw_ctx)
{
   
    AVCodecContext *pCodecContext = NULL;

    *pFormatContext = avformat_alloc_context();
    if (!(*pFormatContext)) {
        fprintf(stderr, "ERROR could not allocate memory for Format context.\n");
        return NULL;
    }

    if (avformat_open_input(pFormatContext, filename, NULL, NULL) < 0) {
        fprintf(stderr,"ERROR, unable to open the file.\n");
        avformat_free_context(*pFormatContext);
        *pFormatContext = NULL;
        return NULL;
    }

    if (avformat_find_stream_info(*pFormatContext, NULL) < 0) {
        fprintf(stderr,"ERROR, unable to get the stream info.\n");
        return NULL;
    }
   
    const AVCodec *pCodec = NULL;
    AVCodecParameters *pCodecParameters = NULL;
    int video_stream_index = -1;

    for (unsigned int i = 0; i < (*pFormatContext)->nb_streams; i++) {
        
       AVCodecParameters *pLocalCodecParameters = NULL;
       pLocalCodecParameters = (*pFormatContext)->streams[i]->codecpar;
       
       const AVCodec *pLocalCodec = NULL;
       pLocalCodec = avcodec_find_decoder(pLocalCodecParameters->codec_id);

       if (pLocalCodec == NULL) {
            fprintf(stderr,"ERROR unsupported codec.\n");
       }

       if (pLocalCodecParameters->codec_type == AVMEDIA_TYPE_VIDEO) {
            if (video_stream_index == -1) {
                video_stream_index = i;
                pCodec = pLocalCodec;
                pCodecParameters = pLocalCodecParameters;
            }
       }
    }

    if (video_stream_index == -1) {
        fprintf(stderr,"Error, File %s doesn't contain a video stream!", filename);
        goto cleanup_codec;    
    }

    pCodecContext = avcodec_alloc_context3(pCodec);
    if (!pCodecContext) {
        fprintf(stderr,"Failed to allocate memory for AVCodecContext");
        goto cleanup_codec;    
    }

    pCodecContext->hw_device_ctx = av_buffer_ref(hw_ctx);
    if (!pCodecContext->hw_device_ctx) {
        fprintf(stderr,"Failed to clone hardware context reference.\n");
        goto cleanup_codec;    
    }

    if (avcodec_parameters_to_context(pCodecContext, pCodecParameters) < 0) {
       fprintf(stderr,"Failed to copy codec parameters to context");
       goto cleanup_codec;
    }

    if (avcodec_open2(pCodecContext, pCodec, NULL) < 0) {
        fprintf(stderr,"Failed to open codec intialization pipeline.\n");
        goto cleanup_codec;
    }

    return pCodecContext;

cleanup_codec:
    avcodec_free_context(&pCodecContext);
    avformat_close_input(pFormatContext);
    return NULL;
}


int main(int argc, char *argv[])
{
    if(argc < 2) {
        fprintf(stderr,"Usage: %s <input_video_file>\n", argv[0]);
        return 1;
    }    

    AVBufferRef *hw_ctx = init_cuda_hardware_context();
    if (!hw_ctx) {
        return 1;
    }

    AVFormatContext *fmt_ctx = NULL;
    AVCodecContext *dec_ctx = open_media_stream(argv[1], &fmt_ctx, hw_ctx);
    if (!dec_ctx) {
        av_buffer_unref(&hw_ctx);
        return 1;
    }

    printf("Successfully mapped media stream to target decode context!\n");

    avcodec_free_context(&dec_ctx);
    avformat_close_input(&fmt_ctx);
    av_buffer_unref(&hw_ctx);

    return 0;
}
