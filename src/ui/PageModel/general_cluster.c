#include "general_cluster.h"
#include "ui/ui_assets.h"
#include "ui/ui_boot.h"
#include <stdio.h>
#include <string.h>

/*
* 样式的初始化函数，创建样式的根对象，并返回该对象。
*/
lv_obj_t *cluster_container(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = ui_blank_container(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    return obj;
}

lv_obj_t *cluster_image(lv_obj_t *parent, const char *src, int x, int y)
{
    lv_obj_t *obj = lv_image_create(parent);
    lv_image_set_src(obj, src);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

void cluster_fit(lv_obj_t *img, int w, int h)
{
    lv_obj_set_size(img, w, h);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
}

lv_obj_t *cluster_label(lv_obj_t *parent, const char *text, int x, int y,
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

void cluster_set_text(lv_obj_t *obj, const char *text)
{
    if(strcmp(lv_label_get_text(obj), text) != 0) lv_label_set_text(obj, text);
}

void cluster_set_image(lv_obj_t *obj, const char *src)
{
    const char *old = lv_image_get_src(obj);
    if(old == NULL || strcmp(old, src) != 0) lv_image_set_src(obj, src);
}

static lv_obj_t *create_gauge(lv_obj_t *page, int x, const char *base)
{
    cluster_image(page, base, x, 645);
    lv_obj_t *clip = cluster_container(page, x, 652, 0, 9);
    cluster_image(clip, G("w01"), 0, -7);
    return clip;
}

static void create_projection(general_cluster_t *ui)
{
    ui->projection = cluster_container(ui->base.root, 0, 0, 1920, 720);
    lv_obj_t *p = ui->projection;
    ui->proj_bg[0] = cluster_image(p, G("carplay_blue"), 0, 160);
    lv_image_set_rotation(ui->proj_bg[0], 1800);
    ui->proj_bg[1] = cluster_image(p, G("carplay_blue"), 1580, 160);
    ui->proj_rpm = cluster_label(p, "--", 0, 312, 340, UI_TEXT(64));
    cluster_label(p, "RPM x 1000", 0, 402, 340, UI_TEXT(24));
    ui->proj_speed = cluster_label(p, "--", 1580, 312, 340, UI_TEXT(64));
    ui->proj_unit = cluster_label(p, "km/h", 1580, 402, 340, UI_TEXT(24));
    ui->proj_gear = cluster_label(p, "", 0, 506, 340, UI_TEXT(46));
    lv_obj_t *viewport = cluster_container(p, 360, 132, 1200, 496);
    lv_obj_set_style_border_width(viewport, 2, 0);
    lv_obj_set_style_border_color(viewport, lv_color_hex(0xf50000), 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
}

void cluster_create_card_stack(general_cluster_t *ui, int width, int height)
{
    lv_point_t pos = ui->layout->card;
    ui->card_stack = cluster_container(ui->normal, pos.x, pos.y, width, height);
    /* 按设置位号预留空槽，即使先收到互联演示数据，后创建的卡片也不会改变索引。 */
    for(int i = 0; i < CARD_COUNT; ++i) {
        lv_obj_t *slot = ui_blank_container(ui->card_stack);
        lv_obj_add_flag(slot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void ensure_card(general_cluster_t *ui, cluster_card_t index)
{
    if(index >= CARD_COUNT || ui->cards[index]) return;
    lv_obj_t *parent = ui->card_stack ? ui->card_stack : ui->normal;
    lv_obj_t *card;
    switch(index) {
    case CARD_NAV:
        if(!ui->layout->create_nav) return;
        card = ui->layout->create_nav(ui, parent);
        if(!card) return;
        break;
    case CARD_TIRE:
        if(!tire_card_create(&ui->tire, parent)) return;
        card = ui->tire.root;
        break;
    case CARD_SHORT_TERM:
        if(!short_term_card_create(&ui->short_term, parent)) return;
        card = ui->short_term.root;
        break;
    case CARD_INSTANT:
        if(!instant_fuel_card_create(&ui->instant, parent)) return;
        card = ui->instant.root;
        break;
    case CARD_ECO:
        if(!eco_card_create(&ui->eco, parent)) return;
        card = ui->eco.root;
        break;
    case CARD_CONNECT:
        if(!connect_card_create(&ui->connect, parent)) return;
        card = ui->connect.root;
        break;
    default: return;
    }
    ui->cards[index] = card;
    if(ui->card_stack) {
        lv_obj_delete(lv_obj_get_child(parent, index));
        lv_obj_move_to_index(card, index);
    } else {
        lv_obj_set_pos(card, ui->layout->card.x, ui->layout->card.y);
        if(ui->mode_label) lv_obj_move_to_index(card, lv_obj_get_index(ui->mode_label));
    }
    lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
}

static void show_card(general_cluster_t *ui)
{
    ensure_card(ui, ui->selected);
    if(ui->card_stack) lv_obj_set_flag(ui->card_stack, LV_OBJ_FLAG_HIDDEN, ui->blocked);
    for(int i = 0; i < CARD_COUNT; ++i) {
        if(ui->cards[i])
            lv_obj_set_flag(ui->cards[i], LV_OBJ_FLAG_HIDDEN,
                            (!ui->card_stack && ui->blocked) || ui->selected != (cluster_card_t)i);
    }
}

static void update_card_options(general_cluster_t *ui, const car_state_t *st)
{
    uint32_t mask = ui_app_center_card_mask();
    if(st && st->factory_hide_tire) mask &= ~(UINT32_C(1) << CARD_TIRE);
    ui->mask = mask;
    /* 当前卡被关闭时回到第一张可用卡。没有可用卡时不创建、不刷新任何卡。 */
    if(ui->selected == CARD_NONE || !(mask & (UINT32_C(1) << ui->selected))) {
        ui->selected = CARD_NONE;
        for(size_t i = 0; i < ui->layout->card_count; ++i) {
            if(mask & (UINT32_C(1) << ui->layout->cards[i])) {
                ui->selected = ui->layout->cards[i];
                break;
            }
        }
    }
}

static void apply_card(general_cluster_t *ui, const car_state_t *st)
{
    if(ui->selected == CARD_NONE || !ui->cards[ui->selected]) return;
    switch(ui->selected) {
    case CARD_NAV:
        if(ui->layout->apply_nav) ui->layout->apply_nav(ui, st);
        break;
    case CARD_TIRE:       tire_card_apply(&ui->tire, st); break;
    case CARD_SHORT_TERM: short_term_card_apply(&ui->short_term, st); break;
    case CARD_INSTANT:    instant_fuel_card_apply(&ui->instant, st); break;
    case CARD_ECO:        eco_card_apply(&ui->eco, st); break;
    default: break; /* 互联卡由 demo 数据驱动 */
    }
}

static void create_panel(general_cluster_t *ui)
{
    const cluster_panel_t *panel = ui->layout->panel;
    ui->water_clip = create_gauge(ui->normal, 212, G("water00"));
    ui->fuel_clip = create_gauge(ui->normal, 1498, G("fuel00"));
    cluster_label(ui->normal, "C", 170, 640, 42, UI_TEXT_BOLD(22));
    cluster_label(ui->normal, "H", 438, 640, 30, UI_TEXT_BOLD(22));
    cluster_label(ui->normal, "E", 1460, 619, 42, UI_TEXT_BOLD(22));
    cluster_label(ui->normal, "F", 1724, 619, 30, UI_TEXT_BOLD(22));
    ui->water_icon = cluster_image(ui->normal, W("water_white"), 102, 622);
    ui->fuel_icon = cluster_image(ui->normal, W("left_fuel_white"), 1770, 622);
    cluster_fit(ui->water_icon, 56, 56);
    cluster_fit(ui->fuel_icon, 56, 56);
    ui_gear_create(&ui->gear, ui->normal, panel->gear.x, panel->gear.y, 100, UI_TEXT(64));
    ui_mileage_create(&ui->odo, ui->normal, 484, 640, UI_MILEAGE_ODO, UI_TEXT(28));
    ui_mileage_create(&ui->trip, ui->normal, 1250, 640, UI_MILEAGE_TRIP, UI_TEXT(28));
}

static void create_panel_warnings(general_cluster_t *ui)
{
    lv_obj_t *page = ui->base.root;
    const cluster_panel_t *panel = ui->layout->panel;
    ui->four_low = cluster_label(page, "4LO", panel->four_low.x, panel->four_low.y, 72, UI_GEELY(32));
    lv_obj_set_style_text_color(ui->four_low, lv_color_hex(0xffff00), 0);
    lv_obj_add_flag(ui->four_low, LV_OBJ_FLAG_HIDDEN);
    ui->overspeed = cluster_image(page, W("speed_limit"), panel->overspeed.x, panel->overspeed.y);
    cluster_fit(ui->overspeed, 64, 64);
    lv_obj_add_flag(ui->overspeed, LV_OBJ_FLAG_HIDDEN);
}

bool cluster_create(general_cluster_t *ui, lv_obj_t *parent, const cluster_layout_t *layout, ui_lamp_t *lamps)
{
    ui_node_t *node = &ui->base;
    ui->layout = layout;
    ui->lamps = lamps;
    ui->selected = CARD_NONE;
    node->root = ui_page_create(parent);
    lv_obj_t *page = node->root;
    lv_display_t *display = lv_obj_get_display(page);
    if(lv_display_get_horizontal_resolution(display) == UI_DESIGN_W &&
       lv_display_get_vertical_resolution(display) == UI_DESIGN_H) {
        lv_obj_set_style_transform_scale(page, LV_SCALE_NONE, 0);
    }
    ui_boot_play_intro(page);
    const cluster_panel_t *panel = layout->panel;
    ui->normal = panel ? cluster_container(page, 0, 0, UI_DESIGN_W, UI_DESIGN_H) : page;
    layout->create_face(ui);
    update_card_options(ui, ui_app_current_state());
    show_card(ui);
    if(panel) create_panel(ui);
    const lv_font_t *font = layout->info_font ? layout->info_font : UI_TEXT(28);
    ui_clock_create(&ui->clock, panel && panel->clock_in_projection ? page : ui->normal,
                    layout->clock.x, layout->clock.y, font);
    if(panel) create_projection(ui);
    ui_outside_temp_create(&ui->temperature, page, layout->temperature.x, layout->temperature.y, font);
    lv_obj_add_flag(ui->temperature.root, LV_OBJ_FLAG_HIDDEN);
    ui_turn_signal_create(&ui->turns, page, layout->left_turn.x, layout->left_turn.y,
                          layout->right_turn.x, layout->right_turn.y, 54, 48);
    ui_cruise_create(&ui->cruise, page, layout->cruise.x, layout->cruise.y,
                     layout->geely_cruise ? UI_GEELY(24) : UI_TEXT(24),
                     layout->geely_cruise ? UI_GEELY(14) : UI_TEXT(14));
    ui_small_door_create(&ui->small_door, page, layout->small_door.x, layout->small_door.y,
                         UI_IMG("Door/Style1/small_door_bg.png"),
                         UI_IMG("Door/Style1/small_door_left_front.png"),
                         UI_IMG("Door/Style1/small_door_right_front.png"));
    for(size_t i = 0; i < ui->layout->lamp_count; ++i) {
        ui_lamp_create(&ui->lamps[i], page, ui->layout->lamps[i].image, ui->layout->lamps[i].x, ui->layout->lamps[i].y);
        cluster_fit(ui->lamps[i].img, ui->layout->lamps[i].size, ui->layout->lamps[i].size);
    }
    if(panel) create_panel_warnings(ui);
    ov_door_create(&ui->door, page);
    ov_tire_create(&ui->tire_overlay, page);
    ov_cruise_create(&ui->cruise_overlay, page);
    ov_radar_create(&ui->radar, page);
    ov_tips_create(&ui->tips, page);
    ui_dial_sweep_arm(&ui->sweep, display, ui, layout->sweep);
    return true;
}

/* 由各主题在底图之后、表盘和卡片之前创建，模式文字可选。 */
void cluster_create_mode_background(general_cluster_t *ui)
{
    ui->mode_bg = lv_image_create(ui->normal);
    cluster_fit(ui->mode_bg, UI_DESIGN_W, UI_DESIGN_H);
    lv_obj_set_style_image_opa(ui->mode_bg, LV_OPA_30, 0);
    lv_obj_add_flag(ui->mode_bg, LV_OBJ_FLAG_HIDDEN);
}

static void apply_background(general_cluster_t *ui, const car_state_t *st)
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
    if(mode != ui->mode_image) {
        ui->mode_image = mode;
        if(mode) lv_image_set_src(ui->mode_bg, mode);
        lv_obj_set_flag(ui->mode_bg, LV_OBJ_FLAG_HIDDEN, mode == NULL);
    }

    if(!ui->mode_label) return;
    static const char *const modes[] = {
        "AUTO", "Standard", "Comfort", "Sport", "Sport+", "CUSTOMIZE", "X Mode", "Snow", "Deep Snow"
    };
    bool show_mode = st->drive_mode_valid && st->drive_mode < ARRAY_COUNT(modes);
    cluster_set_text(ui->mode_label, show_mode ? modes[st->drive_mode] : "");
    lv_color_t ink = st->drive_mode == 3 || st->drive_mode == 4 ? lv_color_hex(0xff3333) : lv_color_white();
    if(!lv_color_eq(lv_obj_get_style_text_color(ui->mode_label, 0), ink))
        lv_obj_set_style_text_color(ui->mode_label, ink, 0);
}

static void apply_color(general_cluster_t *ui, const car_color_t *color)
{
    uint32_t rgb = ui->layout->fallback_color;
    if(color->valid) rgb = ((uint32_t)color->red << 16) | ((uint32_t)color->green << 8) | color->blue;
    else if(!rgb) return;
    if(ui->color == rgb) return;
    ui->color = rgb;
    lv_color_t tint = lv_color_hex(rgb);
    for(unsigned i = 0; i < ARRAY_COUNT(ui->tints) && ui->tints[i]; ++i)
        lv_obj_set_style_image_recolor(ui->tints[i], tint, 0);
    ui->layout->apply_color(ui, tint);
}

static void apply_panel(general_cluster_t *ui, const car_state_t *st, bool mile)
{
    char text[32];
    if(st->speed_rpm.valid) {
        unsigned kph = st->speed_rpm.speed_kph;
        snprintf(text, sizeof(text), "%u", mile ? (unsigned)(kph * 0.621371 + .5) : kph);
        cluster_set_text(ui->proj_speed, text);
        cluster_set_text(ui->proj_unit, mile ? "mph" : "km/h");
        unsigned rpm = st->speed_rpm.engine_rpm;
        snprintf(text, sizeof(text), "%u.%u", (rpm + 50) / 1000, ((rpm + 50) / 100) % 10);
        cluster_set_text(ui->proj_rpm, text);
        bool over = st->speed_limit_on && st->speed_warning.valid &&
                    st->speed_warning.speed_kph > 0 && kph >= st->speed_warning.speed_kph;
        lv_obj_set_flag(ui->overspeed, LV_OBJ_FLAG_HIDDEN, !over);
        if(ui->projecting) {
            const char *src = over ? G("carplay_red") : G("carplay_blue");
            cluster_set_image(ui->proj_bg[0], src);
            cluster_set_image(ui->proj_bg[1], src);
        }
    }
    if(st->fuel.valid) {
        lv_obj_set_width(ui->fuel_clip, LV_MIN(st->fuel.percent, 100) * 222 / 100);
        bool low = st->fuel.icon_state >= 2;
        const char *src = st->fuel.port_left ? (low ? W("left_fuel_hig") : W("left_fuel_white"))
                                             : (low ? W("right_fuel_hig") : W("right_fuel_white"));
        cluster_set_image(ui->fuel_icon, src);
    }
    if(st->coolant.valid) {
        lv_obj_set_width(ui->water_clip, LV_MIN(st->coolant.percent, 100) * 222 / 100);
        cluster_set_image(ui->water_icon, st->coolant.state == 3 ? UI_IMG("material2/RotateSheet/water_blue.png") :
                  st->coolant.state ? UI_IMG("material2/RotateSheet/water_hig.png") : W("water_white"));
    }
    if(st->gear.valid) cluster_set_text(ui->proj_gear, st->gear.text);
    lv_obj_set_flag(ui->proj_gear, LV_OBJ_FLAG_HIDDEN, !st->gear_on || !st->gear.valid);
}

static void apply_instruments(general_cluster_t *ui, const car_state_t *st, bool mile)
{
    if(ui->layout->panel) apply_panel(ui, st, mile);
    if(st->gear.valid) ui_gear_apply(&ui->gear, st->gear.text);
    lv_obj_set_flag(ui->gear.root, LV_OBJ_FLAG_HIDDEN, !st->gear_on || !st->gear.valid);
    if(st->clock.valid) ui_clock_apply(&ui->clock, &st->clock, st->clock.hour24);
    if(st->mileage.valid) {
        ui_mileage_apply(&ui->odo, &st->mileage, mile);
        ui_mileage_apply(&ui->trip, &st->mileage, mile);
    }
    lv_obj_set_flag(ui->temperature.root, LV_OBJ_FLAG_HIDDEN, !st->outside_temp_on);
    if(st->outside_temp_on) ui_outside_temp_apply(&ui->temperature, &st->other_info, st->units.fahrenheit);
}

static void apply_projection(general_cluster_t *ui, bool active)
{
    const cluster_panel_t *panel = ui->layout->panel;
    if(!panel || ui->projecting == active) return;
    ui->projecting = active;
    lv_obj_set_flag(ui->normal, LV_OBJ_FLAG_HIDDEN, active);
    lv_obj_set_flag(ui->projection, LV_OBJ_FLAG_HIDDEN, !active);
    lv_point_t four_low = active ? panel->projection_four_low : panel->four_low;
    lv_point_t cruise = active ? panel->projection_cruise : ui->layout->cruise;
    lv_obj_set_pos(ui->four_low, four_low.x, four_low.y);
    lv_obj_set_pos(ui->overspeed, active ? 1670 : panel->overspeed.x, active ? 436 : panel->overspeed.y);
    if(ui->cruise.root) lv_obj_set_pos(ui->cruise.root, cruise.x, cruise.y);
    for(size_t i = 0; i < ui->layout->lamp_count; ++i) {
        lv_obj_set_pos(ui->lamps[i].img,
                       active ? ui->layout->lamps[i].projection_x : ui->layout->lamps[i].x,
                       active ? ui->layout->lamps[i].projection_y : ui->layout->lamps[i].y);
    }
}

static void apply_warnings(general_cluster_t *ui, const car_state_t *st)
{
    ui_turn_signal_apply(&ui->turns, &st->turn);
    ui_cruise_apply(&ui->cruise, st);
    ui_small_door_set_right_hand_drive(&ui->small_door, st->right_hand_drive);
    for(size_t i = 0; i < ui->layout->lamp_count; ++i) {
        uint8_t level = car_state_warning_level(st, ui->layout->lamps[i].code);
        if(ui->layout->lamps[i].alias) {
            uint8_t alternate = car_state_warning_level(st, ui->layout->lamps[i].alias);
            level = LV_MAX(level, alternate);
        }
        if(ui->layout->lamps[i].code == 205 && (st->cruise.cruise_state & 2U)) level = CAR_WARN_ON;
        if(level >= CAR_WARN_BLINK_FAST) {
            ui_lamp_set_blink_ms(&ui->lamps[i], level == CAR_WARN_BLINK_FAST ? 600 : 6000);
            ui_lamp_set_state(&ui->lamps[i], UI_LAMP_BLINK);
        } else {
            ui_lamp_set_state(&ui->lamps[i], level ? UI_LAMP_ON : UI_LAMP_OFF);
        }
    }
    if(ui->four_low) lv_obj_set_flag(ui->four_low, LV_OBJ_FLAG_HIDDEN, car_state_warning_level(st, 41) == 0);
    if(st->warnings.valid)
        ui_small_door_show(&ui->small_door, car_state_warning_level(st, 22) != 0);
    bool settings = ui_app_settings_is_open();
    ov_door_apply(&ui->door, st, settings || st->factory_hide_door);
    bool door = ov_door_is_active(&ui->door);
    ov_tire_apply(&ui->tire_overlay, st, door || settings || st->factory_hide_tire, ui_session_tire_event());
    bool tire = ov_tire_is_active(&ui->tire_overlay);
    ov_cruise_apply(&ui->cruise_overlay, st, door || tire);
    bool cruise = ov_cruise_is_active(&ui->cruise_overlay);
    ov_radar_apply(&ui->radar, st, door || tire || cruise || settings);
    ov_tips_set_obstructed(&ui->tips, settings);//弹窗
    ov_tips_apply(&ui->tips, st, door);
    ui->blocked = settings || door || tire || cruise || ov_radar_is_active(&ui->radar);
}

static bool use_miles(const general_cluster_t *ui, const car_state_t *st)
{
    return st->units.mile && (st->units.valid || !ui->layout->require_units_frame);
}

void cluster_apply(ui_node_t *node, const car_state_view_t *view)
{
    general_cluster_t *ui = (general_cluster_t *)node;
    const car_state_t *st = &view->state;
    update_card_options(ui, st);
    apply_projection(ui, st->carplay_active);
    apply_color(ui, &st->car_color);
    if(!view->has_data) {
        show_card(ui);
        return;
    }
    bool mile = use_miles(ui, st);
    if(ui->mode_bg) apply_background(ui, st);
    apply_warnings(ui, st);
    apply_instruments(ui, st, mile);
    show_card(ui);
    ui->layout->apply_face(ui, st, mile);
    apply_card(ui, st);
}

void cluster_key(ui_node_t *node, const ui_key_event_t *event)
{
    general_cluster_t *ui = (general_cluster_t *)node;
    const cluster_layout_t *layout = ui->layout;
    if(!event || !event->pressed || ui->projecting || ui->blocked) return;
    int direction;
    switch(event->code) {
    case UI_KEY_NEXT: case UI_KEY_DOWN: case UI_KEY_RIGHT: direction = 1; break;
    case UI_KEY_PREV: case UI_KEY_UP: case UI_KEY_LEFT: direction = -1; break;
    default: return;
    }
    const car_state_t *st = ui_app_current_state();
    if(layout->side_key && (event->code == UI_KEY_RIGHT || event->code == UI_KEY_LEFT)) {
        layout->side_key(ui, direction);
        if(st) layout->apply_face(ui, st, use_miles(ui, st));
    } else {
        /* 按键前同步一次设置位图，避免刚改完设置时用到上一帧的 mask */
        update_card_options(ui, st);
        if(ui->selected == CARD_NONE) {
            show_card(ui);
            return;
        }
        int count = (int)layout->card_count;
        int i = 0;
        while(i < count && layout->cards[i] != ui->selected) ++i;
        /* 只走一圈，跳过设置中已关闭的卡片。 */
        for(int n = 1; n <= count; ++n) {
            int k = ((i + direction * n) % count + count) % count;
            if(ui->mask & (UINT32_C(1) << layout->cards[k])) {
                ui->selected = layout->cards[k];
                break;
            }
        }
        show_card(ui);
    }
    if(st) apply_card(ui, st);
}

void cluster_demo_connect(ui_node_t *node, uint8_t state, const char *mode, const char *bt)
{
    general_cluster_t *ui = (general_cluster_t *)node;
    ensure_card(ui, CARD_CONNECT);
    if(ui->cards[CARD_CONNECT]) connect_card_demo_set(&ui->connect, state, mode, bt);
}

void cluster_destroy(ui_node_t *node)
{
    general_cluster_t *ui = (general_cluster_t *)node;
    ui_dial_sweep_cancel(&ui->sweep, lv_obj_get_display(node->root));
    ov_door_destroy(&ui->door);
    ov_tire_destroy(&ui->tire_overlay);
    ov_cruise_destroy(&ui->cruise_overlay);
    ov_radar_destroy(&ui->radar);
    ov_tips_destroy(&ui->tips);
    lv_obj_delete(node->root);
    node->root = NULL;
    /* 对象树不再引用主题持有的图片，才可释放其像素数据。 */
    ui->layout->destroy_face(ui);
    ui_assets_release_image(&ui->turns.left_dsc);
    ui_assets_release_image(&ui->turns.right_dsc);
    for(size_t i = 0; i < ARRAY_COUNT(ui->cruise.dsc); ++i) ui_assets_release_image(&ui->cruise.dsc[i]);
}
