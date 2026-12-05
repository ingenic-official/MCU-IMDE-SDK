/*
 * 多目标检测
 * reserved：代表预留参数，目前未实现其功能；
 * 参数具体含义详见参数注释
 * 基本功能：
 *   降低误检：降低检测灵敏度sense
 *   提升正检：增大检测灵敏度sense
 *   移动目标侦测：开启：enable_move置true 输出所有移动目标的结果，可设置move_sense改变灵敏度，设置move_min_h和move_min_w过滤小目标
 *               关闭：enable_move置false
 *   移动多目标目标类侦测：开启：open_move_filter置true, 只输出移动多目标结果，可设置move_sense改变灵敏度，设置move_min_h和move_min_w过滤小目标
 *                  关闭： open_move_filter置false
 *   指定人或车移动目标类过滤：开启：open_move_filter置true, 设置move_ids_size和move_ids指定动检类型个数和class_id号，例人(class_id=0)动检车全检：move_ids_size=1; move_ids[0]=0; move_ids_size置0，或者不设置默认为多目标都做动检；
 *                       关闭： open_move_filter置false
 *   周界功能：开启：enable_perm置true 只输出指定区域内目标信息，周界各个顶点信息IVSPoint *p，不能有线交叉，各点形成的多边形须为凸多边形，定点数量pcnt小于等于8， 最多可设置4个不同的周界
 *           关闭：enable_perm置false
 *           0.3:检测目标类框在周界内的区域面积占检测目标类框的面积>0.3时，才判断在周界内。
 *   跳帧检测：设置skip_num，每隔skip_num帧检测一次
 *   跟踪：开启：switch_track置true，会输出跟踪ID号track_id，相同ID视为同一个目标，第一帧track_id为-1，不可用
 *        关闭：switch_track置false，track_id为-1
 *   跟踪移动过滤：开启：track_move_filter置true，设置track_move_iou，当同一目标移动iou大于track_move_iou时，此track_id目标输出; 设置track_move_ids_size和track_move_ids指定动检类型个数和class_id号，例人(class_id=0)动检车全检：track_move_ids_size=1; track_move_ids[0]=0; track_move_ids_size置0，或者不设置默认为多目标都做动检
 *                关闭：track_move_filter置false
 *   检测功能：开启：switch_stop_det置false，开启检测功能，多目标结果正常输出，可通过fast_update_params快速设置更新switch_stop_det值
 *           关闭：switch_stop_det置true，关闭不输出多目标结果
 *   快启减少加载模型时间方法：1.用buff地址形式加载模型，提前把模型读好，传模型地址；
 *                         2.把check_model置false；
 *   热图功能：开启：hotmap置true; hot_w hot_h热图的宽和高; 返回:hotmap_data(目标类为人数据值为1，目标类为车数据值为2，优先级为人>车)和hotmap_size(热图大小);
 *           关闭：hotmap置false;
 *   周界入侵功能: 周界共2种（区域：多边形和矩形, 线）。
 *              开启：switch_track置true和enable_perm置true。
 *              关闭：enable_perm置 false.
 *              目标周界信息作为检测结果属性输出。具体属性内容详见doc/ivs_inf_multiobjectDet/Introduction.pdf第3小节。
 *   line功能: multiobjectdet_perm_t输入结构体中的mod：0代表多边形周界，1代表矩形周界，2代表线段
 *            perimeter_info输出结构体：
 *                perimeter：检测框是否在周界内 -1：不确定，1：在周界内，0：不在周界内
 *                rectangle：检测框是否在周界内 -1：不确定
 *                line：检测框与线段的判断 0：不确定，1：顺时针方向 -1：逆时针方法
 *            顺时针与逆时针的判断规则：以设定线段的第一个点为圆心来判定.
 *            具体的的进出判断规则可根据顺时针与逆时针的方向来定义。
 *   移动宫格功能：打开enable_move_grid时移动宫格功能打开，需配置param.det_w和param.det_h；
 *   徘徊功能: 开启：linger_switch置true;
 *           关闭：linger_switch置false;
 *           功能: 该功能针对的目标有人宠包裹.
 *                1.进入画面 >linger_time 后被看作徘徊目标,才会输出, linger_time = 0, 默认是1000帧, linger_time 可自由设置.
 *                2.可结合区域，输出区域内的徘徊目标.区域设定即为上述周界设置,需同时开启周界功能，设置对应的区域.开启：enable_perm置true,周界顶点参考周界设置.
 *   虚拟围栏:开启：virrail_switch置true;
 *           关闭：virrail_switch置false;
 *           功能: 此功能开启后，可任意设置区域（周界），该功能针对的目标有人车宠包裹，算法输出 从此区域中离开的目标,离开后不关注、不输出.
 *   保存检测nv12图片: 开启：enable_det_data置true；
 *                     关闭：enable_det_data置false；
 *                     功能：如果开启，算法有检测目标时，输出检测nv12图放于det_data中；
 *   isperson：设置判断周期observation_period和有效个数active_count，默认为5和2，即连续5帧内有2帧结果isperson为true；
 */

