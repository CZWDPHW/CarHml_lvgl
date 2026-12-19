/* PageCarColor: both controls edit the same local instrument color. */
static const struct {
    uint32_t rgb;
    ui_settings_text_id_t name;
} color_presets[] = {
    {0xf5f5f5, UI_TEXT_PEARL_WHITE}, {0x000000, UI_TEXT_GEM_BLACK},
    {0x7e5d49, UI_TEXT_VINTAGE_BROWN}, {0xd8a011, UI_TEXT_RACING_YELLOW},
    {0x890400, UI_TEXT_VIVID_RED}, {0x95999c, UI_TEXT_MATTE_SILVER},
    {0x0067a5, UI_TEXT_GEM_BLUE}, {0x1c9a75, UI_TEXT_JADE_GREEN},
};
static const uint32_t color_stops[] = {
    0xff0000, 0xffff00, 0x008000, 0x0000ff, 0x800080, 0xff00ff
};
enum { COLOR_PRESETS = sizeof(color_presets) / sizeof(color_presets[0]),
       COLOR_SEGMENTS = sizeof(color_stops) / sizeof(color_stops[0]) - 1 };

static uint32_t slider_rgb(unsigned percent)
{
    if(percent >= 100) return color_stops[COLOR_SEGMENTS];
    unsigned segment = percent / 20, fraction = percent % 20;
    uint32_t rgb = 0;
    for(unsigned shift = 0; shift <= 16; shift += 8) {
        unsigned from = (color_stops[segment] >> shift) & 255;
        unsigned to = (color_stops[segment + 1] >> shift) & 255;
        rgb |= ((from * (20 - fraction) + to * fraction + 10) / 20) << shift;
    }
    return rgb;
}

static uint32_t current_rgb(void)
{
    return s_settings ? s_settings->values.car_color_rgb : 0x004a6b;
}

static int preset_for_rgb(uint32_t rgb)
{
    for(int i = 0; i < COLOR_PRESETS; ++i)
        if(color_presets[i].rgb == rgb) return i;
    return -1;
}

static void color_page_render(ui_settings_page_t *page)
{
    uint32_t rgb = current_rgb();
    int selected = preset_for_rgb(rgb);
    for(int row = 0; row < 3; ++row)
        lv_obj_set_state(lv_obj_get_child(page->color_list, row), LV_STATE_USER_1,
                         page->st.color_row == row);
    for(int i = 0; i < COLOR_PRESETS; ++i)
        lv_obj_set_state(lv_obj_get_child(page->color_swatches, i), LV_STATE_CHECKED, i == selected);
    if(selected >= 0) {
        ui_settings_label_set_id(page->color_name, color_presets[selected].name, model_language());
    } else {
        char value[8];
        snprintf(value, sizeof(value), "#%06lX", (unsigned long)rgb);
        ui_settings_label_set_text(page->color_name, value);
        /* Restore the exact saved position without changing an off-gradient RGB. */
        if(slider_rgb(lv_slider_get_value(page->color_slider)) != rgb) {
            for(int pos = 0; pos <= 100; ++pos) {
                if(slider_rgb(pos) == rgb) {
                    lv_slider_set_value(page->color_slider, pos, LV_ANIM_OFF);
                    break;
                }
            }
        }
    }
    lv_obj_set_style_bg_color(page->color_slider, lv_color_hex(rgb), LV_PART_KNOB);
}

static void choose_color(ui_settings_page_t *page, uint32_t rgb)
{
    if(s_settings) car_settings_set_appearance(s_settings, rgb, s_settings->values.right_hand_drive);
    color_page_render(page);
}

static void color_touch(lv_event_t *event)
{
    ui_settings_page_t *page = lv_event_get_user_data(event);
    if(!page->active || page->st.view != UI_SETTINGS_VIEW_CAR_COLOR) return;
    ui_app_settings_activity();
    lv_obj_t *target = lv_event_get_current_target(event);
    if(target == page->color_slider) {
        page->st.color_row = 1;
        choose_color(page, slider_rgb(lv_slider_get_value(target)));
    } else if(lv_obj_get_parent(target) == page->color_swatches) {
        page->st.color_row = 0;
        choose_color(page, color_presets[lv_obj_get_index(target)].rgb);
    } else {
        (void)ui_settings_page_back(page);
    }
}

