/* Violet Twin, 1920 x 720. */
#include "general_cluster.h"
#include "ui/ui_assets.h"
#include "ui/ComControl/ui_range.h"
#include "ui/ComControl/ui_lamp_row.h"
#include "ui/ComControl/ui_lamp_group.h"
#include "src/misc/lv_area_private.h"
#include <stdio.h>
#include <string.h>
#include "violet_numerals.inc"

/* 车身、运动条带和灯光共用 814 × 509 的导航卡坐标。 */
enum { CAR_CYCLE_MS = 600, CAR_CLIP_W = 814, CAR_CLIP_H = 509, NAV_Y = 69 };
static const struct {
    const char *path;
    int16_t x, y;
} s_car_layers[] = {
#include "forester_motion.inc"
    {UI_IMG("VioletTwin/position.png"), 464, 123},
    {UI_IMG("VioletTwin/turn-left.png"), 470, 152},
    {UI_IMG("VioletTwin/turn-right.png"), 598, 128},
};
enum {
    CAR_LAYER_COUNT = sizeof(s_car_layers) / sizeof(s_car_layers[0]),
    CAR_WIDTH_LAMP = CAR_LAYER_COUNT - 3, CAR_TURN_LEFT, CAR_TURN_RIGHT
};

enum {
    DIAL_SIZE = 660, RADIUS = DIAL_SIZE / 2,
    /* Extra clearance for the two upper bevels, in 1920 x 720 design pixels. */
    DIAL_INSET_X = 40, DIAL_DROP_Y = 20,
    DIAL_SIDE_MARGIN = 16 + DIAL_INSET_X
};
typedef struct {
    ui_dial_t dial;
    lv_obj_t *value, *unit, *ticks[9], *level, *level_value, *level_icon;
    int shown, percent, lit_width;
    bool fuel, alert;
} violet_dial_t;

#include "violet_twin_lamps.inc"

typedef struct {
    general_cluster_t cluster;
    violet_dial_t speed, rotate;
    lv_image_dsc_t needle;
    int32_t live_speed, live_rpm;
    bool mile;
    lv_obj_t *gear_strip, *set_badge;
    ui_range_t range;
    ui_lamp_row_t top_lamps;
    lv_obj_t *car_layers[CAR_LAYER_COUNT];
    uint8_t car_frame;
    bool right_hand_drive, car_running;
    uint32_t car_frame_tick;
} violet_page_t;

static lv_obj_t *dial_label(ui_dial_t *dial, const char *text, int x, int y, const lv_font_t *font)
{
    lv_obj_t *label = ui_dial_add_text(dial, text, 0, 0, font);
    lv_obj_align(label, LV_ALIGN_CENTER, x, y);
    return label;
}

/* 每个百分比对应的裁剪宽度，依据各分段内 PNG 的可见区域选定。 */
static const uint16_t level_width_by_percent[101] = {
    0, 33, 35, 37, 39, 41, 43, 45, 46, 48,
    52, 57, 59, 61, 63, 65, 67, 69, 71, 73,
    77, 82, 84, 86, 88, 89, 91, 93, 95, 97,
    102, 107, 109, 111, 113, 115, 117, 119, 121, 123,
    127, 132, 134, 136, 138, 140, 142, 144, 146, 148,
    152, 157, 159, 161, 163, 165, 167, 169, 171, 173,
    178, 183, 185, 187, 189, 191, 193, 195, 197, 199,
    203, 208, 210, 212, 214, 216, 218, 220, 222, 224,
    228, 233, 234, 236, 238, 240, 242, 244, 246, 248,
    252, 257, 259, 260, 262, 264, 266, 268, 270, 272,
    300
};

static void draw_level(lv_event_t *ev)
{
    violet_dial_t *v = lv_event_get_user_data(ev);
    if(v->lit_width == 0) return;

    lv_area_t bounds;
    lv_obj_get_coords(v->level, &bounds);
    lv_area_t lit = bounds;
    lv_area_set_width(&lit, v->lit_width);
    lv_layer_t *layer = lv_event_get_layer(ev);
    lv_area_t saved_clip = layer->_clip_area;
    lv_area_t clip;
    if(!lv_area_intersect(&clip, &saved_clip, &lit)) return;

    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = v->fuel ? UI_IMG("VioletTwin/level-fuel.png") : UI_IMG("VioletTwin/level-coolant.png");
    if(v->alert) {
        image.recolor = lv_color_hex(0xff514e);
        image.recolor_opa = LV_OPA_COVER;
    }
    layer->_clip_area = clip;
    lv_draw_image(layer, &image, &bounds);
    layer->_clip_area = saved_clip;
}