#ifndef __IVS_INF_MULTIOBJECTDET_H__
#define __IVS_INF_MULTIOBJECTDET_H__

#ifdef __cplusplus
#if __cplusplus
extern "C"
{
#endif
#endif /* __cplusplus */
#include <stddef.h>
#include "ivs_common.h"

#define MULTIOBJECTDET_VERSION_NUM 0x01000001 /* v1.0.1: combined three-network MGK and G32S10 Uranus runtime. */
#define NUM_OF_MULTIOBJECTS 16 /* Public output capacity; max_multiobject_box is 1..2*NUM_OF_MULTIOBJECTS (32). */
#define NUM_OF_MOVE 100
#define IVS_MULTIOBJECTDET_PERM_MAX_ROI  8
// #define MOVE_IDS_SIZE 10
#define IVS_MULTIOBJECTDET_COUNT_MAX_NUM 8
#define IVS_INTROUDE_ROI_COUNT_MAX_NUM 16
#define MAX_CLASSES 20
#define MAX_DET_NUM 512

    uint32_t multiobjectdet_get_version_info(void);

    typedef struct{
    IVSPoint det_rects[MAX_DET_NUM];/**< 检测出移动区域的宫格坐标 */
    int area[MAX_DET_NUM];/**< 移动区域的area */
    }move_g;

    typedef struct {
        int perimeter; /** < 0, 1, 2, 3; 0：在周界内，2：不在周界内, 3: in 4:out > */
        int rectangle; /** < reserved > */
        int line; /** < 0, 1, 2; 0：不确定，1：顺时针方向 2：逆时针方法> */
    }perimeter_info;

    typedef struct {
        IVSRect box; /** < reserved >*/
        IVSRect show_box; /** < 多目标检测坐标 >*/
        int class_id; /**< 0:person, 1:car, 2:bus, 3:truck, 4:bike, 5:ebike, 6:vehiclelight, 7:cat, 8:dog, 9:parcel, 10:face, 11: vehicle, 12:cycle >*/
        int track_id; /** < 跟踪ID，track_id相同即视为同一个目标  >*/
        int perm_num;  /**<周界个数 passline>*/
        float confidence; /** < 多目标检测结果的置信度越高被预测成多目标的可能性越大 >*/
        int64_t intrude;/**入侵周界的信息**/
        int line_state;/**<越线的状态：-1：顺时针越线，0：无越线；1：逆时针越线>**/
        int64_t intrude_state; /**<区域入侵的状态：4种，在区域外0，进区域1，在区域里2，出区域3>*/

        //bool is_linger;/*is or not linger*/
        int linger_info;/**<徘徊/逗留-周界-的信息>*/

        int virrail_info;/**< 虚拟围栏-周界-的信息>*/
        bool is_move; /*< 检测目标是否移动, 需打开enable_move>*/
        bool is_move_obj; /*< reserved 检测目标是否移动, 需打开switch_track>*/
        bool is_multiobject; /**判断observation_period周期内是否有目标 , 需打开switch_track */

        int bind_id; //人头与人形绑定机制

    }multiobject_info;

typedef struct {
        int mod;  //0:perimeter多边形 1:rectangle矩形 2:line线
        IVSPoint *p;    /** < mod=0, 周界各个顶点信息，不能有线交叉，各点形成的多边形须为凸多边形; mod=2, line >*/
        int pcnt;      /** <  mod=0 周界顶点数量，最多8个点; mod=2,pcnt=2 >*/
        IVSRect r;  /** < reserved mod=1, ul,br >*/
        int detdist; /** < reserved >*/
        uint64_t alarm_last_time;    /** < reserved >*/
    }multiobjectdet_perm_t;

    typedef struct {
        int width; /**< width >*/
        int height; /**< height >*/
        const uint8_t *data; /*数据*/
    }data_info;
    /*
     * 多目标检测输入结构体
     >*/
    typedef struct {
        bool ptime; /** < 是否打印检测时间 */
        unsigned int max_multiobject_box; /** < 原始检测框上限，取值 1..2*NUM_OF_MULTIOBJECTS（32）；超出范围初始化失败 >*/
        int nmem_size; /**< reserved >*/
        const char* model_path[2]; /** < 合并MGK路径或地址；顺序为reid,person,gesture，model_size为0时model_path[0]是文件路径，大于0时model_path[0/1]分别是虚拟/物理地址 >*/
        const char* person_reid_model_path; /**< 旧版独立ReID模型路径，已弃用；合并MGK模式应为NULL，字段位置保持不变 >*/
        const char* model_type; /**< 对应personvehiclepetDet-2.4M.mgk模型，当personvehiclepetDet-2.4M.mgk改名字时，model_type不变; 自研算法：类别需小于等于16类，设置param.model_type = "self-developed-det"; param.model_path = "./model/yourname.mgk";注意param.model_path不要和我们的重名>*/
        size_t model_size; /**< 多目标检测模型大小；大于0选择内存模式，为0选择文件模式 >*/
        bool check_model; /**< 检查模型MD5值，测试时打开，快启类上板可关闭，减少加载模型时间 >*/
        int model_mod; /**< reserved >*/

        float sense[MAX_CLASSES]; /** < 检测灵敏度 0~8 suggested value:3 0:最不灵敏，误检率最低，正检会下降 8:最灵敏，正检率最高，误检相应增加 sense[class_id],如想设置猫(class_id为7)的sense，sense[7] = 3; >*/
        int detdist; /** < 0:det_size=640 1:det_size=800 >*/
        int det_size; /** < 当detdist=-1时生效，可任意设置检测输入分辨率最大边大小，注意：1.det_size赋值时要是32的倍数，若不是算法里自动改为32倍数的数；2.算法流分辨率最大值要 >=det_size，不然图片会按最大边等比放大到det_size，导致图片失真影响检测效果 >*/

        //move
        bool enable_move; /** < 取值true/false; true: 开启移动侦测，输出移动目标区域坐标 false: 关闭移动侦测，不输出移动目标区域坐标 default: false >*/
        bool open_move_filter; /** < 取值true/false; true: 只输出移动多目标目标区域坐标 false: 输出全部移动和不移动多目标目标 default: false >*/
        int move_det_size;  /** < 移动侦测输入分辨率最大边大小 >*/
        int move_sense; /** < 移动侦测的灵敏度，与目标大小远近无关，范围为0-4，0:最不灵敏，对移动目标位置变化小的不敏感 4:最灵敏，对移动目标最敏感 default 2 >*/
        int move_min_h; /** < 移动侦测物体的最小高度，default 20 >*/
        int move_min_w; /** < 移动侦测物体的最小宽度，default 20 >*/
        int move_sldwin_size; /** < 移动侦测save count，2~4, default 4 >*/
        int move_ids_size;  /** < 类型个数 >*/
        int move_ids[MAX_CLASSES];  /** < 指定类型个数和class_id号 >*/
        int sensor_size; /**<sensor size>*/
        bool enable_move_grid; /** < 移动宫格 >*/
        int det_w; /**< 移动宫格最小单元宽度 */
        int det_h; /**< 移动宫格最小单元高度 */

        //周界功能
        bool enable_perm; /**< 取值true/false; true: 开启周界功能，只输出指定区域内多目标框 false: 关闭周界功能，输出所有多目标框 default: false >*/
        multiobjectdet_perm_t perms[IVS_MULTIOBJECTDET_PERM_MAX_ROI]; /** < 周界信息 >*/
        int permcnt; /** <  设定周界的数量，最多4个 >*/

        int skip_num; /** < 跳帧数目，隔帧检测，每隔skip_num帧检测一次 >*/
        unsigned int delay; /** < reserved >*/
        IVSPhyFrameInfo frameInfo; /** < 帧信息，详见ivs_common.h >*/
        bool rot90; /** < reserved >*/

        //track
        bool switch_track; /** < 取值true/false; true: 开启跟踪，track_id 会输出跟踪ID号，相同ID视为同一个目标 false: 关闭跟踪，track_id=-1 不可用 >*/
        int track_lifecycle; /** < 跟踪生命周期，已跟踪目标(已存在的track_id)在lifecycle内没有检测到则不再继续跟踪，以帧为单位，默认值为30 >*/
        int track_hist_count; /**< 每个track_id的历史框个数, 默认值为5 >*/
        bool track_move_filter; /** < 取值true/false; 方法iou，true:只输出移动多目标目标区域坐标； false: 输出全部移动和不移动多目标目标 default: false >*/
        float track_move_iou; /** < track_move_filter为true时生效，iou阈值 default: 0.8 >*/
        int track_move_ids_size;  /** < 类型个数 >*/
        int track_move_ids[MAX_CLASSES];  /** < 指定类型个数和class_id号 >*/

        bool switch_stop_det; /** < 取值true/false; true: 关闭检测，输出多目标检测结果，false: 开启检测，不输出多目标检测结果 >*/
        bool fast_update_params; /* 快速设置更新switch_stop_det参数，不构造初始化，不释放已开辟资源 >*/
        bool is_feedback_motor_status; /**< 电机是否回馈信息*/
        bool is_motor_stop;  /**< is_feedback_motor_status=1 电机的停止状态*/
        bool switch_move_reset; /** move reset: fast_update_params==true enable_move flase->true **/

        bool hotmap;/**是否开启热图, true:开启, false:关闭*/
        int hot_w;/**热图的宽*/
        int hot_h;/**热图的高*/

        //徘徊逗留
        bool linger_switch; /**< 是否开启徘徊统计,如果开启，一个id只统计一次进入或离开 否则统计多次*/
        int linger_time;  /**<  徘徊逗留判定时间： 单位（帧），默认为1000帧(大约1分钟左右)，如果目标在画面中停留时间超过n帧，认定为徘徊人员，徘徊人数会增加*/

        //虚拟围栏
        bool virrail_switch; /** < 是否开启虚拟围栏, 如果开启, 算法结果只输出从围栏离开的目标信息>*/
        bool multiprocess_lock; /**< reserved */

        //save det data
        bool enable_det_data; /** < 是否输出检测nv12图片，如果开启，算法有检测目标时，输出检测nv12图于det_data中> **/

        //isperson
        int observation_period;  /**设置判断周期observation_period和有效个数active_count，默认为5和2，即连续5帧内有2帧结果isperson为true */
        int active_count;  /**设置判断周期observation_period和有效个数active_count，默认为5和2，即连续5帧内有2帧结果isperson为true */

        int box[4];  //手势抠图
        int tx; /** < 跟踪补偿量: tx>0 表示将历史track在图像中向右平移tx像素 >*/
        int ty; /** < 跟踪补偿量: ty>0 表示将历史track在图像中向下平移ty像素 >*/
        int target_p_track_id; /** < 电机当前跟踪的p_track_id，<=0表示当前无电机跟踪目标 >*/
        int reid_target_topk; /** < ReID推理人数上限，>0局部TopN（无目标时取扩大人头框面积TopN），<=0恢复全量ReID；业务层默认3 >*/
        const char* person_reid_model_paddr; /**< 旧版独立ReID模型物理地址，已弃用；合并MGK模式应为NULL >*/
        size_t person_reid_model_size; /**< 旧版独立ReID模型大小，已弃用；合并MGK模式应为0 >*/

    }multiobjectdet_param_input_t;

    typedef struct{
        int box[4];
        int class_id;
    }gesture_input_box;
    
    typedef struct{
        multiobject_info head;
        multiobject_info person;
	    int p_track_id;      // 私有 track_id，用于跟踪
	    IVSRect track_box;   // 跟踪框
        int head_count;
        int person_count;
    }headperson_info;

    /*
     * 多目标检测输出结构体
     */
    typedef struct {
        int count; /** < 检测多目标的个数，小于等于max_multiobject_box >*/
        int count_move; /** < 识别出移动目标的个数 >*/
        IVSRect move_rects[NUM_OF_MOVE]; /** < 识别出移动目标区域坐标 >*/
        multiobject_info multiobject[NUM_OF_MULTIOBJECTS]; /** < 多目标信息 >*/
        headperson_info headperson[NUM_OF_MULTIOBJECTS];
        int headperson_count; /** < headperson[] 中有效条目的个数 >*/
        int64_t timeStamp; /** < 时间戳 >*/
        uint8_t *hotmap_data;/**热图数据*/
        int hotmap_size;/**热图尺寸*/
        int linger_count; /**< 累计 所有周界的总徘徊人数 */
        int remove_virrail_count; /**< 累计离开虚拟围栏的人数 */
        bool is_skip;
        data_info det_data;
        bool isperson; /**判断observation_period周期内是否有人形 */
        move_g g_res; /**< 检测出移动区域的宫格信息 */
        int detcount; /**< 检测出移动区域的宫格数量 */
        int sensor_index; /**< sensor index */

    }multiobjectdet_param_output_t;

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif /* __cplusplus */
#endif /* __IVS_INF_MULTIOBJECTDET_H__ */
