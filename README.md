# DGTC: GPU-Accelerated Multi-Rendition Video Transcoding Pipeline

A C-based video transcoding and adaptive HLS packaging pipeline built on **FFmpeg (`libavcodec`, `libavformat`, `libavfilter`, `libavutil`)** and **NVIDIA CUDA / NVENC**, designed to decode, scale, encode, and segment video streams on the GPU without host-memory roundtrips.

## Architecture & Pipeline Flow

1. **Hardware Decode (`h264_cuvid`)**: Initializes a CUDA device context (`AVHWDeviceContext`) and decodes incoming H.264 frames directly into GPU surface memory (`AV_PIX_FMT_CUDA`).
2. **Parallel GPU Filter Graph (`libavfilter` + `scale_cuda`)**: Splits decoded CUDA frames into three parallel branches (`1920x1080`, `1280x720`, `854x480`) using `split` and `scale_cuda`, attaching `AVHWFramesContext` via `av_buffersrc_parameters_set()` prior to filter initialization.
3. **Hardware Encode (`h264_nvenc`)**: Encodes each rendition in parallel on NVENC with `max_b_frames = 0` and aligned keyframe intervals (`gop_size` / `keyint_min` and `forced-idr`) to support predictable HLS segmentation.
4. **HLS Muxing (`libavformat`)**: Muxes each rendition into 2-second VOD `.ts` segments and variant playlists (`stream_1080p.m3u8`, `stream_720p.m3u8`, `stream_480p.m3u8`), generating a unified `master.m3u8` adaptive manifest.

## Key Engineering Details

- **Zero-Copy / CUDA Frame Context Handling**: Allocates and configures `AVHWFramesContext` (`AV_PIX_FMT_CUDA` / `NV12`) for `buffersrc` and downstream sinks/encoders so frames stay on the GPU across decode, scale, and encode.
- **Timestamp & Monotonic DTS Enforcement**: Rescales encoder timestamps to muxer time bases, assigns fallback packet durations, and tracks per-stream `last_dts` to prevent non-monotonic DTS muxer errors.
- **Consistent HLS Segment Boundaries**: Aligns encoder GOP cadence (`60` frames at `30 fps` for ~2-second segments) and IDR keyframe insertion so segment splits land cleanly on keyframes (`#EXT-X-TARGETDURATION:2`).

## Project Structure

- `main.c`: Pipeline orchestration, filter graph definition, encoder/muxer lifecycle, and cleanup
- `media_pipeline.c`: CUDA device setup, `h264_cuvid` decoding, and parallel `scale_cuda` filter graph execution
- `hw_encoder.c`: `h264_nvenc` context initialization, frame rate/GOP configuration, and hardware frame pool binding
- `output_muxer.c`: HLS muxer initialization, `master.m3u8` generation, packet rescaling, and monotonic DTS tracking

## Build & Run

### Prerequisites
- Linux with an NVIDIA GPU supporting NVDEC/NVENC and CUDA drivers
- FFmpeg development libraries (`libavcodec`, `libavformat`, `libavfilter`, `libavutil`)
- `make` and a C compiler (`gcc`)

### Build
```bash
make clean && make
```

### Run
```bash
./video_transcoder <path_to_input_video.mp4>
```
Outputs are written to `output_directory/`:
- `master.m3u8`
- `stream_1080p.m3u8` & `stream_1080p_XXX.ts`
- `stream_720p.m3u8` & `stream_720p_XXX.ts`
- `stream_480.m3u8` & `stream_480p_XXX.ts`

### Verification
Inspect playlist structure, segment durations, and keyframe placement with `ffprobe`:
```bash
head -n 25 output_directory/stream_1080p.m3u8
ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1 output_directory/stream_1080p_001.ts
ffprobe -v error -select_streams v:0 -skip_frame nokey -show_entries frame=pts_time,pict_type -of csv=p=0 output_directory/stream_1080p_001.ts
```
