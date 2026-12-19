/* Shared dashboard lifecycle, instruments, overlays and card navigation. */
#ifndef CARMW_GENERAL_CLUSTER_H
#define CARMW_GENERAL_CLUSTER_H
#include "ui/PageModel/page_model.h"
#include "ui/PageModel/page_short_term.h"
#include "ui/PageModel/page_eco.h"
#include "ui/PageModel/page_tire.h"
#include "ui/PageModel/page_connect.h"
#include "ui/PageModel/page_instant_fuel.h"
#include "ui/ComControl/ui_clock.h"
#include "ui/ComControl/ui_cruise.h"
#include "ui/ComControl/ui_gear.h"
#include "ui/ComControl/ui_mileage.h"
#include "ui/ComControl/ui_outside_temp.h"
#include "ui/ComControl/ui_small_door.h"
#include "ui/ComControl/ui_turn_signal.h"
#include "ui/overlays/ov_cruise.h"
#include "ui/overlays/ov_door.h"
#include "ui/overlays/ov_radar.h"
#include "ui/overlays/ov_tips.h"
#include "ui/overlays/ov_tire.h"
#include "ui/ui_app.h"
#include "ui/ui_common.h"
#include "ui/ui_session.h"
#include "ui/ui_theme.h"
#include "ui/widgets/ui_dial.h"

#define W(name) UI_IMG("WarnIcon/" name ".png")
#define G(name) UI_IMG("General12/" name ".png")
#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* 位号与设置一致。轮播顺序由各主题的 cards[] 决定，导航场景由主题绘制。 */
typedef enum {
    CARD_NAV        = CAR_CARD_NAV,
    CARD_TIRE       = CAR_CARD_TIRE,
    CARD_SHORT_TERM = CAR_CARD_SHORT_TERM,
    CARD_INSTANT    = CAR_CARD_FUEL,
    CARD_ECO        = CAR_CARD_ECO,
    CARD_CONNECT    = CAR_CARD_CONNECT,
    CARD_COUNT      = CAR_CARD_BIT_COUNT,
    CARD_NONE       = CARD_COUNT
} cluster_card_t;

typedef struct {
    uint8_t code, alias, size;
    int16_t x, y, projection_x, projection_y;
    const char *image;
} cluster_lamp_position_t;

typedef struct general_cluster general_cluster_t;

/* General12 / 13 共用的横条仪表和投屏布局。其他主题在 create_face 内创建挡位和里程。 */
typedef struct {
    lv_point_t gear, four_low, overspeed, projection_cruise, projection_four_low;
    bool clock_in_projection;
} cluster_panel_t;

typedef struct {
    const cluster_panel_t *panel;
    const cluster_lamp_position_t *lamps;
    size_t lamp_count;
    const cluster_card_t *cards;
    size_t card_count;
    lv_point_t card, clock, temperature, left_turn, right_turn, small_door, cruise;
    const lv_font_t *info_font;
    bool geely_cruise;
    bool require_units_frame; // 仅收到有效单位帧后才启用英制
    uint32_t fallback_color; // 0 表示颜色帧无效时保留上次颜色
    void (*create_face)(general_cluster_t *);
    /* 导航可在 create_face 按层级预建，也可在首次选中时按需创建。 */
    lv_obj_t *(*create_nav)(general_cluster_t *, lv_obj_t *parent);
    void (*apply_nav)(general_cluster_t *, const car_state_t *);
    void (*apply_color)(general_cluster_t *, lv_color_t);
    void (*apply_face)(general_cluster_t *, const car_state_t *, bool mile);
    void (*sweep)(void *, int32_t); // 扫针进度 0..2000
    void (*destroy_face)(general_cluster_t *); // 对象树删除后释放主题持有的资源
    void (*side_key)(general_cluster_t *, int direction);
} cluster_layout_t;

struct general_cluster {
    ui_node_t base;// 基础节点，用于布局和事件处理
    const cluster_layout_t *layout;// 布局信息
    ui_lamp_t *lamps;//灯组
    lv_obj_t *normal, *projection, *mode_bg, *mode_label;// 模式显示
    lv_obj_t *tints[3];// 颜色调整
    lv_obj_t *water_clip, *fuel_clip, *water_icon, *fuel_icon, *overspeed, *four_low;// 水位、燃油、超速、4L
    lv_obj_t *proj_bg[2], *proj_speed, *proj_unit, *proj_rpm, *proj_gear;// 投影显示
    lv_obj_t *card_stack; // 可选裁剪层，保留卡片自身的相对坐标
    lv_obj_t *cards[CARD_COUNT];// 卡片显示，未创建的槽为 NULL
    uint32_t mask, color;// 卡片位图和当前颜色
    cluster_card_t selected;// 选中的卡片
    const char *mode_image;// 模式图片
    bool projecting, blocked;// 是否 projecting 或被阻塞
    ui_dial_sweep_t sweep;// 仪表盘
    ui_turn_signal_t turns;// 转向信号
    ui_small_door_t small_door;// 小门
    ui_clock_t clock;// 时钟
    ui_gear_t gear;// 档位
    ui_mileage_t odo, trip;// 里程、行程
    ui_outside_temp_t temperature;// 外部温度
    ui_cruise_t cruise;// 自动巡航
    instant_fuel_card_t instant;// 瞬时油耗
    tire_card_t tire;// 轮胎
    connect_card_t connect;// 连接
    short_term_card_t short_term;// 小计里程
    eco_card_t eco;// ECO 评价
    ov_door_t door;
    ov_tire_t tire_overlay;
    ov_cruise_t cruise_overlay;
    ov_radar_t radar;
    ov_tips_t tips;// 提示框
};

bool cluster_create(general_cluster_t *ui, lv_obj_t *parent, const cluster_layout_t *layout, ui_lamp_t *lamps);
void cluster_apply(ui_node_t *, const car_state_view_t *);
void cluster_destroy(ui_node_t *);
void cluster_key(ui_node_t *, const ui_key_event_t *);
void cluster_demo_connect(ui_node_t *, uint8_t, const char *, const char *);
void cluster_create_mode_background(general_cluster_t *ui);
void cluster_create_card_stack(general_cluster_t *ui, int width, int height);
lv_obj_t *cluster_container(lv_obj_t *parent, int x, int y, int w, int h);
lv_obj_t *cluster_image(lv_obj_t *parent, const char *src, int x, int y);
lv_obj_t *cluster_label(lv_obj_t *parent, const char *text, int x, int y, int width, const lv_font_t *font);
void cluster_set_text(lv_obj_t *label, const char *text);
void cluster_set_image(lv_obj_t *image, const char *src);
void cluster_fit(lv_obj_t *image, int w, int h);
#endif
