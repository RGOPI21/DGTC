#include "media_pipeline.h"
#include "output_muxer.h"


AVBufferRef* init_cuda_hardware_context(void)
{
    enum AVHWDeviceType type_name;
    type_name = av_hwdevice_find_type_by_name("cuda");

    if (type_name == AV_HWDEVICE_TYPE_NONE) {
        av_log(NULL, AV_LOG_ERROR, "CUDA hardware device type not found.\n");
        return NULL;
    }

    AVBufferRef *hw_device_ctx = NULL;
    int response_status;

    response_status = av_hwdevice_ctx_create(&hw_device_ctx, type_name, NULL, NULL, 0);
    if (response_status < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to create specified HW device.\n");
        return NULL ;
    }

    av_log(NULL, AV_LOG_INFO, "CUDA hardware context intialized successfully.\n");

    return hw_device_ctx;
}

enum AVPixelFormat get_cuda_format(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmt)
{
    (void)ctx;
    const enum AVPixelFormat *p;

    for (p = pix_fmt; *p != -1; ++p) {
        if (*p == AV_PIX_FMT_CUDA) {
            return *p;
        }
    }
    av_log(ctx, AV_LOG_ERROR, "Failed to find CUDA pixel format in stream.\n");
        return AV_PIX_FMT_NONE;
}

AVCodecContext* open_media_stream(const char *filename, AVFormatContext **pFormatContext, AVBufferRef *hw_ctx, int *video_stream_index)
{ 
    AVCodecContext *pCodecContext = NULL;

    *pFormatContext = avformat_alloc_context();
    if (!(*pFormatContext)) {
        av_log(NULL, AV_LOG_ERROR, "ERROR could not allocate memory for Format context.\n");
        return NULL;
    }

    if (avformat_open_input(pFormatContext, filename, NULL, NULL) < 0) {
        av_log(NULL, AV_LOG_ERROR, "ERROR, unable to open the file.\n");
        avformat_free_context(*pFormatContext);
        *pFormatContext = NULL;
        return NULL;
    }

    if (avformat_find_stream_info(*pFormatContext, NULL) < 0) {
        av_log(*pFormatContext, AV_LOG_ERROR, "ERROR, unable to get the stream info.\n");
        goto cleanup_codec;
    }
   
    const AVCodec *pCodec = NULL;
    AVCodecParameters *pCodecParameters = NULL;
    *video_stream_index = -1;

    for (unsigned int i = 0; i < (*pFormatContext)->nb_streams; i++) {
        
        AVCodecParameters *pLocalCodecParameters = (*pFormatContext)->streams[i]->codecpar;
        const AVCodec *pLocalCodec = NULL;
        
        if (pLocalCodecParameters->codec_type == AVMEDIA_TYPE_VIDEO && pLocalCodecParameters->codec_id == AV_CODEC_ID_H264) {
            pLocalCodec = avcodec_find_decoder_by_name("h264_cuvid");
        }
                
        if (!pLocalCodec) {
            pLocalCodec = avcodec_find_decoder(pLocalCodecParameters->codec_id);
        }

        if (pLocalCodec == NULL) {
            av_log(*pFormatContext, AV_LOG_ERROR, "Unsupported codec found on stream %u.\n", i);
            continue;
        }

        if (pLocalCodecParameters->codec_type == AVMEDIA_TYPE_VIDEO) {
            if (*video_stream_index == -1) {
                *video_stream_index = i;
                pCodec = pLocalCodec;
                pCodecParameters = pLocalCodecParameters;
            }
        }
    }

    if (*video_stream_index == -1) {
        av_log(*pFormatContext, AV_LOG_ERROR, "Error, File %s doesn't contain a video stream.\n", filename);
        goto cleanup_codec;    
    }

    pCodecContext = avcodec_alloc_context3(pCodec);
    if (!pCodecContext) {
        av_log(NULL, AV_LOG_ERROR, "Failed to allocate memory for AVCodecContext\n");
        goto cleanup_codec;    
    }

    pCodecContext->hw_device_ctx = av_buffer_ref(hw_ctx);
    if (!pCodecContext->hw_device_ctx) {
        av_log(pCodecContext, AV_LOG_ERROR, "Failed to clone hardware context reference.\n");
        goto cleanup_codec;    
    }

    pCodecContext->get_format = get_cuda_format;

    if (avcodec_parameters_to_context(pCodecContext, pCodecParameters) < 0) {
       av_log(pCodecContext, AV_LOG_ERROR, "Failed to copy codec parameters to context.\n");
       goto cleanup_codec;
    }

    if (avcodec_open2(pCodecContext, pCodec, NULL) < 0) {
        av_log(pCodecContext, AV_LOG_ERROR, "Failed to open codec intialization pipeline.\n");
        goto cleanup_codec;
    }

    return pCodecContext;

cleanup_codec:
    if (pCodecContext) {
        avcodec_free_context(&pCodecContext);
    }
    avformat_close_input(pFormatContext);
    *video_stream_index = -1;
    return NULL;
}



