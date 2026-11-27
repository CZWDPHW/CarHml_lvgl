/*
 * page_subaru_forester1.c - Style1 主表盘（对应 PageSubaruForester1.qml）
 *
 * 坐标全部来自 Qt 的 PageSubaruForester1.qml，
 * 1920×720 屏幕按设计尺寸直接绘制。
 */
#include "ui/ui_node.h"
#include "ui/ui_common.h"
#include "ui/ui_assets.h"
#include "ui/ui_theme.h"
#include "ui/widgets/ui_dial.h"
#include "ui/SpeedDial/speed_forester1.h"
#include "ui/RotationDial/rotate_forester1.h"
#include "ui/FuelTank/fuel_forester1.h"
#include "ui/WaterTemp/water_forester1.h"
#include "ui/ComControl/ui_gear.h"
#include "ui/ComControl/ui_mileage.h"
#include "ui/ComControl/ui_range.h"
#include "ui/ComControl/ui_clock.h"
#include "ui/ComControl/ui_outside_temp.h"
#include "ui/ComControl/ui_turn_signal.h"
#include "ui/ComControl/ui_lamp_row.h"
#include "ui/ComControl/ui_lamp_group.h"
#include "ui/ComControl/ui_cruise.h"
#include "ui/ComControl/ui_small_door.h"
#include "ui/PageModel/page_itinerary.h"
#include "ui/PageModel/page_4i.h"
#include "ui/PageModel/page_tire.h"
#include "ui/PageModel/page_chassis.h"
#include "ui/PageModel/page_short_term.h"
#include "ui/PageModel/page_instant_fuel.h"
#include "ui/PageModel/page_eco.h"
#include "ui/PageModel/page_music.h"
#include "ui/PageModel/page_connect.h"
#include "ui/overlays/ov_door.h"
#include "ui/overlays/ov_tire.h"
#include "ui/overlays/ov_radar.h"
#include "ui/overlays/ov_cruise.h"
#include "ui/overlays/ov_tips.h"
#include "ui/ui_session.h"
#include "ui/ui_app.h"
#include "carmw/car_settings.h"

#include <stddef.h>
/* Four original poses per 600 ms loop, with intermediate wheel/road frames. */
#define CAR_CYCLE_MS 600U
#define CAR_CLIP_W 660

static const struct {
    const char *path;
    int16_t x;
    int16_t y;
} s_car_layers[] = {
#include "forester_motion.inc"
    {UI_IMG("SubaruForester/navigation/cropped/lun_Color_mask.png"), 130, 65},
    {UI_IMG("SubaruForester/navigation/cropped/Deng_01.png"), 328, 58},
    {UI_IMG("SubaruForester/navigation/cropped/Deng_02.png"), 337, 99},
    {UI_IMG("SubaruForester/navigation/cropped/Deng_03.png"), 474, 94},
};

enum {
    CAR_LAYER_COUNT = sizeof(s_car_layers) / sizeof(s_car_layers[0]),
    CAR_MASK = CAR_LAYER_COUNT - 4,
    CAR_WIDTH_LAMP, CAR_TURN_LEFT, CAR_TURN_RIGHT
};
/* 中心卡片数量上限（Qt pageModel 最多 10 张） */
enum {
    CARD_NAV, CARD_TRIP, CARD_4I, CARD_TIRE, CARD_CHASSIS,
    CARD_SHORT_TERM, CARD_INSTANT, CARD_ECO, CARD_MUSIC, CARD_CONNECT, UI_CARD_MAX
};
#define UI_CARD_NONE 0xFFU

/* Tab order differs from the settings bitmap. */
static const uint8_t s_card_setting_bit[UI_CARD_MAX] = {
    0U, 4U, 1U, 2U, 3U, 5U, 6U, 7U, 8U, 9U
};

/* Style1 页面私有状态 */
typedef struct {
    ui_node_t base;
    speed_forester1_t speed;
    rotate_forester1_t rotate;
    ui_dial_sweep_t sweep;
    int32_t live_speed_kph, live_rpm;
    bool mile;
    fuel_forester1_t fuel;
    water_forester1_t water;
    ui_gear_t gear;
    ui_mileage_t odo;
    ui_mileage_t trip;
    ui_range_t range;
    ui_clock_t clock;
    ui_outside_temp_t outside_temp;
    ui_turn_signal_t turn_signal;
    ui_lamp_row_t top_lamps;
     ui_cruise_t cruise;
    ui_small_door_t mini_door;
    /* 中心车辆视图：静态车身与局部动画条带 */
    lv_obj_t *car_clip;
    lv_obj_t *car_layers[CAR_LAYER_COUNT];
    uint8_t car_frame;        /* 当前显示帧 */
    bool right_hand_drive;
    uint8_t car_running;      /* 帧动画是否运行 */
    uint32_t car_frame_tick;  /* 当前动画周期起点 */
    uint8_t car_color_applied; /* 车身染色是否已生效（0 未染色） */
    uint8_t car_color_r;
    uint8_t car_color_g;
    uint8_t car_color_b;

    /* 中心卡片容器（Qt StackLayout 553,140,814,509），卡片逐个挂在这里 */
    lv_obj_t *central_stack;
    itinerary_card_t itin;
    page4i_card_t card4i;
    tire_card_t tire;
    chassis_card_t chassis;
    short_term_card_t short_term;
    instant_fuel_card_t instant_fuel;
    eco_card_t eco;
    music_card_t music;
    connect_card_t connect;
    /* 卡片注册表：顺序即页签顺序，0 = 导航（车辆视图） */
    lv_obj_t *cards[UI_CARD_MAX];
    uint8_t card_index;     /* 当前卡的注册序号，UI_CARD_NONE 表示无可见卡 */
    uint32_t card_mask;     /* 已生效的设置位图，变化时重建可见集合 */

    /* ECO 指示图标：Qt IconGeneral(350,380) 在左表盘容器内，无故障码 */
    // lv_obj_t *eco_lamp;

    /* Set 徽标：Qt IconSet，白底圆角 + "set"，由 cruise_state bit1 控制显隐 */
    lv_obj_t *set_badge;
    bool set_badge_shown;

    /* 覆盖层：创建在页面最上层，任一激活时隐藏中心卡片容器 */
    ov_door_t ov_door;
    ov_tire_t ov_tire;
    ov_radar_t ov_radar;
    ov_cruise_t ov_cruise;
    ov_tips_t ov_tips;
} s1_page_t;

/*
 * 顶部灯排（Qt Row 位于 720,92）
 * 顺序与宽度对应 QML：自动远光 56、示廓 56、近光 56、远光 56、前雾 40、后雾 40。
 * 近光灯同时接受 15（正常）与 229（远光辅助故障图），有 229 时优先故障图。
 */
