#include "general_cluster.h"
#include <stdio.h>
#include <string.h>

#include "ui/PageModel/page_short_term.h"
#include "general12_lamps.inc"

typedef struct {
    general_cluster_t cluster; //通用框架
    ui_lamp_t lamps[ARRAY_COUNT(lamp_positions)];
    lv_obj_t *ring, *pointer, *ticks[9], *speed, *unit, *lead_car, *lane, *side_car;
    int side, shown_rpm, target_rpm;
    short_term_card_t short_term;// 小计里程
    instant_fuel_card_t side_instant;// 瞬时油耗
} general12_t;

static void set_rpm(void *data, int32_t rpm)
{
    general12_t *ui = data;
    if(ui->shown_rpm == rpm) return;
    ui->shown_rpm = rpm;
    lv_image_set_rotation(ui->pointer, -1200 + (rpm * 3 + 5) / 10);
    lv_arc_set_end_angle(ui->ring, (rpm * 3 + 50) / 100);
    for(int i = 0; i < 9; i++) {
        bool near = LV_ABS(rpm - i * 1000) <= 200 || (i == 8 && rpm >= 7700);
        int scale = near ? 333 : 256;
        if(lv_obj_get_style_transform_scale_x(ui->ticks[i], 0) != scale)
            lv_obj_set_style_transform_scale(ui->ticks[i], scale, 0);
    }
}

static void animate_rpm(general12_t *ui, int target)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, ui);
    lv_anim_set_exec_cb(&anim, set_rpm);
    lv_anim_set_values(&anim, ui->shown_rpm, target);
    lv_anim_set_duration(&anim, 120);
    lv_anim_start(&anim);
}

enum { RPM_MAX = 8000 };

static void sweep_rpm(void *data, int32_t progress)
{
    general12_t *ui = data;
    set_rpm(ui, ui_dial_sweep_value(progress, RPM_MAX, LV_MAX(ui->target_rpm, 0)));
}