int packets_and_frame_alloc(AVCodecContext *pCodecContext, AVFormatContext *pFormatContext, int video_stream_index)
{
    AVFrame *pFrame = av_frame_alloc();
    if (!pFrame) {
        av_log(pCodecContext, AV_LOG_ERROR, "Failed to allocate memory for raw AVFrame.\n");
        return AVERROR(ENOMEM);
    }
    
    /*AVFrame *pFilteredFrame = av_frame_alloc();
    if (!pFilteredFrame) {
        av_log(pCodecContext, AV_LOG_ERROR, "Failed to allocate memory for pFilteredFrame.\n");
        av_frame_free(&pFrame);
        return AVERROR(ENOMEM);
    }*/

    AVPacket *pPacket = av_packet_alloc();
    if (!pPacket) {
        av_log(pCodecContext, AV_LOG_ERROR, "Failed to allocate memory for AVPacket.\n");
        av_frame_free(&pFrame);
        return AVERROR(ENOMEM);
    }

    int response = 0;

    while (av_read_frame(pFormatContext, pPacket) >= 0) {
        if (pPacket->stream_index == video_stream_index) {
            response = decode_packets(pPacket, pCodecContext, pFrame);
            av_packet_unref(pPacket);

            if (response < 0) {
                av_log(NULL, AV_LOG_ERROR, "Halts processing pipeline due to decoding error.\n");
                break;
            }
        } else {
            av_packet_unref(pPacket);
        }
    }

    int flush_desc = avcodec_send_packet(pCodecContext, NULL);
    if (flush_desc >= 0) {
        while (1) {
            int drain_res = avcodec_receive_frame(pCodecContext, pFrame);

            if (drain_res == AVERROR_EOF) break;
            else if (drain_res == AVERROR(EAGAIN)) break;
            else if (drain_res < 0) {
                av_log(pCodecContext, AV_LOG_ERROR, "Error draining trailing frame from decoder.\n");
                break;
            }

            int filter_res = process_filter_graph(pFrame);
            if (filter_res < 0) break;

            av_frame_unref(pFrame);
        }
    }

    int flush_filter = av_buffersrc_add_frame_flags(buffersrc_ctx, NULL, 0);
    if (flush_filter >= 0) {
        AVFrame *drained_frame = av_frame_alloc();
        AVPacket *flush_pkt = av_packet_alloc();
        if (drained_frame && flush_pkt) {
            for (int i = 0; i < 3; i++) {
                while (1) {
                    int sink_res = av_buffersink_get_frame(global_sinks[i], drained_frame);
                    if (sink_res == AVERROR(EAGAIN) || sink_res == AVERROR_EOF) break;
                    if (sink_res < 0) {
                        av_log(NULL, AV_LOG_ERROR, "Error draining trailing filter frames.\n");
                        break;
                    }

                    AVRational sink_tb = av_buffersink_get_time_base(global_sinks[i]);
                    drained_frame->pts = av_rescale_q(drained_frame->pts, sink_tb, global_encoders[i]->time_base);

                    if (avcodec_send_frame(global_encoders[i], drained_frame) >= 0) {
                        while (1) {
                            int enc_res = avcodec_receive_packet(global_encoders[i], flush_pkt);
                            if (enc_res == AVERROR(EAGAIN) || enc_res == AVERROR_EOF) break;
                            if (enc_res < 0) break;
                            write_encoded_packet(i, flush_pkt, global_encoders[i]->time_base);
                            av_packet_unref(flush_pkt);
                        }
                    }
                    av_frame_unref(drained_frame);
                }

                // Flush encoder i
                if (avcodec_send_frame(global_encoders[i], NULL) >= 0) {
                    while (1) {
                        int enc_res = avcodec_receive_packet(global_encoders[i], flush_pkt);
                        if (enc_res == AVERROR(EAGAIN) || enc_res == AVERROR_EOF) break;
                        if (enc_res < 0) break;
                        write_encoded_packet(i, flush_pkt, global_encoders[i]->time_base);
                        av_packet_unref(flush_pkt);
                    }
                }
            }
        }
        av_packet_free(&flush_pkt);
        av_frame_free(&drained_frame);
    }

    av_packet_free(&pPacket);
    av_frame_free(&pFrame);

    return response;
}