static bool color_page_key(ui_settings_page_t *page, uint8_t code)
{
    uint8_t row = page->st.color_row;
    if(code == UI_KEY_UP || code == UI_KEY_DOWN) {
        page->st.color_row = (row + (code == UI_KEY_UP ? 2 : 1)) % 3;
        return true;
    }
    if(code != UI_KEY_OK && code != UI_KEY_LEFT && code != UI_KEY_RIGHT) return false;
    bool previous = code == UI_KEY_LEFT;
    if(row == 0) {
        int current = preset_for_rgb(current_rgb());
        int next = previous ? (current <= 0 ? COLOR_PRESETS - 1 : current - 1)
                            : (current + 1) % COLOR_PRESETS;
        choose_color(page, color_presets[next].rgb);
    } else if(row == 1) {
        int pos = lv_slider_get_value(page->color_slider) + (previous ? -2 : 2);
        if(pos < 0) pos = 100;
        if(pos > 100) pos = 0;
        lv_slider_set_value(page->color_slider, pos, LV_ANIM_OFF);
        choose_color(page, slider_rgb(pos));
    } else if(code == UI_KEY_OK) {
        (void)ui_settings_page_back(page);
    }
    return true;
}

static lv_obj_t *color_controls_row(ui_settings_page_t *page, int y, ui_settings_text_id_t title)
{
    lv_obj_t *row = ui_blank_container(page->color_list);
    lv_obj_set_pos(row, LIST_X, y);
    lv_obj_set_size(row, LIST_W, 96);
    lv_obj_add_style(row, &selection_style, LV_STATE_USER_1);
    lv_obj_t *label = make_label(row, "", UI_TEXT(20), UI_COLOR_WHITE);
    lv_obj_set_pos(label, 20, 8);
    ui_settings_label_set_id(label, title, model_language());
    return row;
}

static void color_page_create(ui_settings_page_t *page)
{
    page->color_list = make_list(page->body);
    lv_obj_t *palette = color_controls_row(page, 0, UI_TEXT_OFFICIAL_COLORS);
    page->color_name = make_label(palette, "", UI_TEXT(20), UI_COLOR_WHITE);
    lv_obj_align(page->color_name, LV_ALIGN_TOP_RIGHT, -20, 8);
    page->color_swatches = ui_blank_container(palette);
    lv_obj_set_pos(page->color_swatches, 20, 42);
    lv_obj_set_size(page->color_swatches, 360, 48);
    for(int i = 0; i < COLOR_PRESETS; ++i) {
        lv_obj_t *swatch = ui_blank_container(page->color_swatches);
        lv_obj_set_pos(swatch, i * 46 + 2, 3);
        lv_obj_set_size(swatch, 34, 34);
        lv_obj_set_style_radius(swatch, 5, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(color_presets[i].rgb), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(swatch, lv_color_white(), 0);
        lv_obj_set_style_border_width(swatch, 1, 0);
        lv_obj_set_style_outline_color(swatch, lv_color_hex(COLOR_YELLOW), LV_STATE_CHECKED);
        lv_obj_set_style_outline_width(swatch, 2, LV_STATE_CHECKED);
        lv_obj_set_style_outline_pad(swatch, 1, LV_STATE_CHECKED);
        lv_obj_add_event_cb(swatch, color_touch, LV_EVENT_CLICKED, page);
    }

    lv_obj_t *row = color_controls_row(page, 106, UI_TEXT_DIAL_COLOR);
    /* LVGL's default renderer supports two stops per gradient. */
    for(int i = 0; i < COLOR_SEGMENTS; ++i) {
        lv_obj_t *segment = ui_blank_container(row);
        lv_obj_set_pos(segment, 20 + i * 72, 54);
        lv_obj_set_size(segment, 72, 16);
        lv_obj_set_style_bg_color(segment, lv_color_hex(color_stops[i]), 0);
        lv_obj_set_style_bg_grad_color(segment, lv_color_hex(color_stops[i + 1]), 0);
        lv_obj_set_style_bg_grad_dir(segment, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_bg_opa(segment, LV_OPA_COVER, 0);
    }
    lv_obj_t *slider = lv_slider_create(row);
    page->color_slider = slider;
    lv_obj_remove_style_all(slider);
    lv_obj_set_pos(slider, 20, 54);
    lv_obj_set_size(slider, 360, 16);
    lv_obj_set_ext_click_area(slider, 12);
    lv_slider_set_range(slider, 0, 100);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 5, LV_PART_KNOB);
    lv_obj_set_style_border_color(slider, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_border_width(slider, 2, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, color_touch, LV_EVENT_VALUE_CHANGED, page);
    lv_obj_t *back = make_row(page->color_list, LIST_X, 218, LIST_W, ROW_H, "Back");
    lv_obj_add_event_cb(back, color_touch, LV_EVENT_CLICKED, page);
}
