/*
 * JPEG info component example application entry.
 */

#include "im_log.h"
#include "jpeg_info_example_board.h"

extern int jpeg_info_proto_example(void);
extern int pic_store_example(void);

int main(void)
{
    if (jpeg_info_example_sd_init() != IM_OK) {
        IM_LOGE("jpeg_info example: SD card init failed");
    }

    jpeg_info_proto_example();
    return 0;
}
