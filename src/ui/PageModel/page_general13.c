/* GeneralUi13, using the 1920 x 720 coordinates of the Qt page. */
#include "general_cluster.h"
#include "general13_lamps.inc"
#include <stdio.h>
#include <string.h>

#define FACE(name) UI_IMG("General13/" name ".png")
enum { RADIUS = 330, SWEEP_TENTHS = 2400, RPM_MAX = 8000 };

typedef struct {
    ui_dial_band_t band;
    lv_obj_t *needle, *ticks[10], *value, *unit;
    int divisions, shown, target, highlight;// 分度数、当前显示角度、目标角度、当前高亮刻度
} dial13_t;

typedef struct {
    general_cluster_t cluster;
    ui_lamp_t lamps[ARRAY_COUNT(lamp_positions)];
    dial13_t rpm, speed;
    lv_obj_t *parked, *lane, *car;
    bool mile;
} general13_t;

static void draw_position(void *data, int32_t position)
{
    dial13_t *dial = data;
    if(position == dial->shown) return;
    dial->shown = position;
    lv_image_set_rotation(dial->needle, position - 1200);
    ui_dial_band_set_rotation(&dial->band, position - 1200);
    int nearest = (position * dial->divisions + SWEEP_TENTHS / 2) / SWEEP_TENTHS;
    int delta = LV_ABS(position * dial->divisions - nearest * SWEEP_TENTHS);
    int threshold = dial->divisions == 8 && nearest == 8 ? 3 * SWEEP_TENTHS / 10 : SWEEP_TENTHS / 5;
    int highlight = delta <= threshold ? nearest : -1;
    if(dial->highlight != highlight) {
        if(dial->highlight >= 0) lv_obj_set_style_transform_scale(dial->ticks[dial->highlight], 256, 0);
        if(highlight >= 0) lv_obj_set_style_transform_scale(dial->ticks[highlight], 333, 0);
        dial->highlight = highlight;
    }
}

static void set_target(dial13_t *dial, int target, bool sweeping)
{
    if(dial->target == target) return;
    dial->target = target;
    if(sweeping) return;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, dial);
    lv_anim_set_exec_cb(&anim, draw_position);
    lv_anim_set_values(&anim, dial->shown, target);
    lv_anim_set_duration(&anim, 100);
    lv_anim_start(&anim);
}

static void sweep(void *data, int32_t progress)
{
    general13_t *ui = data;
    draw_position(&ui->rpm, ui_dial_sweep_value(progress, SWEEP_TENTHS, ui->rpm.target));
    draw_position(&ui->speed, ui_dial_sweep_value(progress, SWEEP_TENTHS, ui->speed.target));
}


static void create_dial(dial13_t *dial, lv_obj_t *page, int x, bool speed)
{
    lv_obj_t *face = cluster_container(page, x, 72, 660, 660);
    cluster_image(face, speed ? FACE("speed") : FACE("rotate"), 0, 0);
    lv_obj_t *band = cluster_container(face, 0, 0, 660, 660);
    ui_dial_band_init(&dial->band, band, RADIUS - 1, 20, -120, 120, lv_color_hex(0x004a6b));
    cluster_image(face, speed ? FACE("speed03") : FACE("rotate03"), 0, 0);
    dial->divisions = speed ? 9 : 8;
    dial->highlight = -1;
    dial->shown = -1;
    const lv_font_t *font = speed ? UI_TEXT(40) : UI_TEXT(62);
    for(int i = 0; i <= dial->divisions; ++i) {
        int angle = -120 + (i * 240 + dial->divisions / 2) / dial->divisions;
        int cx = RADIUS + 260 * lv_trigo_sin(angle) / LV_TRIGO_SIN_MAX;
        int cy = RADIUS - 260 * lv_trigo_cos(angle) / LV_TRIGO_SIN_MAX;
        char text[8];
        snprintf(text, sizeof(text), "%d", speed ? i * 30 : i);
        lv_obj_t *tick = cluster_label(face, text, cx - 55, cy - font->line_height / 2, 110, font);
        dial->ticks[i] = tick;
        lv_obj_set_style_transform_pivot_x(tick, 55, 0);
        lv_obj_set_style_transform_pivot_y(tick, font->line_height / 2, 0);
        if(!speed && i >= 7) lv_obj_set_style_text_color(tick, lv_color_hex(0xff2020), 0);
    }
    /* Original 660px pointer cropped to its 6 x 136 nontransparent rectangle. */
    dial->needle = cluster_image(face, FACE("point"), 327, 9);
    lv_image_set_pivot(dial->needle, 3, 321);
    dial->value = cluster_label(face, "--", 190, 310 - UI_TEXT(64)->line_height / 2, 280, UI_TEXT(64));
    lv_obj_set_style_transform_pivot_x(dial->value, 140, 0);
    lv_obj_set_style_transform_pivot_y(dial->value, UI_TEXT(64)->line_height / 2, 0);
    lv_obj_set_style_transform_scale(dial->value, 440, 0);
    dial->unit = cluster_label(face, speed ? "km/h" : "x1000/min", 190, 360, 280, UI_TEXT(24));
    draw_position(dial, 0);
}