static void create_dial(general_cluster_t *cluster)
{
    general12_t *ui = (general12_t *)cluster;
    lv_obj_t *page = ui->cluster.normal;
    /*base.png 是纯实色不透明黑色，已经由页面根节点绘制完成。 */
    cluster_image(page, G("m02"), 0, 132);
    cluster_image(page, G("m03"), 1305, 132);
    cluster_image(page, G("02"), 613, 396);
    cluster_create_mode_background(cluster);
    ui->cluster.tints[0] = cluster_image(page, G("m01"), 505, 132);
    ui->cluster.tints[1] = cluster_image(page, G("01"), 709, 303);
    cluster->color = 0x004a6b;
    for(unsigned i = 0; i < 2; ++i) {
        lv_obj_set_style_image_recolor(ui->cluster.tints[i], lv_color_hex(cluster->color), 0);
        lv_obj_set_style_image_recolor_opa(ui->cluster.tints[i], LV_OPA_COVER, 0);
    }
    lv_obj_t *dial = cluster_container(page, 590, 53, 740, 610);
    cluster_image(dial, G("03"), 0, 0);
    /* The arc is centered on the needle pivot (370, 368). */
    ui->ring = lv_arc_create(dial);
    lv_obj_remove_style_all(ui->ring);
    lv_obj_remove_flag(ui->ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_set_pos(ui->ring, 2, 0);
    lv_obj_set_size(ui->ring, 736, 736);
    lv_obj_set_style_arc_opa(ui->ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->ring, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_arc_width(ui->ring, 20, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(ui->ring, false, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ui->ring, lv_color_hex(cluster->color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(ui->ring, LV_OPA_60, LV_PART_INDICATOR);
    lv_arc_set_rotation(ui->ring, 150);
    lv_arc_set_angles(ui->ring, 0, 0);
    cluster_image(dial, G("04"), 0, 0);
    for(int i = 0; i < 9; ++i) {
        int a = -120 + 30 * i;
        int cx = 370 + 295 * lv_trigo_sin(a) / LV_TRIGO_SIN_MAX;
        int cy = 368 - 295 * lv_trigo_cos(a) / LV_TRIGO_SIN_MAX;
        char digit[] = {(char)('0' + i), 0};
        const lv_font_t *font = ui_font_get(UI_TYPE_FORGOTTEN, 62, false);
        ui->ticks[i] = cluster_label(dial, digit, cx - 43, cy - font->line_height / 2, 86, font);
        lv_obj_set_style_transform_pivot_x(ui->ticks[i], 43, 0);
        lv_obj_set_style_transform_pivot_y(ui->ticks[i], font->line_height / 2, 0);
        if(i >= 7) lv_obj_set_style_text_color(ui->ticks[i], lv_color_hex(0xff2020), 0);
    }
    ui->pointer = cluster_image(dial, G("06point"), 367, 9);
    lv_image_set_pivot(ui->pointer, 3, 359);
    ui->speed = cluster_label(dial, "--", 240, 157, 260, UI_TEXT(64));
    lv_obj_set_style_transform_pivot_x(ui->speed, 130, 0);
    lv_obj_set_style_transform_scale(ui->speed, 360, 0);
    ui->unit = cluster_label(dial, "-  km/h  -", 260, 258, 220, UI_TEXT(24));
    cluster_label(page, "x1000\n/min", 1306, 510, 91, UI_TEXT(24));
    ui->lane = cluster_image(page, G("lane_0"), 700, 389);
    lv_obj_add_flag(ui->lane, LV_OBJ_FLAG_HIDDEN);
    ui->lead_car = cluster_image(page, G("lead_car"), 860, 454);
    lv_obj_add_flag(ui->lead_car, LV_OBJ_FLAG_HIDDEN);
    ui->shown_rpm = -1;
    set_rpm(ui, 0);
    ui->target_rpm = -1;
    ui->cluster.mode_label = cluster_label(ui->cluster.normal, "", 1626, 245, 200, UI_GEELY(24));
    ui->side_car = cluster_image(ui->cluster.normal, G("forester"), 1446, 270);
}

static void show_side(general_cluster_t *cluster, int direction)
{
    general12_t *ui = (general12_t *)cluster;
    ui->side = (ui->side + direction + 3) % 3;
    if(ui->side == 1 && !ui->short_term.root) {
        short_term_card_create(&ui->short_term, ui->cluster.normal);
        lv_obj_set_pos(ui->short_term.root, 1305, 146);
        lv_obj_move_to_index(ui->short_term.root, lv_obj_get_index(ui->side_car) + 1);
    }
    if(ui->side == 2 && !ui->side_instant.root) {
        instant_fuel_card_create(&ui->side_instant, ui->cluster.normal);
        lv_obj_set_pos(ui->side_instant.root, 1305, 143);
        lv_obj_move_to_index(ui->side_instant.root, lv_obj_get_index(ui->side_car) + 1);
    }
    lv_obj_set_flag(ui->side_car, LV_OBJ_FLAG_HIDDEN, ui->side != 0);
    if(ui->short_term.root) lv_obj_set_flag(ui->short_term.root, LV_OBJ_FLAG_HIDDEN, ui->side != 1);
    if(ui->side_instant.root) lv_obj_set_flag(ui->side_instant.root, LV_OBJ_FLAG_HIDDEN, ui->side != 2);
}

static void apply_color(general_cluster_t *cluster, lv_color_t color)
{
    general12_t *ui = (general12_t *)cluster;
    lv_obj_set_style_arc_color(ui->ring, color, LV_PART_INDICATOR);
}

static void apply_face(general_cluster_t *cluster, const car_state_t *st, bool mile)
{
    general12_t *ui = (general12_t *)cluster;
    if(st->speed_rpm.valid) {
        char text[24];
        unsigned kph = st->speed_rpm.speed_kph;
        snprintf(text, sizeof(text), "%u", mile ? (unsigned)(kph * 0.621371 + .5) : kph);
        cluster_set_text(ui->speed, text);
        cluster_set_text(ui->unit, mile ? "-  mph  -" : "-  km/h  -");
        unsigned rpm = st->speed_rpm.engine_rpm;
        int target = LV_MIN(rpm, (unsigned)RPM_MAX);
        if(ui->target_rpm != target) {
            if(!ui->cluster.sweep.active) {
                if(ui->target_rpm < 0) set_rpm(ui, target);
                else animate_rpm(ui, target);
            }
            ui->target_rpm = target;
        }
    }
    bool driving = st->gear.valid && st->gear.text[0] && !strchr("PRN", st->gear.text[0]);
    lv_obj_set_flag(ui->lead_car, LV_OBJ_FLAG_HIDDEN, !driving || ui->cluster.blocked);
    lv_obj_set_flag(ui->lane, LV_OBJ_FLAG_HIDDEN, !driving || ui->cluster.blocked);
    if(driving && !ui->cluster.blocked && !ui->cluster.projecting) {
        static const char *const frames[] = {G("lane_0"), G("lane_1"), G("lane_2"), G("lane_3")};
        unsigned frame = st->speed_rpm.valid && st->speed_rpm.speed_kph ? (lv_tick_get() / 100U) % 4U : 0U;
        cluster_set_image(ui->lane, frames[frame]);
    }
    if(ui->side == 1) short_term_card_apply(&ui->short_term, st);
    if(ui->side == 2) instant_fuel_card_apply(&ui->side_instant, st);
}

static void destroy_face(general_cluster_t *cluster)
{
    lv_anim_delete(cluster, NULL);
}

/* 本样式没有导航卡：CARD_NAV 不在轮播里，设置里关掉第 0 张对它无影响 */
static const cluster_card_t cards[] = {
    CARD_TIRE, CARD_SHORT_TERM, CARD_INSTANT, CARD_ECO, CARD_CONNECT
};
static const cluster_panel_t panel = {
    .gear = {710, 377}, .four_low = {1777, 150}, .overspeed = {1060, 283},
    .projection_cruise = {1080, 50}, .projection_four_low = {1227, 648},
};
static const cluster_layout_t layout = {
    .panel = &panel,
    .lamps = lamp_positions, .lamp_count = ARRAY_COUNT(lamp_positions),
    .cards = cards, .card_count = ARRAY_COUNT(cards),
    .card = {24, 151}, .clock = {1318, 92}, .temperature = {515, 92},
    .left_turn = {660, 50}, .right_turn = {1206, 50}, .small_door = {97, 567},
    .cruise = {1140, 480},
    .create_face = create_dial, .apply_color = apply_color, .apply_face = apply_face, .sweep = sweep_rpm,
    .destroy_face = destroy_face, .side_key = show_side,
};

static bool create(ui_node_t *node, lv_obj_t *parent)
{
    general12_t *ui = (general12_t *)node;
    return cluster_create(&ui->cluster, parent, &layout, ui->lamps);
}

const ui_node_vtbl_t page_general12_vtbl = {
    .size = sizeof(general12_t), .create = create, .apply = cluster_apply,
    .destroy = cluster_destroy, .on_key = cluster_key,
    .on_demo_connect = cluster_demo_connect,
};