static const ui_lamp_row_item_t s_top_lamps[] = {
    {"WarnIcon/auto_lamp.png",       NULL,                            16U, 0U,   56, 56},
    {"WarnIcon/width_lemp.png",      NULL,                            12U, 0U,   56, 56},
    {"WarnIcon/low_beam.png",        "WarnIcon/low_beam_faulty.png",  15U, 229U, 56, 56},
    {"WarnIcon/high_lamp.png",       NULL,                             9U, 0U,   56, 56},
    {"WarnIcon/FrontFogLights.png",  NULL,                            11U, 0U,   40, 40},
    {"WarnIcon/rear_fog_lights.png", NULL,                            10U, 0U,   40, 40},
};

#define TOP_LAMP_COUNT (uint8_t)(sizeof(s_top_lamps) / sizeof(s_top_lamps[0]))

/*
 * 左表盘灯群（Qt 中为 ForesterSpeed1 的子项）
 * 表项顺序与 Qt 声明顺序一致，保证重叠灯的 z 序相同。
 * group 用 static：跨样式切换重建页面时复用已加载的图片 RAM。
 */
static ui_lamp_group_t s_left_lamps;

static const ui_lamp_group_item_t s_left_lamp_items[] = {
    /* 制动液位低（Qt 水平居中 y=226）46×46，码 5 */
    { .variants = {{"WarnIcon/brake_r.png", 5U, 0U}}, .variant_count = 1,
      .x = 453, .y = 305, .w = 46, .h = 46 },

    /* 电子手刹 (340,226) 46×46，码 23 */
    { .variants = {{"WarnIcon/park.png", 23U, 0U}}, .variant_count = 1,
      .x = 506, .y = 305, .w = 46, .h = 46 },

    /* 自动驻车 (400,226) 46×46，码 46 / 91 共用一张图 */
    { .variants = {{"WarnIcon/park_auto.png", 46U, 91U}}, .variant_count = 1,
      .x = 566, .y = 305, .w = 46, .h = 46 },

    /* 胎压 (234,220) 52×52，码 24 */
    { .variants = {{"WarnIcon/tire_faulty.png", 24U, 0U}}, .variant_count = 1,
      .x = 400, .y = 299, .w = 52, .h = 52 },

    /* 前大灯随动转向 (122,216) 64×64，码 210 */
    { .variants = {{"WarnIcon/210.png", 210U, 0U}}, .variant_count = 1,
      .x = 297, .y = 305, .w = 0, .h = 0 },

    /* EyeSight 警告/暂停 (176,216) 64×64，码 216 / 228 */
    { .variants = {{"WarnIcon/216.png", 216U, 0U},
                   {"WarnIcon/228.png", 228U, 0U}},
      .variant_count = 2, .x = 342, .y = 295, .w = 64, .h = 64 },

    /* 防碰撞关闭/警告 (288,112) 52×52，码 107 / 108 */
    { .variants = {{"WarnIcon/anti-collision_r.png", 107U, 0U},
                   {"WarnIcon/anti-collision.png", 108U, 0U}},
      .variant_count = 2, .x = 454, .y = 191, .w = 52, .h = 52 },

      //车内有钥匙
    { .variants = {{"WarnIcon/70.png", 70U, 0U}}, .variant_count = 1,
      .x = 514, .y = 205, .w = 0, .h = 0 },

      //下坡辅助故障
    { .variants = {{"WarnIcon/153.png", 153U, 0U}}, .variant_count = 1,
      .x = 574, .y = 197, .w = 0, .h = 0 },

    { .variants = {{"WarnIcon/186.png", 186U, 0U}}, .variant_count = 1,
      .x = 514, .y = 247, .w = 0, .h = 0 },

      //油量低
    { .variants = {{"WarnIcon/198.png", 198U, 0U}}, .variant_count = 1,
      .x = 574, .y = 257, .w = 0, .h = 0 },

    //212
    { .variants = {{"WarnIcon/212.png", 212U, 0U}}, .variant_count = 1,
      .x = 540, .y = 377, .w = 0, .h = 0 },

    //209
    { .variants = {{"WarnIcon/209.png", 209U, 0U}}, .variant_count = 1,
      .x = 540, .y = 437, .w = 0, .h = 0 },

    /* 坡路自动驻车报警 (226,112) 64×64，码 207 */
    { .variants = {{"WarnIcon/207.png", 207U, 0U}}, .variant_count = 1,
      .x = 392, .y = 191, .w = 64, .h = 64 },

    /* ESC 故障 (180,162) 52×52，码 19 */
    { .variants = {{"WarnIcon/19.png", 19U, 0U}}, .variant_count = 1,
      .x = 346, .y = 241, .w = 52, .h = 52 },

    /* ESC 关闭 (230,166) 52×52，码 20 */
    { .variants = {{"WarnIcon/ESCOFF.png", 20U, 0U}}, .variant_count = 1,
      .x = 396, .y = 245, .w = 52, .h = 52 },

    /* LAS 车道偏离 (286,166) 52×52，码 49/52 黄、50 灰、51 绿 */
    { .variants = {{"WarnIcon/LAS-y.png", 49U, 52U},
                   {"WarnIcon/LAS-2.png", 50U, 0U},
                   {"WarnIcon/LAS-1.png", 51U, 0U}},
      .variant_count = 3, .x = 452, .y = 245, .w = 52, .h = 52 },

    /* 变速箱温度高 (130,270) 64×64，码 8 */
    { .variants = {{"WarnIcon/8.png", 8U, 0U}}, .variant_count = 1,
      .x = 296, .y = 349, .w = 64, .h = 64 },

    { .variants = {{"WarnIcon/211.png", 211U, 0U}}, .variant_count = 1,
      .x = 362, .y = 349, .w = 44, .h = 44 },

    /* 智能模式 (136,340) 52×52，码 232 绿 / 233 黄 / 234 红 */
    { .variants = {{"WarnIcon/smart_g.png", 232U, 0U},
                   {"WarnIcon/smart_y.png", 233U, 0U},
                   {"WarnIcon/smart_r.png", 234U, 0U}},
      .variant_count = 3, .x = 302, .y = 419, .w = 52, .h = 52 },

    /* EV 模式 (186,340) 52×52，码 235 */
    { .variants = {{"WarnIcon/EV.png", 235U, 0U}}, .variant_count = 1,
      .x = 352, .y = 419, .w = 52, .h = 52 },

    /* AVH 自动车辆保持 (148,384) 64×64，码 220 */
    { .variants = {{"WarnIcon/220.png", 220U, 0U}}, .variant_count = 1,
      .x = 314, .y = 463, .w = 64, .h = 64 },

    /* 外灯损坏 (188,428) 54×54，码 13 / 14 */
    { .variants = {{"WarnIcon/outer_faulty.png", 13U, 0U},
                   {"WarnIcon/14.png", 14U, 0U}},
      .variant_count = 2, .x = 354, .y = 507, .w = 54, .h = 54 },

    { .variants = {{"WarnIcon/64.png", 64U, 0U}},
      .variant_count = 1, .x = 414, .y = 507, .w = 54, .h = 54 },

    { .variants = {{"WarnIcon/44.png", 44U, 0U}},
      .variant_count = 1, .x = 470, .y = 507, .w = 54, .h = 54 },

    /* EPS 助力转向（Item 40,480 内）52×52，码 6 */
    { .variants = {{"WarnIcon/eps_faulty.png", 6U, 0U}}, .variant_count = 1,
      .x = 40, .y = 480, .w = 52, .h = 52 },

    /* ABS（Item 40,480 内 y=52）46×46，码 4 */
    { .variants = {{"WarnIcon/abs.png", 4U, 0U}}, .variant_count = 1,
      .x = 40, .y = 532, .w = 46, .h = 46 },

    /* 雷达（Item 40,480 内 60,110）52×52，码 59 绿 / 129 黄 / 173 红 */
    { .variants = {{"WarnIcon/P59_g.png", 59U, 0U},
                   {"WarnIcon/P59_y.png", 129U, 0U},
                   {"WarnIcon/P59_r.png", 173U, 0U}},
      .variant_count = 3, .x = 100, .y = 590, .w = 52, .h = 52 },

    {.variants={{"WarnIcon/eco.png",204U,0U}},.variant_count=1,
       .x=516,.y=459,.w=0,.h=0},
};

