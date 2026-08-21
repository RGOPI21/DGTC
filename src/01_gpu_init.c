#include <stdio.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>

int main(int argc, char *argv[])
{
    /* 1) Asking for the CUDA protocol token */

    /* 2) check if the token is valid */

    /* 3) requesting a live hardware session using that token */

    /* 4) check if the live session succeeded */

    /* 5) Cleanup after closing the session */

    enum AVHWDeviceType type_name;
    type_name = av_hwdevice_find_type_by_name("cuda");

    if (type_name == AV_HWDEVICE_TYPE_NONE) {
        fprintf(stderr, "CUDA hardware device type not found.\n");
        return 1;
    }

    static AVBufferRef *hw_device_ctx = NULL;
    int response_status;

    if ((response_status = av_hwdevice_ctx_create(&hw_device_ctx, type_name, NULL, NULL, 0)) < 0) {
       fprintf(stderr, "Failed to create specified HW device.\n");
       return response_status;
    }

    printf("success.\n");
    av_buffer_unref(&hw_device_ctx);
    return 0;


}
