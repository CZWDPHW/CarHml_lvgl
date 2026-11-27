/* GeneralUi12.qml in the Forester style list. All coordinates use its 1920x720 stage. */
#include "ui/PageModel/page_model.h"
#include "ui/PageModel/page_itinerary.h"
#include "ui/PageModel/page_tire.h"
#include "ui/PageModel/page_connect.h"
#include "ui/PageModel/page_instant_fuel.h"
#include "ui/PageModel/page_short_term.h"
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
#include <stdio.h>
#include <string.h>

#include "general12_lamps.inc"
#include "ui/ui_assets.h"
#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

enum { AVG_SPEED, AVG_FUEL, RANGE, INSTANT, TIRE, CONNECT, CARD_COUNT };
typedef struct {
    ui_node_t base;
    lv_obj_t *normal, *projection, *mode_bg, *tints[2];
    lv_obj_t *ring, *pointer, *ticks[9], *speed, *unit, *lead_car, *lane, *mode_label, *four_low;
    ui_dial_sweep_t sweep;
    lv_obj_t *water_clip, *fuel_clip, *water_icon, *fuel_icon, *overspeed;
    lv_obj_t *proj_bg[2], *proj_speed, *proj_unit, *proj_rpm, *proj_gear;
    lv_obj_t *cards[CARD_COUNT], *values[3], *side_car;
    uint32_t mask, color;
    int selected, side, shown_rpm, target_rpm;
    const char *mode_image;
    bool projecting, blocked;
    ui_lamp_t lamps[ARRAY_COUNT(lamp_positions)];
    ui_turn_signal_t turns;
    ui_small_door_t small_door;
    ui_clock_t clock;
    ui_gear_t gear;
    ui_mileage_t odo, trip;
    ui_outside_temp_t temperature;
    ui_cruise_t cruise;
    short_term_card_t short_term;
    instant_fuel_card_t instant, side_instant;
    tire_card_t tire;
    connect_card_t connect;
    ov_door_t door;
    ov_tire_t tire_overlay;
    ov_cruise_t cruise_overlay;
    ov_radar_t radar;
    ov_tips_t tips;
} general12_t;