static void create_dial(violet_dial_t *v, lv_obj_t *parent, int x, bool speed,
                        lv_image_dsc_t *needle)
{
    ui_dial_t *dial = &v->dial;
    v->fuel = speed;
    v->shown = -1;
    v->percent = -1;
    ui_dial_create(dial, parent, x, 18 + DIAL_DROP_Y, DIAL_SIZE,
                   speed ? "VioletTwin/dial.png" : "VioletTwin/tach.png", needle,
                   115, 35, 215, 295, -1200);
    /* The face covers the crescent below zero while the needle starts its sweep. */
    cluster_image(dial->root, UI_IMG("VioletTwin/zero-stop.png"), 85, 433);
    for(int i = 0; i <= 8; ++i) {
        int angle = -120 + i * 30;
        char text[8];
        snprintf(text, sizeof(text), "%d", speed ? i * 30 : i);
        v->ticks[i] = dial_label(dial, text, 250 * lv_trigo_sin(angle) / LV_TRIGO_SIN_MAX,
                                 -250 * lv_trigo_cos(angle) / LV_TRIGO_SIN_MAX, &violet_oblique_34);
        if(speed ? (i >= 4 && i <= 6) : i >= 7)
            lv_obj_set_style_text_color(v->ticks[i], lv_color_hex(0xff655e), 0);
    }
    v->value = dial_label(dial, "--", 0, -2, &violet_oblique_68);
    v->unit = dial_label(dial, speed ? "km/h" : "RPMx", speed ? 0 : -37, 134, &violet_oblique_34);
    if(!speed) {
        lv_obj_t *multiplier = dial_label(dial, "1000", 41, 134, &violet_oblique_34);
        lv_obj_set_style_text_color(multiplier, lv_color_hex(0x668fff), 0);
    }
    lv_obj_set_style_text_color(v->unit, lv_color_hex(0xddd0ed), 0);
    v->level_icon = cluster_image(dial->root, speed ? UI_IMG("WarnIcon/left_fuel_white.png")
                                                : UI_IMG("WarnIcon/water_white.png"), 0, 0);
    lv_obj_align(v->level_icon, LV_ALIGN_CENTER, 0, 212);
    v->level_value = dial_label(dial, "--", 0, 265, &violet_oblique_34);
    lv_obj_set_style_image_recolor(v->level_icon, lv_color_hex(0xeab749), 0);
    lv_obj_set_style_image_recolor_opa(v->level_icon, LV_OPA_COVER, 0);
    dial_label(dial, speed ? "E" : "C", -118, 236, &violet_oblique_34);
    dial_label(dial, speed ? "F" : "H", 118, 236, &violet_oblique_34);
    v->level = cluster_image(dial->root, UI_IMG("VioletTwin/level-base.png"), RADIUS - 150, RADIUS + 247);
    lv_obj_add_event_cb(v->level, draw_level, LV_EVENT_DRAW_MAIN_END, v);
}

static void set_level(violet_dial_t *dial, int percent, bool alert)
{
    percent = LV_CLAMP(0, percent, 100);
    if(dial->percent == percent && dial->alert == alert) return;
    if(dial->fuel && dial->percent != percent) {
        lv_label_set_text_fmt(dial->level_value, "%d%%", percent);
    }
    int width = level_width_by_percent[percent];
    int first = dial->alert != alert ? 0 : LV_MIN(dial->lit_width, width);
    int end = LV_MAX(dial->lit_width, width);
    if(first < end) {
        lv_area_t dirty;
        lv_obj_get_coords(dial->level, &dirty);
        dirty.x2 = dirty.x1 + end - 1;
        dirty.x1 += first;
        lv_obj_invalidate_area(dial->level, &dirty);
    }
    dial->lit_width = width;
    dial->percent = percent;
    if(dial->alert != alert)
        lv_obj_set_style_image_recolor(dial->level_icon, lv_color_hex(alert ? 0xff514e : 0xeab749), 0);
    dial->alert = alert;
}

static void set_coolant(violet_dial_t *dial, const car_coolant_t *coolant)
{
    set_level(dial, coolant->percent, coolant->state >= CAR_COOLANT_HIGH);
    char text[12];
    switch(coolant->display) {
       case CAR_COOLANT_SHOW_VALUE:
            snprintf(text, sizeof(text), "%d%%", dial->percent);
            break;
        case CAR_COOLANT_SHOW_HIDDEN: text[0] = '\0'; break;
        case CAR_COOLANT_SHOW_ERROR: snprintf(text, sizeof(text), "ERR"); break;
        default: snprintf(text, sizeof(text), "--"); break;
    }
    cluster_set_text(dial->level_value, text);
}