static void create_face(general_cluster_t *cluster)
{
    general13_t *ui = (general13_t *)cluster;
    lv_obj_t *page = cluster->normal;
    cluster_image(page, G("02"), 613, 396);
    cluster_create_mode_background(cluster);
    /* 在每个正片叠底图层下保留未着色蒙版可见。 */
    cluster_image(page, FACE("left"), 0, 0);
    cluster_image(page, FACE("right"), 1725, 0);
    cluster_image(page, FACE("glow"), 709, 298);
    cluster->tints[0] = cluster_image(page, FACE("left"), 0, 0);
    cluster->tints[1] = cluster_image(page, FACE("right"), 1725, 0);
    cluster->tints[2] = cluster_image(page, FACE("glow"), 709, 298);
    cluster->color = 0x004a6b;
    for(size_t i = 0; i < ARRAY_COUNT(cluster->tints); ++i) {
        lv_obj_set_style_image_recolor(cluster->tints[i], lv_color_hex(cluster->color), 0);
        lv_obj_set_style_image_recolor_opa(cluster->tints[i], LV_OPA_COVER, 0);
    }
    lv_obj_set_style_image_recolor_opa(cluster->tints[2], LV_OPA_70, 0);
    lv_obj_t *road = cluster_container(page, 667, 200, 586, 520);
    cluster->cards[CARD_NAV] = road;
    ui->parked = cluster_image(road, G("forester"), 105, 120);
    ui->lane = cluster_image(road, G("lane_0"), 33, 193);
    ui->car = cluster_image(road, G("lead_car"), 193, 308);
    lv_image_set_scale(ui->car, 310);
    lv_obj_add_flag(ui->lane, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->car, LV_OBJ_FLAG_HIDDEN);
    create_dial(&ui->rpm, page, 41, false);
    create_dial(&ui->speed, page, 1219, true);
    cluster->mode_label = cluster_label(page, "", 1429, 547, 240, UI_TEXT(24));
}

static void apply_color(general_cluster_t *cluster, lv_color_t color)
{
    general13_t *ui = (general13_t *)cluster;
    ui->speed.band.color = ui->rpm.band.color = color;
    lv_obj_invalidate(ui->rpm.band.surface);
    lv_obj_invalidate(ui->speed.band.surface);
}