static lv_obj_t *container(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = ui_blank_container(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    return obj;
}

static lv_obj_t *image_at(lv_obj_t *parent, const char *src, int x, int y)
{
    lv_obj_t *obj = lv_image_create(parent);
    lv_image_set_src(obj, src);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

static void fit(lv_obj_t *img, int w, int h)
{
    lv_obj_set_size(img, w, h);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
}

static lv_obj_t *label_at(lv_obj_t *parent, const char *text, int x, int y,
                          int width, const lv_font_t *font)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_white(), 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(obj, width);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

static void set_text(lv_obj_t *obj, const char *text)
{
    if(strcmp(lv_label_get_text(obj), text) != 0) lv_label_set_text(obj, text);
}

static void set_image(lv_obj_t *obj, const char *src)
{
    const char *old = lv_image_get_src(obj);
    if(old == NULL || strcmp(old, src) != 0) lv_image_set_src(obj, src);
}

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

static void create_dial(general12_t *ui)
{
    lv_obj_t *page = ui->normal;
    /* base.png is solid opaque black, already painted by the page root. */
    image_at(page, G("02"), 613, 396);
    image_at(page, G("m02"), 0, 132);
    image_at(page, G("m03"), 1305, 132);
    ui->mode_bg = lv_image_create(page);
    fit(ui->mode_bg, 1920, 720);
    lv_obj_set_style_image_opa(ui->mode_bg, LV_OPA_30, 0);
    lv_obj_add_flag(ui->mode_bg, LV_OBJ_FLAG_HIDDEN);
    ui->tints[0] = image_at(page, G("m01"), 505, 132);
    ui->tints[1] = image_at(page, G("01"), 709, 303);
    for(unsigned i = 0; i < 2; ++i) {
        lv_obj_set_style_image_recolor(ui->tints[i], lv_color_hex(0x004a6b), 0);
        lv_obj_set_style_image_recolor_opa(ui->tints[i], LV_OPA_COVER, 0);
    }
    ui->color = 0x004a6b;
    lv_obj_t *dial = container(page, 590, 53, 740, 610);
    image_at(dial, G("03"), 0, 0);
    /* PNG origin is (pivotX - 368, pivotY - 368). Only the sweep changes. */
    ui->ring = lv_arc_create(dial);
    lv_obj_remove_style_all(ui->ring);
    lv_obj_remove_flag(ui->ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_set_pos(ui->ring, 2, 0);
    lv_obj_set_size(ui->ring, 736, 736);
    lv_obj_set_style_arc_opa(ui->ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui->ring, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_arc_width(ui->ring, 20, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(ui->ring, false, LV_PART_INDICATOR);
    lv_obj_set_style_arc_image_src(ui->ring, G("rpm_band"), LV_PART_INDICATOR);
    lv_arc_set_rotation(ui->ring, 150);
    lv_arc_set_angles(ui->ring, 0, 0);
    image_at(dial, G("04"), 0, 0);
    for(int i = 0; i < 9; ++i) {
        int a = -120 + 30 * i;
        int cx = 370 + 295 * lv_trigo_sin(a) / LV_TRIGO_SIN_MAX;
        int cy = 368 - 295 * lv_trigo_cos(a) / LV_TRIGO_SIN_MAX;
        char digit[] = {(char)('0' + i), 0};
        const lv_font_t *font = ui_font_get(UI_TYPE_FORGOTTEN, 62, false);
        ui->ticks[i] = label_at(dial, digit, cx - 43, cy - font->line_height / 2, 86, font);
        lv_obj_set_style_transform_pivot_x(ui->ticks[i], 43, 0);
        lv_obj_set_style_transform_pivot_y(ui->ticks[i], font->line_height / 2, 0);
        if(i >= 7) lv_obj_set_style_text_color(ui->ticks[i], lv_color_hex(0xff2020), 0);
    }
    ui->pointer = image_at(dial, G("06point"), 367, 9);
    lv_image_set_pivot(ui->pointer, 3, 359);
    ui->speed = label_at(dial, "--", 240, 157, 260, UI_TEXT(64));
    lv_obj_set_style_transform_pivot_x(ui->speed, 130, 0);
    lv_obj_set_style_transform_scale(ui->speed, 360, 0);
    ui->unit = label_at(dial, "-  km/h  -", 260, 258, 220, UI_TEXT(24));
    label_at(page, "x1000\n/min", 1306, 510, 91, UI_TEXT(24));
    ui->lane = image_at(page, G("lane_0"), 700, 389);
    lv_obj_add_flag(ui->lane, LV_OBJ_FLAG_HIDDEN);
    ui->lead_car = image_at(page, G("lead_car"), 860, 454);
    lv_obj_add_flag(ui->lead_car, LV_OBJ_FLAG_HIDDEN);
    ui->shown_rpm = -1;
    set_rpm(ui, 0);
    ui->target_rpm = -1;
}

static lv_obj_t *create_gauge(lv_obj_t *page, int x, const char *base)
{
    image_at(page, base, x, 645);
    lv_obj_t *clip = container(page, x, 652, 0, 9);
    image_at(clip, G("w01"), 0, -7);
    return clip;
}

static void create_projection(general12_t *ui)
{
    ui->projection = container(ui->base.root, 0, 0, 1920, 720);
    lv_obj_t *p = ui->projection;
    ui->proj_bg[0] = image_at(p, G("carplay_blue"), 0, 160);
    lv_image_set_rotation(ui->proj_bg[0], 1800);
    ui->proj_bg[1] = image_at(p, G("carplay_blue"), 1580, 160);
    ui->proj_rpm = label_at(p, "--", 0, 312, 340, UI_TEXT(64));
    label_at(p, "RPM x 1000", 0, 402, 340, UI_TEXT(24));
    ui->proj_speed = label_at(p, "--", 1580, 312, 340, UI_TEXT(64));
    ui->proj_unit = label_at(p, "km/h", 1580, 402, 340, UI_TEXT(24));
    ui->proj_gear = label_at(p, "", 0, 506, 340, UI_TEXT(46));
    lv_obj_t *viewport = container(p, 360, 132, 1200, 496);
    lv_obj_set_style_border_width(viewport, 2, 0);
    lv_obj_set_style_border_color(viewport, lv_color_hex(0xf50000), 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *stat_card(general12_t *ui, int idx, const char *title, const char *icon)
{
    lv_obj_t *card = container(ui->normal, 24, 151, 586, 503);
    lv_obj_t *body = ui_card_template_create(card, 0, 0, 586, 503, 150, title, UI_TEXT_BOLD(36));
    lv_obj_t *img = image_at(body, icon, 0, 0);
    lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 50);
    ui->values[idx] = label_at(body, "--", 0, 170, 586, UI_GEELY(34));
    return card;
}

static void ensure_card(general12_t *ui, int index)
{
    if(ui->cards[index]) return;
    lv_obj_t *card;
    switch(index) {
    case AVG_SPEED:
        card = stat_card(ui, index, "AVG SPEED", UI_IMG("material2/MenuItem/short_term.png"));
        break;
    case AVG_FUEL:
        card = stat_card(ui, index, "AVG FUEL", UI_IMG("material2/MenuItem/instant_fuel.png"));
        break;
    case RANGE:
        card = stat_card(ui, index, "RANGE", UI_IMG("material2/MenuItem/range.png"));
        break;
    case INSTANT:
        instant_fuel_card_create(&ui->instant, ui->normal);
        card = ui->instant.root;
        break;
    case TIRE:
        tire_card_create(&ui->tire, ui->normal);
        card = ui->tire.root;
        break;
    case CONNECT:
        connect_card_create(&ui->connect, ui->normal);
        card = ui->connect.root;
        break;
    default: return;
    }
    ui->cards[index] = card;
    lv_obj_set_pos(card, 24, 151);
    if(ui->mode_label) lv_obj_move_to_index(card, lv_obj_get_index(ui->mode_label));
    lv_obj_set_flag(card, LV_OBJ_FLAG_HIDDEN, ui->blocked || index != ui->selected);
}

static void show_side(general12_t *ui)
{
    if(ui->side == 1 && !ui->short_term.root) {
        short_term_card_create(&ui->short_term, ui->normal);
        lv_obj_set_pos(ui->short_term.root, 1305, 146);
        lv_obj_move_to_index(ui->short_term.root, lv_obj_get_index(ui->side_car) + 1);
    }
    if(ui->side == 2 && !ui->side_instant.root) {
        instant_fuel_card_create(&ui->side_instant, ui->normal);
        lv_obj_set_pos(ui->side_instant.root, 1305, 143);
        lv_obj_move_to_index(ui->side_instant.root, lv_obj_get_index(ui->side_car) + 1);
    }
    lv_obj_set_flag(ui->side_car, LV_OBJ_FLAG_HIDDEN, ui->side != 0);
    if(ui->short_term.root) lv_obj_set_flag(ui->short_term.root, LV_OBJ_FLAG_HIDDEN, ui->side != 1);
    if(ui->side_instant.root) lv_obj_set_flag(ui->side_instant.root, LV_OBJ_FLAG_HIDDEN, ui->side != 2);
}

static void update_card_options(general12_t *ui, const car_state_t *st);

static bool create(ui_node_t *node, lv_obj_t *parent)
{
    general12_t *ui = (general12_t *)node;
    node->root = ui_page_create(parent);
    lv_obj_t *page = node->root;
    lv_display_t *display = lv_obj_get_display(page);
    if(lv_display_get_horizontal_resolution(display) == UI_DESIGN_W &&
       lv_display_get_vertical_resolution(display) == UI_DESIGN_H) {
        lv_obj_set_style_transform_scale(page, LV_SCALE_NONE, 0);
    }
    ui->normal = container(page, 0, 0, 1920, 720);
    create_dial(ui);
    update_card_options(ui, ui_app_current_state());
    ensure_card(ui, AVG_SPEED);
    ui->mode_label = label_at(ui->normal, "", 1626, 245, 200, UI_GEELY(24));
    ui->side_car = image_at(ui->normal, G("forester"), 1360, 270);
    ui->water_clip = create_gauge(ui->normal, 212, G("water00"));
    ui->fuel_clip = create_gauge(ui->normal, 1498, G("fuel00"));
    label_at(ui->normal, "C", 170, 640, 42, UI_TEXT_BOLD(22));
    label_at(ui->normal, "H", 438, 640, 30, UI_TEXT_BOLD(22));
    label_at(ui->normal, "E", 1460, 619, 42, UI_TEXT_BOLD(22));
    label_at(ui->normal, "F", 1724, 619, 30, UI_TEXT_BOLD(22));
    ui->water_icon = image_at(ui->normal, W("water_white"), 102, 622);
    ui->fuel_icon = image_at(ui->normal, W("left_fuel_white"), 1770, 622);
    fit(ui->water_icon, 56, 56);
    fit(ui->fuel_icon, 56, 56);
    ui_gear_create(&ui->gear, ui->normal, 710, 377, 100, UI_TEXT(64));
    ui_clock_create(&ui->clock, ui->normal, 1318, 92, UI_TEXT(28));
    ui_mileage_create(&ui->odo, ui->normal, 484, 640, UI_MILEAGE_ODO, UI_TEXT(28));
    ui_mileage_create(&ui->trip, ui->normal, 1250, 640, UI_MILEAGE_TRIP, UI_TEXT(28));
    create_projection(ui);
    ui_outside_temp_create(&ui->temperature, page, 515, 92, UI_TEXT(28));
    lv_obj_add_flag(ui->temperature.root, LV_OBJ_FLAG_HIDDEN);
    ui_turn_signal_create(&ui->turns, page, 660, 50, 1206, 50, 54, 48);
    ui_cruise_create(&ui->cruise, page, 1140, 480, UI_TEXT(24), UI_TEXT(14));
    ui_small_door_create(&ui->small_door, page, 97, 567,
                         UI_IMG("Door/Style1/small_door_bg.png"),
                         UI_IMG("Door/Style1/small_door_left_front.png"),
                         UI_IMG("Door/Style1/small_door_right_front.png"));
    for(size_t i = 0; i < ARRAY_COUNT(lamp_positions); ++i) {
        ui_lamp_create(&ui->lamps[i], page, lamp_positions[i].image, lamp_positions[i].x, lamp_positions[i].y);
        fit(ui->lamps[i].img, lamp_positions[i].size, lamp_positions[i].size);
    }
    ui->four_low = label_at(page, "4LO", 1777, 150, 72, UI_GEELY(32));
    lv_obj_set_style_text_color(ui->four_low, lv_color_hex(0xffff00), 0);
    lv_obj_add_flag(ui->four_low, LV_OBJ_FLAG_HIDDEN);
    ui->overspeed = image_at(page, W("speed_limit"), 1060, 283);
    fit(ui->overspeed, 64, 64);
    lv_obj_add_flag(ui->overspeed, LV_OBJ_FLAG_HIDDEN);
    ov_door_create(&ui->door, page);
    ov_tire_create(&ui->tire_overlay, page);
    ov_cruise_create(&ui->cruise_overlay, page);
    ov_radar_create(&ui->radar, page);
    ov_tips_create(&ui->tips, page);
    ui_dial_sweep_arm(&ui->sweep, display, ui, sweep_rpm);
    return true;
}

static void show_card(general12_t *ui)
{
    ensure_card(ui, ui->selected);
    for(int i = 0; i < CARD_COUNT; ++i) {
        if(ui->cards[i]) lv_obj_set_flag(ui->cards[i], LV_OBJ_FLAG_HIDDEN, ui->blocked || ui->selected != i);
    }
}

static void update_card_options(general12_t *ui, const car_state_t *st)
{
    /* The two refuel readouts and range are fixed in the Qt model. Optional
     * pages follow the same feature bits as the Forester settings menu. */
    uint32_t settings = ui_app_center_card_mask();
    uint32_t mask = (1U << AVG_SPEED) | (1U << AVG_FUEL) | (1U << RANGE);
    if(settings & (1U << 6)) mask |= 1U << INSTANT;
    if((!st || !st->factory_hide_tire) && (settings & (1U << 2))) mask |= 1U << TIRE;
    if(settings & (1U << 9)) mask |= 1U << CONNECT;
    ui->mask = mask;
    if(!(mask & (1U << ui->selected))) ui->selected = AVG_SPEED;
}

static void update_stats(general12_t *ui, const car_state_t *st, bool mile)
{
    char text[40];
    if(ui->selected == AVG_SPEED && st->refuel.valid) {
        unsigned speed = st->refuel.avg_speed_kph;
        if(mile) snprintf(text, sizeof(text), "%.1f mph", speed * 0.621371);
        else snprintf(text, sizeof(text), "%u km/h", speed);
        set_text(ui->values[AVG_SPEED], text);
    }
    if(ui->selected == AVG_FUEL && st->refuel.valid) {
        unsigned x10 = st->refuel.avg_fuel_x10;
        const char *unit = "L / 100km";
        unsigned converted = x10;
        switch(st->units.fuel_unit) {
        case 1: unit = "km / L"; converted = x10 ? (10000U + x10 / 2) / x10 : 0; break;
        case 2: unit = "mpg"; converted = x10 ? (23522U + x10 / 2) / x10 : 0; break;
        case 3: unit = "mpg"; converted = x10 ? (28248U + x10 / 2) / x10 : 0; break;
        }
        if(x10 > 1200) snprintf(text, sizeof(text), "--.-");
        else snprintf(text, sizeof(text), "%u.%u %s", converted / 10, converted % 10, unit);
        set_text(ui->values[AVG_FUEL], text);
    }
    if(ui->selected == RANGE && (st->fuel.valid || st->refuel.valid)) {
        unsigned km = st->fuel.valid ? st->fuel.remaining_range_km : st->refuel.remaining_range_km;
        if(km == UINT16_MAX) snprintf(text, sizeof(text), "--");
        else snprintf(text, sizeof(text), "%u %s", mile ? (unsigned)(km * 0.621371 + .5) : km, mile ? "mi" : "km");
        set_text(ui->values[RANGE], text);
    }
    if(ui->selected == TIRE) tire_card_apply(&ui->tire, st);
    if(ui->selected == INSTANT) instant_fuel_card_apply(&ui->instant, st);
    if(ui->side == 1) short_term_card_apply(&ui->short_term, st);
    if(ui->side == 2) instant_fuel_card_apply(&ui->side_instant, st);
}

static void apply_background(general12_t *ui, const car_state_t *st)
{
    const char *mode = NULL;
    if(st->drive_mode_valid) {
        switch(st->drive_mode) {
        case 3: mode = G("sport"); break;
        case 4: mode = G("sport_plus"); break;
        case 6: mode = G("desert"); break;
        case 7: mode = G("snow"); break;
        case 8: mode = G("mud"); break;
        }
    }
    static const char *const modes[] = {
        "AUTO", "Standard", "Comfort", "Sport", "Sport+", "CUSTOMIZE", "X Mode", "Snow", "Deep Snow"
    };
    bool show_mode = st->drive_mode_valid && st->drive_mode < ARRAY_COUNT(modes);
    set_text(ui->mode_label, show_mode ? modes[st->drive_mode] : "");
    lv_color_t ink = st->drive_mode == 3 || st->drive_mode == 4 ? lv_color_hex(0xff3333) : lv_color_white();
    if(!lv_color_eq(lv_obj_get_style_text_color(ui->mode_label, 0), ink))
        lv_obj_set_style_text_color(ui->mode_label, ink, 0);
    if(mode != ui->mode_image) {
        ui->mode_image = mode;
        if(mode) lv_image_set_src(ui->mode_bg, mode);
        lv_obj_set_flag(ui->mode_bg, LV_OBJ_FLAG_HIDDEN, mode == NULL);
    }
    if(st->car_color.valid) {
        uint32_t color = ((uint32_t)st->car_color.red << 16) |
                         ((uint32_t)st->car_color.green << 8) | st->car_color.blue;
        if(color != ui->color) {
            ui->color = color;
            for(unsigned i = 0; i < 2; ++i)
                lv_obj_set_style_image_recolor(ui->tints[i], lv_color_hex(color), 0);
        }
    }
}

static void apply_instruments(general12_t *ui, const car_state_t *st, bool mile)
{
    char text[32];
    if(st->speed_rpm.valid) {
        unsigned kph = st->speed_rpm.speed_kph;
        snprintf(text, sizeof(text), "%u", mile ? (unsigned)(kph * 0.621371 + .5) : kph);
        set_text(ui->speed, text);
        set_text(ui->proj_speed, text);
        set_text(ui->unit, mile ? "-  mph  -" : "-  km/h  -");
        set_text(ui->proj_unit, mile ? "mph" : "km/h");
        unsigned rpm = st->speed_rpm.engine_rpm;
        snprintf(text, sizeof(text), "%u.%u", (rpm + 50) / 1000, ((rpm + 50) / 100) % 10);
        set_text(ui->proj_rpm, text);
        int target = LV_MIN(rpm, (unsigned)RPM_MAX);
        if(ui->target_rpm != target) {
            if(!ui->sweep.active) {
                if(ui->target_rpm < 0) set_rpm(ui, target);
                else animate_rpm(ui, target);
            }
            ui->target_rpm = target;
        }
        bool over = st->speed_limit_on && st->speed_warning.valid &&
                    st->speed_warning.speed_kph > 0 && kph >= st->speed_warning.speed_kph;
        lv_obj_set_flag(ui->overspeed, LV_OBJ_FLAG_HIDDEN, !over);
        if(ui->projecting) {
            const char *src = over ? G("carplay_red") : G("carplay_blue");
            set_image(ui->proj_bg[0], src);
            set_image(ui->proj_bg[1], src);
        }
    }
    if(st->fuel.valid) {
        lv_obj_set_width(ui->fuel_clip, LV_MIN(st->fuel.percent, 100) * 222 / 100);
        bool low = st->fuel.icon_state >= 2;
        const char *src = st->fuel.port_left ? (low ? W("left_fuel_hig") : W("left_fuel_white"))
                                             : (low ? W("right_fuel_hig") : W("right_fuel_white"));
        set_image(ui->fuel_icon, src);
    }
    if(st->coolant.valid) {
        lv_obj_set_width(ui->water_clip, LV_MIN(st->coolant.percent, 100) * 222 / 100);
        set_image(ui->water_icon, st->coolant.state == 3 ? UI_IMG("material2/RotateSheet/water_blue.png") :
                  st->coolant.state ? UI_IMG("material2/RotateSheet/water_hig.png") : W("water_white"));
    }
    if(st->gear.valid) {
        ui_gear_apply(&ui->gear, st->gear.text);
        set_text(ui->proj_gear, st->gear.text);
    }
    lv_obj_set_flag(ui->gear.root, LV_OBJ_FLAG_HIDDEN, !st->gear_on || !st->gear.valid);
    lv_obj_set_flag(ui->proj_gear, LV_OBJ_FLAG_HIDDEN, !st->gear_on || !st->gear.valid);
    bool driving = st->gear.valid && st->gear.text[0] && !strchr("PRN", st->gear.text[0]);
    lv_obj_set_flag(ui->lead_car, LV_OBJ_FLAG_HIDDEN, !driving || ui->blocked);
    lv_obj_set_flag(ui->lane, LV_OBJ_FLAG_HIDDEN, !driving || ui->blocked);
    if(driving && !ui->blocked && !ui->projecting) {
        static const char *const frames[] = {G("lane_0"), G("lane_1"), G("lane_2"), G("lane_3")};
        unsigned frame = st->speed_rpm.valid && st->speed_rpm.speed_kph ? (lv_tick_get() / 100U) % 4U : 0U;
        set_image(ui->lane, frames[frame]);
    }
    if(st->clock.valid) ui_clock_apply(&ui->clock, &st->clock, st->clock.hour24);
    if(st->mileage.valid) {
        ui_mileage_apply(&ui->odo, &st->mileage, mile);
        ui_mileage_apply(&ui->trip, &st->mileage, mile);
    }
    lv_obj_set_flag(ui->temperature.root, LV_OBJ_FLAG_HIDDEN, !st->outside_temp_on);
    if(st->outside_temp_on) ui_outside_temp_apply(&ui->temperature, &st->other_info, st->units.fahrenheit);
}

static void apply_projection(general12_t *ui, bool active)
{
    if(ui->projecting == active) return;
    ui->projecting = active;
    lv_obj_set_flag(ui->normal, LV_OBJ_FLAG_HIDDEN, active);
    lv_obj_set_flag(ui->projection, LV_OBJ_FLAG_HIDDEN, !active);
    lv_obj_set_pos(ui->four_low, active ? 1227 : 1777, active ? 648 : 150);
    lv_obj_set_pos(ui->overspeed, active ? 1670 : 1060, active ? 436 : 283);
    if(ui->cruise.root) lv_obj_set_pos(ui->cruise.root, active ? 1080 : 1140, active ? 50 : 480);
    for(size_t i = 0; i < ARRAY_COUNT(lamp_positions); ++i) {
        lv_obj_set_pos(ui->lamps[i].img,
                       active ? lamp_positions[i].projection_x : lamp_positions[i].x,
                       active ? lamp_positions[i].projection_y : lamp_positions[i].y);
    }
}

static void apply_warnings(general12_t *ui, const car_state_t *st)
{
    ui_turn_signal_apply(&ui->turns, &st->turn);
    ui_cruise_apply(&ui->cruise, st);
    ui_small_door_set_right_hand_drive(&ui->small_door, st->right_hand_drive);
    for(size_t i = 0; i < ARRAY_COUNT(lamp_positions); ++i) {
        uint8_t level = car_state_warning_level(st, lamp_positions[i].code);
        if(lamp_positions[i].alias) {
            uint8_t alternate = car_state_warning_level(st, lamp_positions[i].alias);
            level = LV_MAX(level, alternate);
        }
        if(lamp_positions[i].code == 205 && (st->cruise.cruise_state & 2U)) level = CAR_WARN_ON;
        if(level >= CAR_WARN_BLINK_FAST) {
            ui_lamp_set_blink_ms(&ui->lamps[i], level == CAR_WARN_BLINK_FAST ? 600 : 6000);
            ui_lamp_set_state(&ui->lamps[i], UI_LAMP_BLINK);
        } else {
            ui_lamp_set_state(&ui->lamps[i], level ? UI_LAMP_ON : UI_LAMP_OFF);
        }
    }
    lv_obj_set_flag(ui->four_low, LV_OBJ_FLAG_HIDDEN, car_state_warning_level(st, 41) == 0);
    ui_small_door_show(&ui->small_door, car_state_warning_level(st, 22) != 0);
    bool settings = ui_app_settings_is_open();
    ov_door_apply(&ui->door, st, settings || st->factory_hide_door);
    bool door = ov_door_is_active(&ui->door);
    ov_tire_apply(&ui->tire_overlay, st, door || settings || st->factory_hide_tire, ui_session_tire_event());
    bool tire = ov_tire_is_active(&ui->tire_overlay);
    ov_cruise_apply(&ui->cruise_overlay, st, door || tire);
    bool cruise = ov_cruise_is_active(&ui->cruise_overlay);
    ov_radar_apply(&ui->radar, st, door || tire || cruise || settings);
    ov_tips_set_obstructed(&ui->tips, settings);
    ov_tips_apply(&ui->tips, st, door);
    ui->blocked = settings || door || tire || cruise || ov_radar_is_active(&ui->radar);
}

static void apply(ui_node_t *node, const car_state_view_t *view)
{
    general12_t *ui = (general12_t *)node;
    const car_state_t *st = &view->state;
    update_card_options(ui, st);
    apply_projection(ui, st->carplay_active);
    if(view->has_data) {
        bool mile = st->units.valid && st->units.mile;
        apply_background(ui, st);
        apply_warnings(ui, st);
        apply_instruments(ui, st, mile);
        update_stats(ui, st, mile);
    }
    show_card(ui);
}

static void on_key(ui_node_t *node, const ui_key_event_t *event)
{
    general12_t *ui = (general12_t *)node;
    if(!event || !event->pressed || ui->projecting || ui->blocked) return;
    if(event->code == UI_KEY_RIGHT || event->code == UI_KEY_LEFT) {
        ui->side = (ui->side + (event->code == UI_KEY_RIGHT ? 1 : 2)) % 3;
        show_side(ui);
    } else {
        int direction;
        switch(event->code) {
        case UI_KEY_NEXT: case UI_KEY_DOWN: direction = 1; break;
        case UI_KEY_PREV: case UI_KEY_UP: direction = -1; break;
        default: return;
        }
        for(int i = 0; i < CARD_COUNT; ++i) {
            ui->selected = (ui->selected + direction + CARD_COUNT) % CARD_COUNT;
            if(ui->mask & (1U << ui->selected)) break;
        }
        show_card(ui);
    }
    const car_state_t *st = ui_app_current_state();
    if(st) update_stats(ui, st, st->units.valid && st->units.mile);
}

static void demo_connect(ui_node_t *node, uint8_t state, const char *mode, const char *bt)
{
    general12_t *ui = (general12_t *)node;
    ensure_card(ui, CONNECT);
    connect_card_demo_set(&ui->connect, state, mode, bt);
}

static void destroy(ui_node_t *node)
{
    general12_t *ui = (general12_t *)node;
    ui_dial_sweep_cancel(&ui->sweep, lv_obj_get_display(node->root));
    lv_anim_delete(ui, NULL);
    ov_door_destroy(&ui->door);
    ov_tire_destroy(&ui->tire_overlay);
    ov_cruise_destroy(&ui->cruise_overlay);
    ov_radar_destroy(&ui->radar);
    ov_tips_destroy(&ui->tips);
    lv_obj_delete(node->root);
    node->root = NULL;
    ui_assets_release_image(&ui->turns.left_dsc);
    ui_assets_release_image(&ui->turns.right_dsc);
    for(size_t i = 0; i < ARRAY_COUNT(ui->cruise.dsc); ++i) ui_assets_release_image(&ui->cruise.dsc[i]);
}

const ui_node_vtbl_t page_general12_vtbl = {
    .size = sizeof(general12_t),
    .create = create,
    .apply = apply,
    .destroy = destroy,
    .on_key = on_key,
    .on_demo_connect = demo_connect,
};
