#include <string.h>
#include "face_common.h"

void im_face_img_convert_ivs(const im_vf_image_t *frame, IVSFrame *sframe)
{
    memset(sframe, 0, sizeof(*sframe));
    sframe->index = (int)frame->frame_id;
    sframe->data = frame->vaddr[0];
    sframe->height = frame->height;
    sframe->width = frame->width;
    sframe->timeStamp = frame->timestamp;
}

int im_face_select_max_box(const facecap_param_output_t *result,
                           const int *indices,
                           int count)
{
    int max_area = 0;
    int max_index = -1;

    if (result == NULL || indices == NULL) {
        return -1;
    }

    for (int k = 0; k < count; ++k) {
        int index = indices[k];
        const faceCap_face_info *face;
        int area;

        if (index < 0 || index >= result->count) {
            continue;
        }

        face = &result->face[index];
        area = (face->show_box.br.x - face->show_box.ul.x) *
               (face->show_box.br.y - face->show_box.ul.y);
        if (area > max_area) {
            max_area = area;
            max_index = index;
        }
    }

    return max_index;
}