static void apply_face(general_cluster_t *cluster, const car_state_t *st, bool mile)
{
    general13_t *ui = (general13_t *)cluster;
    if(ui->mile != mile) {
        ui->mile = mile;
        for(int i = 0; i <= ui->speed.divisions; ++i)
            lv_label_set_text_fmt(ui->speed.ticks[i], "%d", i * (mile ? 20 : 30));
        cluster_set_text(ui->speed.unit, mile ? "mph" : "km/h");
    }
    lv_obj_set_flag(ui->speed.value, LV_OBJ_FLAG_HIDDEN, !st->digital_speed_on);
    lv_obj_set_flag(ui->speed.unit, LV_OBJ_FLAG_HIDDEN, !st->digital_speed_on);
    if(st->speed_rpm.valid) {
        unsigned kph = st->speed_rpm.speed_kph;
        unsigned speed = mile ? (unsigned)(kph * 0.621371 + 0.5) : kph;
        unsigned rpm = st->speed_rpm.engine_rpm;
        unsigned max_speed = mile ? 180 : 270;
        char text[16];
        snprintf(text, sizeof(text), "%u", speed);
        cluster_set_text(ui->speed.value, text);
        snprintf(text, sizeof(text), "%u.%u", (rpm + 50) / 1000, (rpm + 50) / 100 % 10);
        cluster_set_text(ui->rpm.value, text);
        set_target(&ui->rpm, (LV_MIN(rpm, RPM_MAX) * SWEEP_TENTHS + RPM_MAX / 2) / RPM_MAX, cluster->sweep.active);
        set_target(&ui->speed, (LV_MIN(speed, max_speed) * SWEEP_TENTHS + max_speed / 2) / max_speed, cluster->sweep.active);
    }
}

static void apply_nav(general_cluster_t *cluster, const car_state_t *st)
{
    if(cluster->blocked || cluster->projecting) return;
    general13_t *ui = (general13_t *)cluster;
    bool driving = st->gear.valid && st->gear.text[0] && !strchr("PRN", st->gear.text[0]);
    lv_obj_set_flag(ui->parked, LV_OBJ_FLAG_HIDDEN, driving);
    lv_obj_set_flag(ui->lane, LV_OBJ_FLAG_HIDDEN, !driving);
    lv_obj_set_flag(ui->car, LV_OBJ_FLAG_HIDDEN, !driving);
    if(driving) {
        static const char *const frames[] = {G("lane_0"), G("lane_1"), G("lane_2"), G("lane_3")};
        unsigned frame = st->speed_rpm.valid && st->speed_rpm.speed_kph ? lv_tick_get() / 100 % 4 : 0;
        cluster_set_image(ui->lane, frames[frame]);
    }
}

static void destroy_face(general_cluster_t *cluster)
{
    general13_t *ui = (general13_t *)cluster;
    lv_anim_delete(&ui->rpm, draw_position);
    lv_anim_delete(&ui->speed, draw_position);
}

/* 导航卡使用本主题的车道场景。 */
static const cluster_card_t cards[] = {
    CARD_NAV, CARD_TIRE, CARD_SHORT_TERM, CARD_INSTANT, CARD_ECO, CARD_CONNECT
};
static const cluster_panel_t panel = {
    .gear = {1350, 445}, .four_low = {1032, 100}, .overspeed = {1668, 412},
    .projection_cruise = {1760, 508}, .projection_four_low = {1227, 640},
    .clock_in_projection = true,
};
static const cluster_layout_t layout = {
    .panel = &panel,
    .lamps = lamp_positions, .lamp_count = ARRAY_COUNT(lamp_positions),
    .cards = cards, .card_count = ARRAY_COUNT(cards),
    .card = {657, 203}, .clock = {920, 54}, .temperature = {535, 55},
    .left_turn = {635, 54}, .right_turn = {1231, 54}, .small_door = {1157, 45},
    .cruise = {1518, 177},
    .create_face = create_face, .apply_color = apply_color, .apply_face = apply_face,
    .apply_nav = apply_nav, .sweep = sweep, .destroy_face = destroy_face,
};

static bool create(ui_node_t *node, lv_obj_t *parent)
{
    general13_t *ui = (general13_t *)node;
    return cluster_create(&ui->cluster, parent, &layout, ui->lamps);
}

const ui_node_vtbl_t page_general13_vtbl = {
    .has_digital_speed_setting = true,
    .size = sizeof(general13_t), .create = create, .apply = cluster_apply,
    .destroy = cluster_destroy, .on_key = cluster_key,
    .on_demo_connect = cluster_demo_connect,
};