/*
 * 右表盘灯群（Qt 中为 ForesterRotate1 的子项，表盘原点 1134,79）
 * 表项顺序与 Qt 声明顺序一致，保证重叠灯的 z 序相同。
 * 未接入的俩项：
 *   baoyang（保养，Qt 码 290 超出 uint8_t 故障码范围）
 *   coolant（冷却液，Qt 中码 232 同时绑定 coolant 与 smart，后定义者生效，实际由智能模式灯占用）
 */
static ui_lamp_group_t s_right_lamps;

static const ui_lamp_group_item_t s_right_lamp_items[] = {
    /* 机油液位低 (290,216) 64×64，码 206 */
    { .variants = {{"WarnIcon/oil_y.png", 206U, 0U}}, .variant_count = 1,
      .x = 1424, .y = 295, .w = 64, .h = 64 },

    /* 机油压力 (356,216) 64×64，码 25 */
    { .variants = {{"WarnIcon/oil.png", 25U, 0U}}, .variant_count = 1,
      .x = 1490, .y = 295, .w = 64, .h = 64 },

    /* READY 指示灯 (358,266) 64×64，码 139 绿 / 140 红 / 241 白 */
    { .variants = {{"WarnIcon/READY_g.png", 139U, 0U},
                   {"WarnIcon/READY_r.png", 140U, 0U},
                   {"WarnIcon/acc_ready.png", 241U, 0U}},
      .variant_count = 3, .x = 1492, .y = 345, .w = 64, .h = 64 },

      //后差速锁
    { .variants = {{"WarnIcon/four_35.png", 35U, 0U}}, .variant_count = 1,
      .x = 1360, .y = 309, .w = 0, .h = 0 },

    /* 全时四驱 AWD (428,216) 64×64，码 203 */
    { .variants = {{"WarnIcon/203.png", 203U, 0U}}, .variant_count = 1,
      .x = 1562, .y = 295, .w = 64, .h = 64 },

    /* 四驱故障 (286,180) 52×52，码 36；Qt visible: SettingsMgr.show4h */
    { .variants = {{"WarnIcon/4WD_l.png", 36U, 0U}}, .variant_count = 1,
      .gate = (uint8_t)UI_LAMP_GATE_SHOW_4H,
      .x = 1420, .y = 259, .w = 52, .h = 52 },

    /* 四驱打开 (226,180) 52×52，码 33；Qt visible: SettingsMgr.show4h */
    { .variants = {{"WarnIcon/four_g.png", 33U, 0U}}, .variant_count = 1,
      .gate = (uint8_t)UI_LAMP_GATE_SHOW_4H,
      .x = 1360, .y = 259, .w = 52, .h = 52 },

    /* hole 指示灯 (406,180) 52×52，码 238 */
    { .variants = {{"WarnIcon/hole_w.png", 238U, 0U}}, .variant_count = 1,
      .x = 1540, .y = 259, .w = 52, .h = 52 },

    /* 行人接近警告 (434,333) 52×52，码 236 开启 / 237 关闭 */
    { .variants = {{"WarnIcon/people_close_g.png", 236U, 0U},
                   {"WarnIcon/people_close_r.png", 237U, 0U}},
      .variant_count = 2, .x = 1568, .y = 412, .w = 52, .h = 52 },

    /* 自动车辆保持工作 (434,273) 52×52，码 222 */
    { .variants = {{"WarnIcon/222.png", 222U, 0U}}, .variant_count = 1,
      .x = 1568, .y = 352, .w = 52, .h = 52 },

    /* 主驾安全带 (280,442) 42×42，码 17 */
    { .variants = {{"WarnIcon/belt1.png", 17U, 0U}}, .variant_count = 1,
      .x = 1414, .y = 521, .w = 42, .h = 42 },

    /* 副驾安全带 (325,442) 42×42，码 18 */
    { .variants = {{"WarnIcon/belt2.png", 18U, 0U}}, .variant_count = 1,
      .x = 1459, .y = 521, .w = 42, .h = 42 },

    /* 安全气囊 (370,442) 42×42，码 3 */
    { .variants = {{"WarnIcon/airbag_faulty.png", 3U, 0U}}, .variant_count = 1,
      .x = 1504, .y = 521, .w = 42, .h = 42 },
};

/*
 * 底部灯排（Qt Row 位于 660,630）
 * 坐标按 Qt 子项宽度依次累加；XMode/Set 仍未迁移。
 */
static ui_lamp_group_t s_bottom_lamps;

