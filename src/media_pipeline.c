#include "media_pipeline.h"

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

static enum AVPixelFormat get_cuda_format(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmt)
{
    (void)ctx;
    const enum AVPixelFormat *p;

    for (p = pix_fmt; *p != -1; ++p) {
        if (*p == AV_PIX_FMT_CUDA) {
            return *p;
        }
    }
    fprintf(stderr,"Failed to find CUDA pixel format in stream.\n");
        return AV_PIX_FMT_NONE;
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

    pCodecContext->get_format = get_cuda_format;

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

int packets_and_frame_alloc(AVCodecContext *pCodecContext, AVFormatContext *pFormatContext, int video_stream_index)
{
    AVFrame *pFrame = av_frame_alloc();
    if (!pFrame) {
        fprintf(stderr,"Failed to allocate memory for AVFrame.\n");
        return -1;
    }

    AVPacket *pPacket = av_packet_alloc();
    if (!pPacket) {
        fprintf(stderr,"Failed to allocate memory for AVPacket.\n");
        return -1;
    }

    int response = 0;
    int number_of_packets_to_process = 4;

    while (av_read_frame(pFormatContext, pPacket) >= 0) {
        if (pPacket->stream_index == video_stream_index) {
            
            response = decode_packets(pPacket, pCodecContext, pFrame);
            av_packet_unref(pPacket);
            
            if (response < 0)
                break;

            if (--number_of_packets_to_process <= 0) break;    
        } 
        av_packet_unref(pPacket);
    }
        
        av_packet_free(&pPacket);
        av_frame_free(&pFrame);

        return response;
}

int decode_packets(AVPacket *pPacket, AVCodecContext *pCodecContext, AVFrame *pFrame)
{
    int response = avcodec_send_packet(pCodecContext, pPacket);

    if (response < 0) {
        fprintf(stderr,"Error while sending packet to the decoder:%s", av_err2str(response));
        return response;
    }

    while (response >= 0) {
        response = avcodec_receive_frame(pCodecContext, pFrame);
        if (response == AVERROR(EAGAIN) || response == AVERROR_EOF) {
            break;
        } else if (response < 0) {
            fprintf(stderr,"Error while receiving a frame from the decoder:%s", av_err2str(response));
            return response;
        }

        printf("Frame %lld (type=%c,format=%d) | Height:%d | Width:%d",
               (long long) pCodecContext->frame_num,
                av_get_picture_type_char(pFrame->pict_type),
                pFrame->format,
                pFrame->height,
                pFrame->width
              );
        av_frame_unref(pFrame);
    }
    return 0;
}


