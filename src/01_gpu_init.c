#include <stdio.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>

AVBufferRef* init_cuda_hardware_context(void)
{
    enum AVHWDeviceType type_name;
    type_name = av_hwdevice_find_type_by_name("cuda");

    if (type_name == AV_HWDEVICE_TYPE_NONE) {
        fprintf(stderr, "CUDA hardware device type not found.\n");
        return NULL;
    }

    static AVBufferRef *hw_device_ctx = NULL;
    int response_status;

    response_status = av_hwdevice_ctx_create(&hw_device_ctx, type_name, NULL, NULL, 0);
    if (response_status < 0) {
        fprintf(stderr, "Failed to create specified HW device.\n");
        return NULL ;
    }

    printf("CUDA hardware context intialized successfully.\n");

    return hw_device_ctx;
}