int decode_packets(AVPacket *pPacket, AVCodecContext *pCodecContext, AVFrame *pFrame)
{
    int response = avcodec_send_packet(pCodecContext, pPacket);

    if (response < 0) {
        av_log(pCodecContext, AV_LOG_ERROR, "Error while sending packet to the decoder:%s\n", av_err2str(response));
        return response;
    }

    while (response >= 0) {
        response = avcodec_receive_frame(pCodecContext, pFrame);
        if (response == AVERROR(EAGAIN) || response == AVERROR_EOF) {
            break;
        } else if (response < 0) {
            av_log(pCodecContext,AV_LOG_ERROR,"Error while receiving a frame from the decoder:%s\n", av_err2str(response));
            return response;
        }
        int filter_ret = process_filter_graph(pFrame);
        if (filter_ret < 0) {
            av_log(NULL, AV_LOG_ERROR, "Filter Graph processing failed: %s\n", av_err2str(filter_ret));
            return filter_ret;
        }
        av_frame_unref(pFrame);
    }
    return 0;
}

int init_cuda_filters(AVCodecContext *pCodecContext, const char *filters_descr)
{
        char args[512];
        int ret;

        const AVFilter *buffersrc = avfilter_get_by_name("buffer");
        const AVFilter *buffersink = avfilter_get_by_name("buffersink");

        AVFilterInOut *outputs = avfilter_inout_alloc();
        
        AVFilterInOut *inputs_head = NULL;
        AVFilterInOut *inputs_curr = NULL;

        filter_graph = avfilter_graph_alloc();

        if (!filter_graph || !outputs) {
            ret = AVERROR(ENOMEM);
            goto end;
        }

        AVRational time_base = pCodecContext->time_base;

        if (time_base.num == 0 || time_base.den == 0) {
            if (pCodecContext->framerate.num > 0) {
                time_base.num = pCodecContext->framerate.den;
                time_base.den = pCodecContext->framerate.num;
            } else {
                time_base.num = 1;
                time_base.den = 30;
            }
        }

        AVRational sar = pCodecContext->sample_aspect_ratio;
        if (sar.num <= 0 || sar.den <= 0) {
            sar = (AVRational){1, 1};
        }

        snprintf(args, sizeof(args), 
                "video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:pixel_aspect=%d/%d",
                pCodecContext->width, pCodecContext->height, pCodecContext->pix_fmt,
                time_base.num, time_base.den,
                sar.num, sar.den);

        buffersrc_ctx = avfilter_graph_alloc_filter(filter_graph, buffersrc, "in");

        if (!buffersrc_ctx) {
            av_log(NULL, AV_LOG_ERROR, "Cannot allocate CUDA buffer source.\n");
            ret = AVERROR(ENOMEM);
            goto end;
        }

        if (!pCodecContext->hw_device_ctx) {
            av_log(NULL, AV_LOG_ERROR, "The pipelie is missing a valid hw_device_ctx configuration.\n");
            ret = AVERROR(EINVAL);
            goto end;
            
        }

        buffersrc_ctx->hw_device_ctx = av_buffer_ref(pCodecContext->hw_device_ctx);
        if (!buffersrc_ctx->hw_device_ctx) {
            ret = AVERROR(ENOMEM);
            goto end;
        }
        
        AVBufferRef *frames_ref = pCodecContext->hw_frames_ctx ? av_buffer_ref(pCodecContext->hw_frames_ctx) : NULL;

        if (!frames_ref) {
            frames_ref = av_hwframe_ctx_alloc(pCodecContext->hw_device_ctx);
            if (!frames_ref) {
                ret = AVERROR(ENOMEM);
                goto end;
            }

            AVHWFramesContext *frames_ctx = (AVHWFramesContext *)frames_ref->data;
            frames_ctx->format            = AV_PIX_FMT_CUDA;
            frames_ctx->sw_format         = AV_PIX_FMT_NV12;
            frames_ctx->width             = pCodecContext->width;
            frames_ctx->height            = pCodecContext->height;
            frames_ctx->initial_pool_size = 8;

            ret = av_hwframe_ctx_init(frames_ref);
            if (ret < 0) {
                av_buffer_unref(&frames_ref);
                goto end;
            }
        }

        AVBufferSrcParameters *par = av_buffersrc_parameters_alloc();
        if (!par) {
            av_buffer_unref(&frames_ref);
            ret = AVERROR(ENOMEM);
            goto end;
        }
        par->format                = pCodecContext->pix_fmt;
        par->time_base             = time_base;
        par->width                 = pCodecContext->width;
        par->height                = pCodecContext->height;
        par->sample_aspect_ratio   = sar;
        par->hw_frames_ctx         = frames_ref;

        ret = av_buffersrc_parameters_set(buffersrc_ctx, par);
        av_freep(&par);
        av_buffer_unref(&frames_ref);
        if (ret < 0) {
            goto end;
        }

        ret = avfilter_init_str(buffersrc_ctx, args);
        if (ret < 0) {
            av_log(NULL, AV_LOG_ERROR, "Cannot initialize CUDA buffer source.\n");
            goto end;
        }

        const char *sink_names[3] = {"out_1080", "out_720", "out_480"};
        
        for (int i = 0; i < 3; i++) {
            ret = avfilter_graph_create_filter(&global_sinks[i], buffersink, sink_names[i], 
                                           NULL, NULL, filter_graph);
            if (ret < 0) {
                av_log(NULL, AV_LOG_ERROR, "Cannot create CUDA buffer sink for %s.\n", sink_names[i]);
                goto end;
            }
        }

        outputs->name       = av_strdup("in");
        outputs->filter_ctx = buffersrc_ctx;
        outputs->pad_idx    = 0;
        outputs->next       = NULL;
         
        if (!outputs->name) {
            ret = AVERROR(ENOMEM);
            goto end;
        }

        for (int i = 0; i < 3; i++) {
            AVFilterInOut *next_input = avfilter_inout_alloc();
            if (!next_input) {
                ret = AVERROR(ENOMEM);
                goto end;
            }

            next_input->name        = av_strdup(sink_names[i]);
            next_input->filter_ctx  = global_sinks[i];
            next_input->pad_idx     = 0;
            next_input->next        = NULL;

            if (!next_input->name) {
                avfilter_inout_free(&next_input);
                ret = AVERROR(ENOMEM);
                goto end;
            }
            
            if (!inputs_head) {
                inputs_head = next_input;
            } else {
                inputs_curr->next = next_input;
            }
            inputs_curr = next_input;
        }

        ret = avfilter_graph_parse_ptr(filter_graph, filters_descr, &inputs_head, &outputs, NULL);
        if(ret < 0) goto end;
         
        
        for (unsigned int i = 0; i < filter_graph->nb_filters; i++) {
            AVBufferRef *gpu_ref = av_buffer_ref(pCodecContext->hw_device_ctx);
            if(!gpu_ref) {
                av_log(NULL, AV_LOG_ERROR, "out of memory allocating GPU for filter %s\n",
                        filter_graph->filters[i]->name);
                ret = AVERROR(ENOMEM);
                goto end;
            }
            av_buffer_unref(&filter_graph->filters[i]->hw_device_ctx);
            filter_graph->filters[i]->hw_device_ctx = gpu_ref;
            
        }

        ret = avfilter_graph_config(filter_graph, NULL);
        if(ret < 0) goto end;

end:
        if (inputs_head) {
            avfilter_inout_free(&inputs_head);
        }
        if (outputs) {
            avfilter_inout_free(&outputs);
        }
        if (ret < 0 && filter_graph) {
           avfilter_graph_free(&filter_graph); 
        }

        return ret;
}