static const ui_lamp_group_item_t s_bottom_lamp_items[] = {
    /* 发动机故障 (0,0) 52×52，码 2 */
    { .variants = {{"WarnIcon/engine_faulty.png", 2U, 0U}}, .variant_count = 1,
      .x = 660, .y = 630, .w = 52, .h = 52 },

    /*
     * 自动启停警告 (64×64 容器内居中) 64×64，码 27。
     * Qt 容器 visible: originalCarId!==NissanXTrail16 && enableAutoStop；
     * 码 27 特判为 300ms/3000ms 快慢闪（见 ui_lamp_group）。
     */
    { .variants = {{"WarnIcon/217.png", 27U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 630, .w = 64, .h = 64 },

    /* 自动启停未检测到操作，与上一盏完全重叠，码 219（同受自动启停可见性门控） */
    { .variants = {{"WarnIcon/219.png", 219U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 630, .w = 64, .h = 64 },

    /* 智能怠速不可用，与上一盏完全重叠，码 28（Qt icon28 在该容器内） */
    { .variants = {{"WarnIcon/219.png", 28U, 0U}}, .variant_count = 1,
      .gate = UI_LAMP_GATE_AUTO_STOP,
      .x = 712, .y = 630, .w = 64, .h = 64 },

    /* 智能怠速正在工作 (52×52) ，码 26 */
    { .variants = {{"WarnIcon/26.png", 26U, 0U}}, .variant_count = 1,
      .x = 776, .y = 630, .w = 52, .h = 52 },

    /*
     * 紧急制动 (828,630) 58×58：Qt jinw/jiny，白图常显（受 emergencyBraking 门控），
     * 黄图在 showcar > 0 时覆盖白图。
     */
    { .variants = {{"WarnIcon/jin_w.png", 0U, 0U},
                   {"WarnIcon/jin_y.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_EMERGENCY_BRAKING,
      .x = 828, .y = 630, .w = 58, .h = 58 },

    /* 盲区检测 (886,630) 58×58：Qt hidew/hidey（BSD），黄图在 showarea > 0 时显示 */
    { .variants = {{"WarnIcon/BSD_w.png", 0U, 0U},
                   {"WarnIcon/BSD_y.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_BLIND_SPOT,
      .x = 886, .y = 630, .w = 58, .h = 58 },

    /* 车道偏离开关 (944,630) 58×58：Qt ldaw/lday（real_road），黄图在 carState > 1 时显示 */
    { .variants = {{"WarnIcon/real_road_w_n.png", 0U, 0U},
                   {"WarnIcon/real_road_y_n.png", 0U, 0U}},
      .variant_count = 2, .gate = UI_LAMP_GATE_LANE_DEPARTURE,
      .x = 944, .y = 630, .w = 58, .h = 58 },

    /* XMode (1002,630) 64×64：Qt IconXMode，drive_mode 6/7/8 → xmode_w/snow/deepsnow */
    { .variants = {{"WarnIcon/xmode_w.png", 0U, 0U},
                   {"WarnIcon/snow.png", 0U, 0U},
                   {"WarnIcon/deepsnow.png", 0U, 0U}},
      .variant_count = 3, .gate = UI_LAMP_GATE_XMODE,
      .x = 1002, .y = 630, .w = 64, .h = 64 },

    /* 陡坡缓降 (58×58，行内垂直居中) ，码 30 / 94 */
    { .variants = {{"WarnIcon/steep_y.png", 30U, 94U}}, .variant_count = 1,
      .x = 1066, .y = 633, .w = 58, .h = 58 },
};

/* 在指定位置创建图片控件，返回控件句柄 */
static lv_obj_t *add_image(lv_obj_t *parent, const void *src, int32_t x, int32_t y)
{
    lv_obj_t *img = lv_image_create(parent);

    lv_image_set_src(img, src);
    lv_obj_set_pos(img, x, y);

    return img;
}

/* 创建左侧车速表，具体坐标与刻度由 SpeedDial/speed_forester1 负责 */
static void speed_gauge_create(lv_obj_t *parent, s1_page_t *ui)
{
    (void)speed_forester1_create(&ui->speed, parent, 166, 79);
}

/* 创建右侧转速表，具体坐标与刻度由 RotationDial/rotate_forester1 负责 */
static void tach_gauge_create(lv_obj_t *parent, s1_page_t *ui)
{
    (void)rotate_forester1_create(&ui->rotate, parent, 1134, 79);
}

/*
 * 中心车辆视图（对应 NavigationForester.qml）
 *
 * Qt 侧坐标链：
 *   StackLayout(553,140,814,509) → Loader 居中 900x620 (偏移 -43,-55.5)
 *   → item.x=-40, item.y=-180 → item 左上角 (470,-95.5)
 *   → 图片在 item 内 (170,330)，裁剪 sourceClipRect(170,330,660,340)
 * 换算到页面坐标：容器 (640,235)，原图裁剪区域 (170,330,660,340)。
 *
 * 图层顺序与 Qt 一致：车道 → 车身 → 颜色遮罩 → 示宽灯 → 左右转向灯。
 * 右舵镜像限于本裁剪区域；900-170-660+100=170，区域位置保持不变。
 */
static void car_view_show_frame(s1_page_t *ui, uint8_t frame)
{
    if(frame == ui->car_frame) return;
    for(unsigned i = 1; i < CAR_MASK; ++i) {
        lv_obj_t *strip = ui->car_layers[i];
        int32_t height = lv_image_get_src_height(strip) / (int32_t)CAR_FRAME_COUNT;
        lv_image_set_offset_y(strip, -height * frame);
    }
    ui->car_frame = frame;
}

/* 创建中心车辆视图，初始停在第 1 帧（Qt 的 amCount = 1） */
static void central_card_create(lv_obj_t *parent, s1_page_t *ui)
{
    uint8_t i;

    /* 各卡片根对象默认不参与父级 flex 布局，stack 里才不会因隐藏/置 0 而整体位移 */
    ui->car_clip = lv_obj_create(parent);
    lv_obj_add_flag(ui->car_clip, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_remove_style_all(ui->car_clip);
    lv_obj_remove_flag(ui->car_clip, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ui->car_clip, CAR_CLIP_W, 340);
    lv_obj_set_pos(ui->car_clip, 87, 95);   /* 页面 (640,235) 减去容器原点 (553,140) */

    for(i = 0U; i < CAR_LAYER_COUNT; ++i) {
        ui->car_layers[i] = add_image(ui->car_clip, s_car_layers[i].path,
                                      s_car_layers[i].x, s_car_layers[i].y);
        if(i > 0 && i < CAR_MASK) {
            lv_obj_t *strip = ui->car_layers[i];
            lv_image_set_inner_align(strip, LV_IMAGE_ALIGN_TOP_LEFT);
            lv_obj_set_size(strip, lv_image_get_src_width(strip),
                            lv_image_get_src_height(strip) / (int32_t)CAR_FRAME_COUNT);
        }
    }

    /*
     * 车身染色（对应 NavigationForester.qml 的 Blend multiply）：
     * lun_Color_mask 是白色车身剪影 + 半透明阴影，叠在待染色的 lun_0X 上，
     * 以 MULTIPLY 混合即得"剪影 × 颜色"，阴影与车身明暗由掩码自身灰度保留。
     * Qt 在剪影层上用 multiply 混合纯色 Rectangle；这里等价的做法是把
     * 纯色以 multiply 叠到剪影上，剪影 alpha 决定染色范围。
     */
    lv_obj_set_style_blend_mode(ui->car_layers[CAR_MASK], LV_BLEND_MODE_MULTIPLY, 0);
    /* 未收到颜色前不染色，保持素材原色（Qt 未设置时同样是素材色） */
    lv_obj_set_style_image_recolor_opa(ui->car_layers[CAR_MASK], LV_OPA_TRANSP, 0);

    lv_obj_add_flag(ui->car_layers[CAR_WIDTH_LAMP], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->car_layers[CAR_TURN_LEFT], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->car_layers[CAR_TURN_RIGHT], LV_OBJ_FLAG_HIDDEN);

    ui->car_frame = 0U;
    ui->car_running = 0U;
}

/*
 * 中心车辆视图动态部分
 *   帧轮播：车速 > 0 且非 P 挡，600ms 一轮，停车时停在当前帧（同 Qt runTimer）
 *   示宽灯：与顶部灯排示廓灯同源（0x02 码 12）
 *   转向灯：复用顶部转向灯的左右灯态，500ms 半周期、1000ms 完整周期
 */
/* 车身颜色只在取值变化时重设样式，避免每帧触发重绘 */
static void car_view_apply_color(s1_page_t *ui, const car_color_t *color)
{
    if(!color->valid) {
        if(ui->car_color_applied != 0U) {
            lv_obj_set_style_image_recolor_opa(ui->car_layers[CAR_MASK], LV_OPA_TRANSP, 0);
            ui->car_color_applied = 0U;
        }
        return;
    }
    if(ui->car_color_applied != 0U && ui->car_color_r == color->red &&
       ui->car_color_g == color->green && ui->car_color_b == color->blue) {
        return;
    }
    lv_obj_set_style_image_recolor(
        ui->car_layers[CAR_MASK],
        lv_color_make(color->red, color->green, color->blue), 0);
    lv_obj_set_style_image_recolor_opa(ui->car_layers[CAR_MASK], LV_OPA_COVER, 0);
    ui->car_color_applied = 1U;
    ui->car_color_r = color->red;
    ui->car_color_g = color->green;
    ui->car_color_b = color->blue;
}

static void car_view_apply(s1_page_t *ui, const car_state_t *st)
{
    uint32_t now = lv_tick_get();

    if(ui->right_hand_drive != st->right_hand_drive) {
        bool applied = true;
        for(unsigned i = 0; i < CAR_LAYER_COUNT; ++i) {
            lv_obj_t *image = ui->car_layers[i];
            int32_t width = lv_image_get_src_width(image);
            int32_t x = s_car_layers[i].x;
            if(ui_assets_mirror_image(image, st->right_hand_drive, 0, 0,
                                      width, lv_image_get_src_height(image))) {
                lv_obj_set_pos(image, st->right_hand_drive ? CAR_CLIP_W - x - width : x,
                               s_car_layers[i].y);
            }
            else {
                applied = false;
            }
        }
        if(applied) ui->right_hand_drive = st->right_hand_drive;
    }
    car_view_apply_color(ui, &st->car_color);

    if(st->speed_rpm.valid && st->speed_rpm.speed_kph > 0U &&
       st->gear.valid && st->gear.text[0] != 'P' && st->gear.text[0] != 'p') {
        if(ui->car_running == 0U) {
            ui->car_running = 1U;
            ui->car_frame_tick = now;
            car_view_show_frame(ui, 0U);
        }
        else {
            uint32_t elapsed = now - ui->car_frame_tick;
            uint32_t phase = elapsed % CAR_CYCLE_MS;
            ui->car_frame_tick += elapsed - phase;
            car_view_show_frame(ui, (uint8_t)(phase * CAR_FRAME_COUNT / CAR_CYCLE_MS));
        }
    }
    else {
        ui->car_running = 0U;
    }

    /* 示宽灯：Qt 绑 iconPositionLight.show，即顶部灯排的示廓灯 */
    if(st->warnings.valid) {
        if(car_state_warning_level(st, 12U) != 0U) {
            lv_obj_remove_flag(ui->car_layers[CAR_WIDTH_LAMP], LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(ui->car_layers[CAR_WIDTH_LAMP], LV_OBJ_FLAG_HIDDEN);
        }
    }

    /* 直接消费本次 ui_turn_signal_apply 的灯态，不再独立计时。 */
    if(st->turn.valid) {
        if(ui_lamp_get_state(st->right_hand_drive ? &ui->turn_signal.right :
                            &ui->turn_signal.left) == UI_LAMP_ON) {
            lv_obj_remove_flag(ui->car_layers[CAR_TURN_LEFT], LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(ui->car_layers[CAR_TURN_LEFT], LV_OBJ_FLAG_HIDDEN);
        }

        if(ui_lamp_get_state(st->right_hand_drive ? &ui->turn_signal.left :
                            &ui->turn_signal.right) == UI_LAMP_ON) {
            lv_obj_remove_flag(ui->car_layers[CAR_TURN_RIGHT], LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_add_flag(ui->car_layers[CAR_TURN_RIGHT], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

/* Keep tab indices stable while each unvisited tab contains only an empty object. */
static lv_obj_t *ensure_card(s1_page_t *ui, uint8_t index)
{
    if(ui->cards[index]) return ui->cards[index];
    lv_obj_t *slot = lv_obj_get_child(ui->central_stack, index);
    lv_obj_t *root;
    switch(index) {
    case CARD_NAV:
        central_card_create(ui->central_stack, ui);
        root = ui->car_clip;
        break;
    case CARD_TRIP:
        itinerary_card_create(&ui->itin, ui->central_stack);
        root = ui->itin.root;
        break;
    case CARD_4I:
        page4i_card_create(&ui->card4i, ui->central_stack);
        root = ui->card4i.root;
        break;
    case CARD_TIRE:
        tire_card_create(&ui->tire, ui->central_stack);
        root = ui->tire.root;
        break;
    case CARD_CHASSIS:
        chassis_card_create(&ui->chassis, ui->central_stack);
        root = ui->chassis.root;
        break;
    case CARD_SHORT_TERM:
        short_term_card_create(&ui->short_term, ui->central_stack);
        root = ui->short_term.root;
        break;
    case CARD_INSTANT:
        instant_fuel_card_create(&ui->instant_fuel, ui->central_stack);
        root = ui->instant_fuel.root;
        break;
    case CARD_ECO:
        eco_card_create(&ui->eco, ui->central_stack);
        root = ui->eco.root;
        break;
    case CARD_MUSIC:
        music_card_create(&ui->music, ui->central_stack);
        root = ui->music.root;
        break;
    case CARD_CONNECT:
        connect_card_create(&ui->connect, ui->central_stack);
        root = ui->connect.root;
        break;
    default: return NULL;
    }
    if(root) {
        lv_obj_delete(slot);
        lv_obj_move_to_index(root, index);
        lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
        ui->cards[index] = root;
    }
    return root;
}

static bool card_enabled(const s1_page_t *ui, uint8_t index)
{
    return (ui->card_mask & (UINT32_C(1) << s_card_setting_bit[index])) != 0U;
}

static void card_show(s1_page_t *ui, uint8_t index)
{
    if(ui->card_index == index) return;
    if(index != UI_CARD_NONE && !ensure_card(ui, index)) return;
    if(ui->card_index != UI_CARD_NONE)
        lv_obj_add_flag(ui->cards[ui->card_index], LV_OBJ_FLAG_HIDDEN);
    if(index != UI_CARD_NONE)
        lv_obj_remove_flag(ui->cards[index], LV_OBJ_FLAG_HIDDEN);
    ui->card_index = index;
}

/*
 * Qt rebuildPageModel：按勾选重建可见集合，当前卡仍可见则保留，
 * 否则落到第一张可见卡；全部关闭时中心区域为空。
 */
static void card_set_mask(s1_page_t *ui, uint32_t mask)
{
    uint8_t i;

    ui->card_mask = mask;
    if(ui->card_index != UI_CARD_NONE &&
       card_enabled(ui, ui->card_index)) {
        card_show(ui, ui->card_index);
        return;
    }

    for(i = 0U; i < UI_CARD_MAX; ++i) {
        if(card_enabled(ui, i)) {
            card_show(ui, i);
            return;
        }
    }
    card_show(ui, UI_CARD_NONE);
}

/* 上一张 / 下一张：只在可见卡里循环（Qt 的 decrement/incrementCurrentIndex） */
static void card_step(s1_page_t *ui, int8_t step)
{
    uint8_t index;

    /* 掩码已在车况更新时同步；按键路径只同步确有变化的设置值。 */
    {
        uint32_t mask = ui_app_center_card_mask();
        if(mask != ui->card_mask) {
            card_set_mask(ui, mask);
        }
    }

    if(ui->card_index == UI_CARD_NONE) {
        return;
    }

    index = ui->card_index;
    for(uint8_t n = 0U; n < UI_CARD_MAX; ++n) {
        int32_t next = (int32_t)index + step;
        if(next < 0) {
            next += (int32_t)UI_CARD_MAX;
        }
        else if(next >= (int32_t)UI_CARD_MAX) {
            next -= (int32_t)UI_CARD_MAX;
        }
        index = (uint8_t)next;
        if(card_enabled(ui, index)) {
            card_show(ui, index);
            return;
        }
    }
}

static void sweep_needles(void *data, int32_t progress)
{
    s1_page_t *ui = data;
    /* The last speed marking is 280 km/h or 170 mph (274 km/h). */
    int speed = ui_dial_sweep_value(progress, ui->mile ? 274 : 280, ui->live_speed_kph);
    int rpm = ui_dial_sweep_value(progress, 8000, ui->live_rpm);
    speed_forester1_apply(&ui->speed, speed, ui->mile);
    rotate_forester1_apply(&ui->rotate, rpm);
}

/* 创建整页：按 Qt 的 z 序依次摆放表盘、中央面板、车辆视图与辅助信息 */
static bool s1_create(ui_node_t *self, lv_obj_t *parent)
{
    s1_page_t *ui = (s1_page_t *)self;
    lv_obj_t *page = ui_page_create(parent);
    lv_display_t *display = lv_obj_get_display(page);
    if(lv_display_get_horizontal_resolution(display) == UI_DESIGN_W &&
       lv_display_get_vertical_resolution(display) == UI_DESIGN_H) {
        /* Draw directly to the framebuffer at the design resolution. */
        lv_obj_set_style_transform_scale(page, LV_SCALE_NONE, 0);
    }

    self->root = page;

    /* z=0：两个表盘 */
    speed_gauge_create(page, ui);
    tach_gauge_create(page, ui);

        /* 左表盘灯群：位于背景图之前，保持 Qt 的 z 序 */
    (void)ui_lamp_group_create(&s_left_lamps, page, s_left_lamp_items,
                               (uint8_t)(sizeof(s_left_lamp_items) /
                                         sizeof(s_left_lamp_items[0])));

    /* 右表盘灯群：同在 z=0，位于中央面板背景之前 */
    (void)ui_lamp_group_create(&s_right_lamps, page, s_right_lamp_items,
                               (uint8_t)(sizeof(s_right_lamp_items) /
                                         sizeof(s_right_lamp_items[0])));

    /* 底部灯排：Qt Row 无显式 z，同样压在中央面板背景之下 */
    (void)ui_lamp_group_create(&s_bottom_lamps, page, s_bottom_lamp_items,
                               (uint8_t)(sizeof(s_bottom_lamp_items) /
                                         sizeof(s_bottom_lamp_items[0])));

    /* ECO 指示：表盘原点 (166,79) + Qt 子项 (350,380)，默认隐藏 */
    // ui->eco_lamp = add_image(page, UI_IMG("WarnIcon/eco.png"), 516, 459);
    // lv_obj_add_flag(ui->eco_lamp, LV_OBJ_FLAG_HIDDEN);

    /*
     * Set 徽标：Qt IconSet 64×36，Row 中位于 XMode 之后、垂直居中。
     * 白底 #FFFFFF、圆角 6、加粗 "set" 28px，默认隐藏。
     */
    ui->set_badge = lv_obj_create(page);
    lv_obj_remove_style_all(ui->set_badge);
    lv_obj_remove_flag(ui->set_badge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(ui->set_badge, 1066, 644);
    lv_obj_set_size(ui->set_badge, 64, 36);
    lv_obj_set_style_bg_color(ui->set_badge, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(ui->set_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui->set_badge, 6, 0);

    lv_obj_t *set_label = lv_label_create(ui->set_badge);
    lv_label_set_text(set_label, "set");
    lv_obj_set_style_text_color(set_label, lv_color_black(), 0);
    lv_obj_set_style_text_font(set_label, UI_TEXT_BOLD(28), 0);
    lv_obj_center(set_label);
    lv_obj_add_flag(ui->set_badge, LV_OBJ_FLAG_HIDDEN);

    /* 转向灯：Qt IconTurnSignals 位于 (660,98)，宽 600，左右图标各 54x48 */
    (void)ui_turn_signal_create(&ui->turn_signal, page,
                                660, 98, 1206, 98, 54, 48);

    /* z=1：中央半透明面板 */
    add_image(page, UI_IMG("SubaruForester/bg_01.png"), 568, 150);

    /* z=2：中心卡片容器（Qt StackLayout 553,140,814,509），当前显示车辆视图 */
    ui->central_stack = ui_blank_container(page);
    lv_obj_set_layout(ui->central_stack, LV_LAYOUT_NONE);
    lv_obj_set_size(ui->central_stack, 814, 509);
    lv_obj_set_pos(ui->central_stack, 553, 140);

    for(unsigned i = 0; i < UI_CARD_MAX; ++i) {
        lv_obj_t *slot = ui_blank_container(ui->central_stack);
        lv_obj_add_flag(slot, LV_OBJ_FLAG_HIDDEN);
    }
    ui->card_index = UI_CARD_NONE;
    card_set_mask(ui, ui_app_center_card_mask());

        /* 顶部灯排：行高按 Qt 最高子项 64 计算，56/40 图标垂直居中 */
    (void)ui_lamp_row_create(&ui->top_lamps, page, 720, 92, 64,
                             s_top_lamps, TOP_LAMP_COUNT);

        /* 定速巡航：Qt IconConstantSpeed 位于灯排末尾 (1024,98)，行高 52 */
    (void)ui_cruise_create(&ui->cruise, page, 1024, 98,
                           UI_GEELY(24), UI_GEELY(14));

    /* 小车门：Qt PageSmallDoor 64×64 位于 (1152,92)，仅在故障码 22 时显示 */
    (void)ui_small_door_create(&ui->mini_door, page, 1152, 92,
                               UI_IMG("Door/Style1/small_door_bg.png"),
                               UI_IMG("Door/Style1/small_door_left_front.png"),
                               UI_IMG("Door/Style1/small_door_right_front.png"));

    /* z=2：辅助仪表与文字 */
    fuel_forester1_create(&ui->fuel, page, 1589, 295);
    water_forester1_create(&ui->water, page, 81, 295);

    /* 档位、里程、续航：控件通用，样式只决定坐标与字号 */
    ui_gear_create(&ui->gear, page, 920, 564, 90, ui_font_get(UI_TYPE_FORGOTTEN, 62, false));
    ui_mileage_create(&ui->odo, page, 620, 586, UI_MILEAGE_ODO,
                      UI_TEXT_BOLD(28));
    ui_mileage_create(&ui->trip, page, 1610, 656, UI_MILEAGE_TRIP,
                      UI_TEXT_BOLD(24));   /* 小计里程，Qt 位置 (1610,656) */
    ui_range_create(&ui->range, page, 1110, 586, UI_TEXT_BOLD(24));
    lv_obj_set_style_text_font(ui->range.prefix, ui_font_get(UI_TYPE_ARIAL, 24, false), 0);
    lv_obj_set_style_text_font(ui->trip.prefix, ui_font_get(UI_TYPE_ARIAL, 24, true), 0);

    /* 时钟与车外温度：控件通用，样式只决定坐标与字号（Qt 位置 910,138 / 1160,145） */
    ui_clock_create(&ui->clock, page, 910, 138, ui_font_get(UI_TYPE_BEBAS, 36, true));
    /* The Forester branch only overrides the hour/minute family in QML. */
    lv_obj_set_style_text_font(ui->clock.colon, UI_GEELY(36), 0);
    ui_outside_temp_create(&ui->outside_temp, page, 1160, 145,
                           ui_font_get(UI_TYPE_BEBAS, 28, false));
    /* Qt SettingsMgr.outTemperature 缺省 false，温度行初始隐藏 */
    lv_obj_add_flag(ui->outside_temp.root, LV_OBJ_FLAG_HIDDEN);

    /* 覆盖层最后创建，位于所有页面元素之上（Qt z=60/66） */
    (void)ov_door_create(&ui->ov_door, page);
    (void)ov_tire_create(&ui->ov_tire, page);
    (void)ov_radar_create(&ui->ov_radar, page);
    (void)ov_cruise_create(&ui->ov_cruise, page);
    /* 提示层最后创建，始终位于其他覆盖层之上 */
    (void)ov_tips_create(&ui->ov_tips, page);

    ui->speed.dial.sweep = &ui->sweep;
    ui->rotate.dial.sweep = &ui->sweep;
    ui_dial_sweep_arm(&ui->sweep, display, ui, sweep_needles);
    return true;
}

/* 销毁页面根对象，子控件随之释放；指针 RAM 图保留供下次切回复用 */
static void s1_destroy(ui_node_t *self)
{
    s1_page_t *ui = (s1_page_t *)self;

    ui_dial_sweep_cancel(&ui->sweep, lv_obj_get_display(self->root));
    ov_door_destroy(&ui->ov_door);
    ov_tire_destroy(&ui->ov_tire);
    ov_radar_destroy(&ui->ov_radar);
    ov_cruise_destroy(&ui->ov_cruise);
    ov_tips_destroy(&ui->ov_tips);

    /* 音乐卡片的柱状动画定时器不随对象树自动释放，必须显式销毁 */
    music_card_destroy(&ui->music);

    if(self->root != NULL) {
        lv_obj_delete(self->root);
        self->root = NULL;
    }
    ui_assets_release_image(&ui->turn_signal.left_dsc);
    ui_assets_release_image(&ui->turn_signal.right_dsc);
    for(size_t i = 0; i < UI_CRUISE_ICON_COUNT; ++i)
        ui_assets_release_image(&ui->cruise.dsc[i]);
    for(size_t i = 0; i < ui->top_lamps.count; ++i) {
        ui_assets_release_image(&ui->top_lamps.items[i].dsc);
        ui_assets_release_image(&ui->top_lamps.items[i].dsc_alt);
    }
}

/* Qt ismedia：多媒体卡片（PageMusic）当前可见，用于遮挡通用提示 */
static bool s1_media_visible(const s1_page_t *ui)
{
    return ui->card_index == CARD_MUSIC;
}

static void apply_card(s1_page_t *ui, const car_state_t *st)
{
    switch(ui->card_index) {
    case CARD_NAV: car_view_apply(ui, st); break;
    case CARD_TRIP: itinerary_card_apply(&ui->itin, st); break;
    case CARD_4I: page4i_card_set_torque(&ui->card4i, 16U, 84U); break;
    case CARD_TIRE: tire_card_apply(&ui->tire, st); break;
    case CARD_CHASSIS: chassis_card_apply(&ui->chassis, st); break;
    case CARD_SHORT_TERM: short_term_card_apply(&ui->short_term, st); break;
    case CARD_INSTANT: instant_fuel_card_apply(&ui->instant_fuel, st); break;
    case CARD_ECO: eco_card_apply(&ui->eco, st); break;
    default: break;
    }
}

/* 刷新动态部分：指针角度与油量/水温刻度位置，静态元素不动 */
static void s1_apply(ui_node_t *self, const car_state_view_t *view)
{
    s1_page_t *ui = (s1_page_t *)self;
    const car_state_t *st = &view->state;
    /* 单位帧未到达时按公制处理，不能凭未初始化内容切换单位 */
    bool mile = st->units.valid && st->units.mile;
    uint32_t card_mask = ui_app_center_card_mask();

    if(card_mask != ui->card_mask) {
        card_set_mask(ui, card_mask);
    }

    if(!view->has_data) {
        return;
    }

    ui->mile = mile;
    if(st->speed_rpm.valid) {
        ui->live_speed_kph = st->speed_rpm.speed_kph;
        ui->live_rpm = st->speed_rpm.engine_rpm;
        if(!ui->sweep.active) {
            /* Sample both live trajectories before redirecting either needle. */
            lv_anim_refr_now();
            speed_forester1_apply(&ui->speed, ui->live_speed_kph, mile);
            rotate_forester1_apply(&ui->rotate, ui->live_rpm);
        }
    }

    /* Qt：y = 108 + (210 - 210 × p / 100)，p=100 时 y=108，p=0 时 y=318 */
    if(st->fuel.valid) {
        fuel_forester1_apply(&ui->fuel, st->fuel.percent);
    }

    /* 水温达到 HIGH 及以上时切高温图标，NORMAL 用普通温度计 */
    if(st->coolant.valid) {
        water_forester1_apply(&ui->water, st->coolant.percent,
                              st->coolant.state >= CAR_COOLANT_HIGH);
    }

    /* Qt：pageGear.visible = SettingsMgr.gearOnOff */
    if(st->gear_on && st->gear.valid) {
        lv_obj_remove_flag(ui->gear.root, LV_OBJ_FLAG_HIDDEN);
        ui_gear_apply(&ui->gear, st->gear.text);
    }
    else {
        lv_obj_add_flag(ui->gear.root, LV_OBJ_FLAG_HIDDEN);
    }

    if(st->mileage.valid) {
        ui_mileage_apply(&ui->odo, &st->mileage, mile);
        ui_mileage_apply(&ui->trip, &st->mileage, mile);
    }

    if(st->fuel.valid) {
        ui_range_apply(&ui->range, st->fuel.remaining_range_km, mile);
    }

    if(st->clock.valid) {
        ui_clock_apply(&ui->clock, &st->clock, st->clock.hour24);
    }

    /* Qt 用 SettingsMgr.outTemperature 控制整行显隐，缺省关闭 */
    if(st->outside_temp_on) {
        lv_obj_remove_flag(ui->outside_temp.root, LV_OBJ_FLAG_HIDDEN);
        ui_outside_temp_apply(&ui->outside_temp, &st->other_info,
                              st->units.fahrenheit);
    }
    else {
        lv_obj_add_flag(ui->outside_temp.root, LV_OBJ_FLAG_HIDDEN);
    }

    if(st->turn.valid) {
        ui_turn_signal_apply(&ui->turn_signal, &st->turn);
    }
    ui_small_door_set_right_hand_drive(&ui->mini_door, st->right_hand_drive);
    apply_card(ui, st);
    /* 巡航数值依赖 0x13，独立于警示灯帧，单独刷新 */
    ui_cruise_apply(&ui->cruise, st);

    /* Set 徽标：Qt visible = GlobalData.items.speedok，即 cruise_state bit1 */
    {
        bool set_shown = (st->cruise.cruise_state & 0x02U) != 0U;

        if(set_shown != ui->set_badge_shown) {
            ui->set_badge_shown = set_shown;

            if(set_shown) {
                lv_obj_remove_flag(ui->set_badge, LV_OBJ_FLAG_HIDDEN);
            }
            else {
                lv_obj_add_flag(ui->set_badge, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    /* ECO 指示：Qt show = GlobalData.items.ecoEnable && SettingsMgr.ecoIndicator */
    // if(st->eco.valid && st->eco.enabled && st->eco_indicator) {
    //     lv_obj_remove_flag(ui->eco_lamp, LV_OBJ_FLAG_HIDDEN);
    // }
    // else {
    //     lv_obj_add_flag(ui->eco_lamp, LV_OBJ_FLAG_HIDDEN);
    // }

        if(st->warnings.valid) {
        ui_lamp_row_apply(&ui->top_lamps, st);
        ui_lamp_group_apply(&s_left_lamps, st);
        ui_lamp_group_apply(&s_right_lamps, st);
        ui_lamp_group_apply(&s_bottom_lamps, st);
        ui_small_door_show(&ui->mini_door,
                           car_state_warning_level(st, 22U) != 0U);
    }

    /* 覆盖层优先级：车门 > 胎压 > 定速巡航 > 雷达；任一激活时隐藏中心卡片（Qt contentShow）
     * Qt：settingsPageOpen 时同时隐藏车门、胎压与雷达，并隐藏中心内容。 */
    {
        bool settings_open = ui_app_settings_is_open();

        ov_door_apply(&ui->ov_door, st, settings_open || st->factory_hide_door);
        ov_tire_apply(&ui->ov_tire, st,
                      ov_door_is_active(&ui->ov_door) || settings_open || st->factory_hide_tire,
                      ui_session_tire_event());
        ov_cruise_apply(&ui->ov_cruise, st,
                        ov_door_is_active(&ui->ov_door) ||
                        ov_tire_is_active(&ui->ov_tire));
        ov_radar_apply(&ui->ov_radar, st,
                       ov_door_is_active(&ui->ov_door) ||
                       ov_tire_is_active(&ui->ov_tire) ||
                       ov_cruise_is_active(&ui->ov_cruise) ||
                       settings_open);

        /* 提示层不参与互斥，可叠加在任何覆盖层之上 */
        /* Qt：通用提示面板 visible = !settingsPageOpen && !ismedia */
        ov_tips_set_obstructed(&ui->ov_tips,
                               settings_open || s1_media_visible(ui));
        ov_tips_apply(&ui->ov_tips, st, ov_door_is_active(&ui->ov_door));

        if(settings_open ||
           ov_door_is_active(&ui->ov_door) || ov_tire_is_active(&ui->ov_tire) ||
           ov_cruise_is_active(&ui->ov_cruise) || ov_radar_is_active(&ui->ov_radar)) {
            lv_obj_add_flag(ui->central_stack, LV_OBJ_FLAG_HIDDEN);
        }
        else {
            lv_obj_remove_flag(ui->central_stack, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

/*
 * 方向盘按键，与 Qt PageSubaruForester1.qml 的 onKeyPressed 一致：
 *   上 / 左 -> 上一张；下 / 右 -> 下一张
 * UI_KEY_PREV / UI_KEY_NEXT 保留给 PC 演示键盘
 */
static void s1_on_key(ui_node_t *self, const ui_key_event_t *evt)
{
    s1_page_t *ui = (s1_page_t *)self;

    if(evt == NULL || evt->pressed == 0U) {
        return;
    }

    switch(evt->code) {
    case UI_KEY_NEXT:
    case UI_KEY_DOWN:
    case UI_KEY_RIGHT:
        card_step(ui, 1);
        break;
    case UI_KEY_PREV:
    case UI_KEY_UP:
    case UI_KEY_LEFT:
        card_step(ui, -1);
        break;
    default: return;
    }
    const car_state_t *st = ui_app_current_state();
    if(st) apply_card(ui, st);
}

/* PC 演示：媒体数据由 main.c 注入，板端不会走这里 */
static void s1_demo_media(ui_node_t *self, uint8_t mode, const char *title,
                          const char *line1, const char *line2)
{
    s1_page_t *ui = (s1_page_t *)self;

    if(!ensure_card(ui, CARD_MUSIC)) return;
    music_card_demo_set(&ui->music, mode, title, line1, line2);
}

static void s1_demo_connect(ui_node_t *self, uint8_t state,
                            const char *mode_text, const char *bt_name)
{
    s1_page_t *ui = (s1_page_t *)self;

    if(!ensure_card(ui, CARD_CONNECT)) return;
    connect_card_demo_set(&ui->connect, state, mode_text, bt_name);
}

const ui_node_vtbl_t page_subaru_forester1_vtbl = {
    .size = sizeof(s1_page_t),
    .create = s1_create,
    .destroy = s1_destroy,
    .apply = s1_apply,
    .on_show = NULL,
    .on_hide = NULL,
    .on_key = s1_on_key,
    .on_demo_media = s1_demo_media,
    .on_demo_connect = s1_demo_connect,
};
