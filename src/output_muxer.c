#include "output_muxer.h"

HlsMuxerContext global_muxers[3] = { {NULL, NULL}, {NULL, NULL}, {NULL,NULL} }; 

int generate_master_manifest(const char *base_directory, const HlsMuxerContext *ctx_array, const int64_t *bitrates, const char **stream_names)
{
    
    char master_path[1024];
    snprintf(master_path, sizeof(master_path), "%s/master.m3u8", base_directory);
    
    FILE *file_handle = fopen(master_path, "w");
    if (!file_handle) {
        av_log(NULL, AV_LOG_ERROR, "Couldn't generate central master manifest mapping file.\n");
        return AVERROR(EIO);
    }

    fprintf(file_handle, "#EXTM3U\n");
    fprintf(file_handle, "#EXT-X-VERSION:3\n\n");

    for (int i = 0; i < 3; i++) {
        AVStream *st = ctx_array[i].video_stream;

        int width  = st->codecpar->width;
        int height = st->codecpar->height;

        int64_t bitrate = bitrates[i];
        const char *name = stream_names[i];

        const char *codec_profile_string = "avc1.64002a";

        if (st->codecpar->profile == AV_PROFILE_H264_MAIN) {
            codec_profile_string = "avc1.4d401f";
        } else if (st->codecpar->profile == AV_PROFILE_H264_BASELINE) {
            codec_profile_string = "avc1.42e01f";
        }

        fprintf(file_handle, "#EXT-X-STREAM-INF:BANDWIDTH=%" PRId64 ",RESOLUTION=%dx%d,CODECS=\"%s\"\n",
                bitrate, width, height, codec_profile_string);
        fprintf(file_handle, "%s.m3u8\n\n", name);
    }

    fclose(file_handle);
    return 0;
}

int init_hls_muxers(const char *base_directory, AVCodecContext *encoder_ctxs[])
{
    int ret;

    const char *stream_names[3] = {"stream_1080p", "stream_720p", "stream_480p"};
    
    for (int i = 0; i < 3; i++) {
        char playlist_path[1024];
        char segment_path[1024];

        snprintf(playlist_path, sizeof(playlist_path), "%s/%s.m3u8", base_directory, stream_names[i]);
        snprintf(segment_path, sizeof(segment_path), "%s/%s_%%03d.ts", base_directory, stream_names[i]);

        ret = avformat_alloc_output_context2(&global_muxers[i].format_context, NULL, "hls", playlist_path);
        if (ret < 0 || !global_muxers[i].format_context) {
            av_log(NULL, AV_LOG_ERROR, "Cannot allocate HLS context for index %d", i);
            goto error_cleanup;
        }

        AVFormatContext *oc = global_muxers[i].format_context;
        
        global_muxers[i].video_stream = avformat_new_stream(oc, NULL);
        if (!global_muxers[i].video_stream) {
            av_log(NULL, AV_LOG_ERROR, "Failed to allocate output stream track for index %d\n", i);
            ret = AVERROR(ENOMEM);
            goto error_cleanup;
        }

        ret = avcodec_parameters_from_context(global_muxers[i].video_stream->codecpar, encoder_ctxs[i]);
        if (ret < 0) {
            av_log(NULL, AV_LOG_ERROR, "Failed to copy encoder parameters to stream context at index %d", i);
            goto error_cleanup;
        }

        AVDictionary *options = NULL;

        av_dict_set(&options, "hls_time", "2", 0);
        av_dict_set(&options, "hls_segment_filename", segment_path, 0);
        av_dict_set(&options, "hls_playlist_type", "vod", 0);   
    
        if (!(oc->oformat->flags & AVFMT_NOFILE)) {
            ret = avio_open(&oc->pb, playlist_path, AVIO_FLAG_WRITE);
            if (ret < 0) {
                av_log(NULL, AV_LOG_ERROR, "Could not open target output playlist file %s.\n", playlist_path);
                av_dict_free(&options);
                goto error_cleanup;
            }
        }

        ret = avformat_write_header(oc, &options);
        av_dict_free(&options);
        if (ret < 0) {
            av_log(NULL, AV_LOG_ERROR, "Error occured when writing initial HLS stream header for %s\n", stream_names[i]);
            goto error_cleanup;
        }

        av_log(NULL, AV_LOG_INFO, "HLS Muxer lane intialized successfully for: %s\n", playlist_path);
    }

    int64_t target_bitrates[3];
    for (int i = 0; i < 3; i++) {
        target_bitrates[i] = encoder_ctxs[i]->bit_rate;
    }

    ret = generate_master_manifest(base_directory, global_muxers, target_bitrates, stream_names);
    if (ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to write global master manifest index.\n");
        goto error_cleanup;
    }

    av_log(NULL, AV_LOG_INFO, "Global Master index menu file created successfully!\n");
    return 0;

error_cleanup:
    close_hls_muxers();
    return ret;
}

void close_hls_muxers(void)
{
    for (int i = 0; i < 3; i++) {
        AVFormatContext *oc = global_muxers[i].format_context;
        if (oc) {
            av_write_trailer(oc);
        
            if (oc->pb && !(oc->oformat->flags & AVFMT_NOFILE)) {
                avio_closep(&oc->pb);
            }
            avformat_free_context(oc);
            global_muxers[i].format_context = NULL;
            global_muxers[i].video_stream = NULL;
        }
    }
}

static int64_t last_dts[3] = { AV_NOPTS_VALUE, AV_NOPTS_VALUE, AV_NOPTS_VALUE };

int write_encoded_packet(int stream_index, AVPacket *packet, AVRational encoder_timebase)
{
    HlsMuxerContext *mux = &global_muxers[stream_index];

    if (!mux->format_context || !mux->video_stream) {
        return AVERROR(EINVAL);
    }

    if (packet->duration <= 0) {
        packet->duration = 1;   // 1 frame in encoder_timebase (1/25)
    }

    av_packet_rescale_ts(packet, encoder_timebase, mux->video_stream->time_base);
    packet->stream_index = mux->video_stream->index;

    if (packet->dts != AV_NOPTS_VALUE && last_dts[stream_index] != AV_NOPTS_VALUE && 
            packet->dts <= last_dts[stream_index]) {
        return 0;
    }

    int64_t current_dts = packet->dts;

    int ret = av_interleaved_write_frame(mux->format_context, packet);
    if (ret < 0) {
        av_log(NULL, AV_LOG_ERROR, "Failed to write encoded frames to HLS stream %d\n", stream_index);
        return ret;
    }

    if (current_dts != AV_NOPTS_VALUE) {
        last_dts[stream_index] = current_dts;
    }

    return 0;
}