static void set_number(violet_dial_t *dial, int value)
{
    if(dial->shown == value) return;
    dial->shown = value;
    if(dial->fuel || value % 10 == 0)
        lv_label_set_text_fmt(dial->value, "%d", dial->fuel ? value : value / 10);
    else
        lv_label_set_text_fmt(dial->value, "%d.%d", value / 10, value % 10);
}

static void car_view_show_frame(violet_page_t *ui, uint8_t frame)
{
    if(frame == ui->car_frame) return;
    for(unsigned i = 1; i < CAR_WIDTH_LAMP; ++i) {
        lv_obj_t *strip = ui->car_layers[i];
        int32_t height = lv_image_get_src_height(strip) / (int32_t)CAR_FRAME_COUNT;
        lv_image_set_offset_y(strip, -height * frame);
    }
    ui->car_frame = frame;
}

static lv_obj_t *create_nav(general_cluster_t *cluster, lv_obj_t *parent)
{
    violet_page_t *ui = (violet_page_t *)cluster;
    lv_obj_t *clip = cluster_container(parent, 0, 0, CAR_CLIP_W, CAR_CLIP_H);
    for(unsigned i = 0; i < CAR_LAYER_COUNT; ++i) {
        lv_obj_t *image = cluster_image(clip, s_car_layers[i].path,
                                        s_car_layers[i].x, NAV_Y + s_car_layers[i].y);
        ui->car_layers[i] = image;
        if(i > 0 && i < CAR_WIDTH_LAMP) {
            lv_image_set_inner_align(image, LV_IMAGE_ALIGN_TOP_LEFT);
            lv_obj_set_size(image, lv_image_get_src_width(image),
                            lv_image_get_src_height(image) / (int32_t)CAR_FRAME_COUNT);
        }
    }
    lv_obj_add_flag(ui->car_layers[CAR_WIDTH_LAMP], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->car_layers[CAR_TURN_LEFT], LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->car_layers[CAR_TURN_RIGHT], LV_OBJ_FLAG_HIDDEN);
    return clip;
}

static void apply_nav(general_cluster_t *cluster, const car_state_t *st)
{
    violet_page_t *ui = (violet_page_t *)cluster;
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
                               NAV_Y + s_car_layers[i].y);
            }
            else {
                applied = false;
            }
        }
        if(applied) ui->right_hand_drive = st->right_hand_drive;
    }

    if(st->speed_rpm.valid && st->speed_rpm.speed_kph > 0U &&
       st->gear.valid && st->gear.text[0] != 'P' && st->gear.text[0] != 'p') {
        if(!ui->car_running) {
            ui->car_running = true;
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
        ui->car_running = false;
    }

    if(st->warnings.valid)
        lv_obj_set_flag(ui->car_layers[CAR_WIDTH_LAMP], LV_OBJ_FLAG_HIDDEN,
                        car_state_warning_level(st, 12U) == 0U);
    /* 与本帧顶部转向箭头共用闪烁相位，右舵时车模已经镜像。 */
    if(st->turn.valid) {
        const ui_turn_signal_t *turns = &cluster->turns;
        lv_obj_set_flag(ui->car_layers[CAR_TURN_LEFT], LV_OBJ_FLAG_HIDDEN,
                        ui_lamp_get_state(st->right_hand_drive ? &turns->right : &turns->left) != UI_LAMP_ON);
        lv_obj_set_flag(ui->car_layers[CAR_TURN_RIGHT], LV_OBJ_FLAG_HIDDEN,
                        ui_lamp_get_state(st->right_hand_drive ? &turns->left : &turns->right) != UI_LAMP_ON);
    }
}

static void sweep_needles(void *data, int32_t progress)
{
    violet_page_t *ui = data;
    int max_speed = ui->mile ? 160 : 240;
    int speed_angle = LV_MIN(ui->live_speed, max_speed) * 2400 / max_speed;
    int rpm_angle = LV_MIN(ui->live_rpm, 8000) * 2400 / 8000;
    ui_dial_set_angle(&ui->speed.dial, ui_dial_sweep_value(progress, 2400, speed_angle) - 1200);
    ui_dial_set_angle(&ui->rotate.dial, ui_dial_sweep_value(progress, 2400, rpm_angle) - 1200);
}

