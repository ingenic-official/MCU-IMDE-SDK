#include "im_vf_example.h"

#include "im_include_bin.h"
#include "im_log.h"
#include "im_vf_graph.h"

IM_INCBIN(example_input,
          "../components/imvf/examples/resource/input_640x480_raw10.bin");

/* Match these fields and plane addresses to the embedded sample above. */
static const im_vf_image_t s_input_image = {
    .width = 640U,
    .height = 480U,
    .format = IM_VF_FMT_RAW10,
    .stride = {1280U, 0U, 0U},
    .vaddr = {(void *)example_inputData, NULL, NULL},
};

static int example_im_vf_external_input_retain(im_vf_frame_t *frame);
static int example_im_vf_external_input_release(im_vf_frame_t *frame);
static int example_im_vf_external_input_frame_cb(const im_vf_frame_t *frame,
                                                void *user_data);

static const im_vf_frame_owner_ops_t s_input_owner_ops = {
    .retain = example_im_vf_external_input_retain,
    .release = example_im_vf_external_input_release,
};

/* Preserve the handle if destroy fails, so the next invocation can retry. */
static im_vf_graph_t *s_graph;

int example_im_vf_external_input_start(void)
{
    static const im_vf_graph_cfg_t cfg = {
        .stream_count = 1U,
        .streams = {{.stream_id = 0U, .camera = {.enable = false}}},
        .display_count = 0U,
    };
    im_vf_frame_t frame;
    int cleanup_ret;
    int ret;

    if (s_graph != NULL) {
        ret = im_vf_graph_destroy(&s_graph);
        if (ret != IM_VF_OK) {
            return ret;
        }
    }

    im_vf_frame_init(&frame);
    frame.image = s_input_image;
    frame.image.frame_id = 1U;
    frame.image.data_size = example_inputSize;
    frame.stream_id = cfg.streams[0].stream_id;
    frame.camera_id = IM_VF_CAMERA_NONE;
    frame.frame_type = IM_VF_FRAME_INPUT;
    frame.owner_ops = &s_input_owner_ops;

    /* IMVF permits an unspecified byte count; an embedded input must not be empty. */
    if (frame.image.data_size == 0U) {
        ret = IM_VF_ERR_INVALID_ARG;
        IM_LOGE("example_im_vf_external_input: empty input sample ret=%d", ret);
        goto release_frame;
    }

    ret = im_vf_graph_create(&s_graph);
    if (ret != IM_VF_OK) {
        goto release_frame;
    }
    ret = im_vf_graph_init(s_graph, &cfg);
    if (ret != IM_VF_OK) {
        goto destroy_graph;
    }
    ret = im_vf_subscribe(s_graph, &(im_vf_subscribe_cfg_t) {
        .name = "external_input",
        .stream_id = frame.stream_id,
        .frame_type = IM_VF_FRAME_INPUT,
        .delivery = IM_VF_DELIVERY_REF_SHORT,
        .frame_cb = example_im_vf_external_input_frame_cb,
    }, NULL);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_external_input: subscribe failed ret=%d", ret);
        goto destroy_graph;
    }
    ret = im_vf_graph_start(s_graph);
    if (ret != IM_VF_OK) {
        goto destroy_graph;
    }

    /* No processing or display branch retains this read-only sample after submit. */
    ret = im_vf_graph_submit_frame(s_graph, &frame);
    if (ret != IM_VF_OK) {
        IM_LOGE("example_im_vf_external_input: submit failed fmt=%s(%d) "
                "size=%ux%u stride=%u/%u/%u bytes=%u ret=%d",
                im_vf_format_name(frame.image.format), frame.image.format,
                (unsigned int)frame.image.width, (unsigned int)frame.image.height,
                (unsigned int)frame.image.stride[0], (unsigned int)frame.image.stride[1],
                (unsigned int)frame.image.stride[2], (unsigned int)frame.image.data_size, ret);
    }

destroy_graph:
    cleanup_ret = im_vf_graph_destroy(&s_graph);
    if (ret == IM_VF_OK) {
        ret = cleanup_ret;
    }
release_frame:
    im_vf_frame_release(&frame);
    return ret;
}

/* REF_SHORT delivery is synchronous here; no other task accesses the refcount. */
static int example_im_vf_external_input_retain(im_vf_frame_t *frame)
{
    ++frame->ref_cnt;
    return IM_VF_OK;
}

static int example_im_vf_external_input_release(im_vf_frame_t *frame)
{
    --frame->ref_cnt;
    return IM_VF_OK;
}

static int example_im_vf_external_input_frame_cb(const im_vf_frame_t *frame,
                                                void *user_data)
{
    (void)user_data;
    IM_LOGI("example_im_vf_external_input: received stream=%u id=%lu "
            "%ux%u fmt=%s stride=%u/%u/%u bytes=%u plane=%p/%p/%p",
            (unsigned int)frame->stream_id, (unsigned long)frame->image.frame_id,
            (unsigned int)frame->image.width, (unsigned int)frame->image.height,
            im_vf_format_name(frame->image.format), (unsigned int)frame->image.stride[0],
            (unsigned int)frame->image.stride[1], (unsigned int)frame->image.stride[2],
            (unsigned int)frame->image.data_size, frame->image.vaddr[0],
            frame->image.vaddr[1], frame->image.vaddr[2]);
    return IM_VF_OK;
}