int process_filter_graph (AVFrame *pFrame)
{
    int ret = av_buffersrc_add_frame_flags(buffersrc_ctx, pFrame, AV_BUFFERSRC_FLAG_KEEP_REF);
    if (ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Error feeding frame to CUDA filter graph.\n");
        return ret;
    }

    AVFrame *allocated_frame = av_frame_alloc();
    AVPacket *encoder_packet = av_packet_alloc();
    if (!allocated_frame || !encoder_packet) {
        av_frame_free(&allocated_frame);
        av_packet_free(&encoder_packet);
        return AVERROR(ENOMEM);
    }

    for (int i = 0; i < 3; i++) {

        while (1) {
            ret = av_buffersink_get_frame(global_sinks[i], allocated_frame);

            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
                break;
            } else if (ret < 0) {
                goto error_cleanup;                  
            }

            AVRational sink_tb = av_buffersink_get_time_base(global_sinks[i]);
            allocated_frame->pts = av_rescale_q(allocated_frame->pts, sink_tb, global_encoders[i]->time_base);
        
            int enc_ret = avcodec_send_frame(global_encoders[i], allocated_frame);
            if (enc_ret < 0) {
                av_log(NULL, AV_LOG_ERROR, "Failed to send frame to encoder at index %d\n", i);
                goto error_cleanup;
            }
            av_log(NULL, AV_LOG_INFO,
                  "Output %d: frame pts=%" PRId64
                  ", encoder time_base=%d/%d\n",
                  i,
                  allocated_frame->pts,
                  global_encoders[i]->time_base.num,
                  global_encoders[i]->time_base.den);

            while (1) {
                enc_ret = avcodec_receive_packet(global_encoders[i], encoder_packet);
                if (enc_ret == AVERROR(EAGAIN) || enc_ret == AVERROR_EOF) {
                    break;
                } else if (enc_ret < 0) {
                    av_log(NULL, AV_LOG_ERROR, "Error during hardware coding extraction.\n");
                    goto error_cleanup;
                }
                write_encoded_packet(i, encoder_packet, global_encoders[i]->time_base);
                av_packet_unref(encoder_packet);
            }

            av_frame_unref(allocated_frame);
        }
    }
    av_frame_free(&allocated_frame);
    av_packet_free(&encoder_packet);
    return 0;

error_cleanup:
    av_frame_free(&allocated_frame);
    av_packet_free(&encoder_packet);
    return ret;
}