static void create_gear_strip(violet_page_t *ui, lv_obj_t *page)
{
    ui->gear_strip = cluster_container(page, 842, 648, 236, 56);
    lv_obj_add_flag(ui->gear_strip, LV_OBJ_FLAG_HIDDEN);
    for(int i = 0; i < 4; ++i) {
        lv_obj_t *label = lv_label_create(ui->gear_strip);
        lv_label_set_text_fmt(label, "%c", "PRND"[i]);
        lv_obj_set_style_text_font(label, UI_TEXT(36), 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0x807789), 0);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 15 + 58 * i, 0);
    }
    ui_gear_create(&ui->cluster.gear, ui->gear_strip, 0, 0, 56, UI_TEXT(36));
    lv_obj_set_style_border_width(ui->cluster.gear.root, 2, 0);
    lv_obj_set_style_border_color(ui->cluster.gear.root, lv_color_hex(0xc291ff), 0);
    lv_obj_set_style_bg_color(ui->cluster.gear.root, lv_color_hex(0x21182e), 0);
    lv_obj_set_style_bg_opa(ui->cluster.gear.root, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui->cluster.gear.root, 7, 0);
}

static void create_face(general_cluster_t *cluster)
{
    violet_page_t *ui = (violet_page_t *)cluster;
    lv_obj_t *page = cluster->normal;
    cluster->color = cluster->layout->fallback_color;
    cluster_image(page, UI_IMG("VioletTwin/center.png"), 410, 0);
    cluster_create_mode_background(cluster);
    /* 车模和后续按需创建的卡片始终位于表盘边框下方。 */
    cluster_create_card_stack(cluster, CAR_CLIP_W, CAR_CLIP_H);
    create_dial(&ui->speed, page, DIAL_SIDE_MARGIN, true, &ui->needle);
    create_dial(&ui->rotate, page, UI_DESIGN_W - DIAL_SIDE_MARGIN - DIAL_SIZE, false, &ui->needle);

    ui->speed.dial.sweep = &cluster->sweep;
    ui->rotate.dial.sweep = &cluster->sweep;

    ui->set_badge = cluster_container(page, 1140, 583, 64, 36);
    lv_obj_set_style_bg_color(ui->set_badge, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(ui->set_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui->set_badge, 6, 0);

    lv_obj_t *set_label = lv_label_create(ui->set_badge);
    lv_label_set_text(set_label, "set");
    lv_obj_set_style_text_color(set_label, lv_color_black(), 0);
    lv_obj_set_style_text_font(set_label, UI_TEXT_BOLD(28), 0);
    lv_obj_center(set_label);
    lv_obj_add_flag(ui->set_badge, LV_OBJ_FLAG_HIDDEN);

    ui_lamp_group_create(&s_left_lamps, page, s_left_lamp_items, ARRAY_COUNT(s_left_lamp_items));
    ui_lamp_group_create(&s_right_lamps, page, s_right_lamp_items, ARRAY_COUNT(s_right_lamp_items));
    ui_lamp_group_create(&s_bottom_lamps, page, s_bottom_lamp_items, ARRAY_COUNT(s_bottom_lamp_items));
    ui_lamp_row_create(&ui->top_lamps, page, 710, 4, 64, s_top_lamps, ARRAY_COUNT(s_top_lamps));

    create_gear_strip(ui, page);
    lv_obj_t *travel = ui_blank_container(page);
    lv_obj_set_size(travel, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(travel, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(travel, 28, 0);
    lv_obj_align(travel, LV_ALIGN_TOP_MID, 0, 110);
    ui_mileage_create(&cluster->odo, travel, 0, 0, UI_MILEAGE_ODO, UI_TEXT(22));
    ui_range_create(&ui->range, travel, 0, 0, UI_TEXT(22));
    ui_mileage_create(&cluster->trip, travel, 0, 0, UI_MILEAGE_TRIP, UI_TEXT(22));
}

static void apply_color(general_cluster_t *cluster, lv_color_t color)
{
    violet_page_t *ui = (violet_page_t *)cluster;
    lv_obj_set_style_image_recolor(ui->speed.dial.needle, color, 0);
    lv_obj_set_style_image_recolor(ui->rotate.dial.needle, color, 0);
    lv_obj_set_style_image_recolor_opa(ui->speed.dial.needle, LV_OPA_20, 0);
    lv_obj_set_style_image_recolor_opa(ui->rotate.dial.needle, LV_OPA_20, 0);
}

static void apply_face(general_cluster_t *cluster, const car_state_t *st, bool mile)
{
    violet_page_t *ui = (violet_page_t *)cluster;
    if(ui->mile != mile) {
        ui->mile = mile;
        for(int i = 0; i <= 8; ++i)
            lv_label_set_text_fmt(ui->speed.ticks[i], "%d", i * (mile ? 20 : 30));
        lv_label_set_text(ui->speed.unit, mile ? "mph" : "km/h");
    }
    lv_obj_set_flag(ui->speed.value, LV_OBJ_FLAG_HIDDEN, !st->digital_speed_on);
    if(st->speed_rpm.valid) {
        ui->live_speed = mile ? (st->speed_rpm.speed_kph * 6214U + 5000U) / 10000U
                              : st->speed_rpm.speed_kph;
        ui->live_rpm = st->speed_rpm.engine_rpm;
        set_number(&ui->speed, ui->live_speed);
        set_number(&ui->rotate, (ui->live_rpm + 50) / 100);
        if(!cluster->sweep.active) {
            lv_anim_refr_now();
            sweep_needles(ui, 2000);
        }
    }
    if(st->fuel.valid) {
        const char *icon = st->fuel.port_left ? UI_IMG("WarnIcon/left_fuel_white.png")
                                             : UI_IMG("WarnIcon/right_fuel_white.png");
        cluster_set_image(ui->speed.level_icon, icon);
        set_level(&ui->speed, st->fuel.percent, st->fuel.percent <= 25 || st->fuel.icon_state >= 2);
    }
    if(st->coolant.valid) set_coolant(&ui->rotate, &st->coolant);

    bool gear_visible = st->gear_on && st->gear.valid && st->gear.text[0];
    lv_obj_set_flag(ui->gear_strip, LV_OBJ_FLAG_HIDDEN, !gear_visible);
    if(gear_visible) {
        static const char letters[] = "PRND";
        const char *slot = strchr(letters, st->gear.text[0]);
        lv_obj_set_x(cluster->gear.root, 58 * (slot ? (int)(slot - letters) : 3));
    }

    if(st->fuel.valid) ui_range_apply(&ui->range, st->fuel.remaining_range_km, mile);
    lv_obj_set_flag(ui->set_badge, LV_OBJ_FLAG_HIDDEN, !(st->cruise.cruise_state & 2U));
    if(st->warnings.valid) {
        ui_lamp_row_apply(&ui->top_lamps, st);
        ui_lamp_group_apply(&s_left_lamps, st);
        ui_lamp_group_apply(&s_right_lamps, st);
        ui_lamp_group_apply(&s_bottom_lamps, st);
    }
}

static void destroy_face(general_cluster_t *cluster)
{
    violet_page_t *ui = (violet_page_t *)cluster;
    ui_assets_release_image(&ui->needle);
    for(size_t i = 0; i < ui->top_lamps.count; ++i) {
        ui_assets_release_image(&ui->top_lamps.items[i].dsc);
        ui_assets_release_image(&ui->top_lamps.items[i].dsc_alt);
    }
}

static const cluster_card_t cards[] = {
    CARD_NAV, CARD_TIRE, CARD_SHORT_TERM, CARD_INSTANT, CARD_ECO, CARD_CONNECT
};

static const cluster_layout_t layout = {
    .cards = cards, .card_count = ARRAY_COUNT(cards),
    .card = {553, 140}, .clock = {630, 653}, .temperature = {1190, 660},
    .left_turn = {572, 12}, .right_turn = {1294, 12}, .small_door = {1190, 4},
    .cruise = {1030, 9}, .info_font = &violet_oblique_34, .geely_cruise = true,
    .require_units_frame = true, .fallback_color = 0xa470ec,
    .create_face = create_face, .apply_color = apply_color, .apply_face = apply_face,
    .create_nav = create_nav, .apply_nav = apply_nav,
    .sweep = sweep_needles, .destroy_face = destroy_face,
};

static bool create(ui_node_t *node, lv_obj_t *parent)
{
    violet_page_t *ui = (violet_page_t *)node;
    if(!ui_assets_load_image(&ui->needle, "VioletTwin/needle.png")) return false;
    return cluster_create(&ui->cluster, parent, &layout, NULL);
}

const ui_node_vtbl_t page_violet_twin_vtbl = {
    .has_digital_speed_setting = true,
    .size = sizeof(violet_page_t), .create = create, .apply = cluster_apply,
    .destroy = cluster_destroy, .on_key = cluster_key,
    .on_demo_connect = cluster_demo_connect,
};
