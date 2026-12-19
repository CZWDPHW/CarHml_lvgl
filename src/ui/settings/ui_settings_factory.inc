/* Included by the settings page to share its command and row helpers. */
static const char *const factory_names[] = {
    "Total mileage", "Fuel tank", "Data debug: unavailable", "Tire display",
    "Car model", "Function switches", "Door display", "Radar", "4WD display",
    "Fuel filler right", "Right hand drive", "Boot logo", "Confirm / back"
};

static ui_settings_logo_cb_t s_logo_cb;
enum { FACTORY_LOGO_ROW = 11 };

void ui_settings_page_set_logo_cb(ui_settings_logo_cb_t cb)
{
    s_logo_cb = cb;
}

static void logo_dialog_create(ui_settings_page_t *p)
{
    lv_obj_t *box = p->logo_dialog = make_list(p->body);
    lv_obj_set_pos(box, 27, 12);
    lv_obj_set_size(box, SETTINGS_W - 54, 242);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x102339), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_90, 0);
    lv_obj_set_style_radius(box, 12, 0);
    p->logo_message = make_label(box, "", UI_TEXT(26), UI_COLOR_WHITE);
    p->logo_hint = make_label(box, "", UI_TEXT(26), UI_COLOR_WHITE);
    lv_obj_align(p->logo_message, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_align(p->logo_hint, LV_ALIGN_TOP_MID, 0, 90);
    p->logo_ok = make_row(box, 60, 154, 190, ROW_H, "");
    p->logo_cancel = make_row(box, 290, 154, 190, ROW_H, "");
}

static void logo_render(ui_settings_page_t *p)
{
    ui_logo_state_t state = p->st.logo_state;
    bool confirm = state == UI_LOGO_CONFIRM, busy = state == UI_LOGO_UPDATING;
    uint8_t lang = model_language();
    ui_settings_text_id_t message = busy ? UI_TEXT_LOGO_UPDATING :
        state == UI_LOGO_FAILED ? UI_TEXT_LOGO_FAILED :
        s_settings && s_settings->values.boot_logo_on ? UI_TEXT_LOGO_DISABLE : UI_TEXT_LOGO_ENABLE;
    lv_obj_remove_flag(p->logo_dialog, LV_OBJ_FLAG_HIDDEN);
    ui_settings_label_set_id(p->logo_message, message, lang);
    lv_obj_set_flag(p->logo_hint, LV_OBJ_FLAG_HIDDEN, !confirm && !busy);
    ui_settings_label_set_id(p->logo_hint, busy ? UI_TEXT_LOGO_POWER : UI_TEXT_LOGO_RESTART, lang);
    lv_obj_set_flag(p->logo_ok, LV_OBJ_FLAG_HIDDEN, !confirm);
    lv_obj_set_flag(p->logo_cancel, LV_OBJ_FLAG_HIDDEN, busy);
    lv_obj_set_x(p->logo_cancel, confirm ? 290 : 175);
    ui_settings_label_set_id(lv_obj_get_child(p->logo_ok, 0), UI_TEXT_CONFIRM, lang);
    ui_settings_label_set_id(lv_obj_get_child(p->logo_cancel, 0),
                             confirm ? UI_TEXT_CANCEL : UI_TEXT_BACK, lang);
    row_style(p->logo_ok, p->st.logo_confirm, true);
    row_style(p->logo_cancel, !confirm || !p->st.logo_confirm, true);
}

static bool logo_key(ui_settings_page_t *p, uint8_t code)
{
    ui_settings_state_t *st = &p->st;
    if(st->logo_state == UI_LOGO_UPDATING) return true;
    if(st->logo_state == UI_LOGO_CONFIRM && (code == UI_KEY_UP || code == UI_KEY_DOWN ||
       code == UI_KEY_LEFT || code == UI_KEY_RIGHT)) st->logo_confirm = !st->logo_confirm;
    if(code != UI_KEY_OK) return true;
    if(st->logo_state != UI_LOGO_CONFIRM || !st->logo_confirm || !s_settings) {
        st->view = UI_SETTINGS_VIEW_FACTORY;
        return true;
    }
    bool on = !s_settings->values.boot_logo_on;
    if(!s_logo_cb) {
        /* PC and board demo only change the in-memory preview. */
        car_settings_set_boot_logo(s_settings, on);
        st->view = UI_SETTINGS_VIEW_FACTORY;
        return true;
    }
    st->logo_state = UI_LOGO_UPDATING;
    ui_settings_page_apply(p);
    lv_refr_now(NULL);
    if(!s_logo_cb(on)) st->logo_state = UI_LOGO_FAILED;
    return true;
}
static const char *const feature_names[] = {
    "Electric power steering", "Remote engine start", "Smart door lock",
    "Select unlock", "External door", "Single door unlock", "Headlight sensitivity",
    "Headlight off delay", "Emergency braking", "Rear cross traffic alert", "Auto stop", "Back"
};
static const char *const language_names[] = {
    "Chinese", "English", "Traditional Chinese", "Russian", "Spanish", "German",
    "Turkish", "Korean", "French", "Italian", "Portuguese", "Bulgarian", "Polish",
    "Romanian", "Dutch", "Czech", "Japanese", "Greek", "Arabic", "Back"
};
static unsigned factory_count(ui_settings_page_t *p)
{
    switch(p->st.view) {
    case UI_SETTINGS_VIEW_LANGUAGE: return 20;
    case UI_SETTINGS_VIEW_FACTORY_ODO: return 8;
    case UI_SETTINGS_VIEW_FACTORY_TANK: return 3;
    case UI_SETTINGS_VIEW_FACTORY_FEATURES: return 12;
    case UI_SETTINGS_VIEW_FACTORY_MODEL: return p->factory_models.valid && p->factory_models.parsed ?
        (p->factory_models.parsed > CAR_MODEL_MAX ? CAR_MODEL_MAX : p->factory_models.parsed) + 1U : 2U;
    default: return 13;
    }
}
static void factory_render(ui_settings_page_t *p)
{
    unsigned count = factory_count(p);
    car_settings_values_t *v = s_settings ? &s_settings->values : NULL;
    lv_obj_remove_flag(p->factory_list, LV_OBJ_FLAG_HIDDEN);
    for(unsigned i = 0; i < 20; ++i) {
        lv_obj_t *r = p->factory_rows[i];
        if(i >= count) { lv_obj_add_flag(r, LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_remove_flag(r, LV_OBJ_FLAG_HIDDEN);
        char text[160];
        bool enabled = true;
        switch(p->st.view) {
        case UI_SETTINGS_VIEW_LANGUAGE:
            enabled = i < 2 || i == 19;
            snprintf(text, sizeof(text), "%s%s%s", language_names[i],
                !enabled ? " : unsupported" : "", v && v->language == i ? " *" : "");
            break;
        case UI_SETTINGS_VIEW_FACTORY_ODO: {
            unsigned digits = 6;
            if(i < digits) snprintf(text, sizeof(text), "%u: %u", i + 1, p->st.factory_digits[i]);
            else snprintf(text, sizeof(text), "%s", i == digits ?
                (p->st.factory_error ? "Wrong password" : "Confirm") : "Cancel / back");
            break;
        }
        case UI_SETTINGS_VIEW_FACTORY_FEATURES:
            snprintf(text, sizeof(text), "%s%s%s", feature_names[i], i < 11 && v ?
                ((v->factory_features & (1U << i)) ? " : on" : " : off") : "",
                i == 10 ? " (config only)" : "");
            break;
        case UI_SETTINGS_VIEW_FACTORY_TANK:
            snprintf(text, sizeof(text), "%s", i == 0 ? "57 L" : i == 1 ? "69 L" : "Back");
            enabled = i == 2 || s_cmd_cb;
            break;
        case UI_SETTINGS_VIEW_FACTORY_MODEL:
            snprintf(text, sizeof(text), "%s", i == count - 1 ? "Back" :
                !p->factory_models.valid || !p->factory_models.parsed ? "No model data" : p->factory_models.entries[i].name);
            enabled = i == count - 1 || (s_cmd_cb && p->factory_models.valid && p->factory_models.parsed);
            break;
        default: {
            if(i == FACTORY_LOGO_ROW) {
                ui_settings_label_set_id(lv_obj_get_child(r, 0),
                    v && v->boot_logo_on ? UI_TEXT_LOGO_ON : UI_TEXT_LOGO_OFF, model_language());
                row_style(r, p->st.factory_index == i, v != NULL);
                continue;
            }
            int on = -1;
            if(v) {
                if(i == 3) on = v->tire_on;
                if(i == 6) on = v->door_on;
                if(i == 7) on = v->radar_on;
                if(i == 8) on = v->show_4h;
                if(i == 9) on = v->fuel_filler_right;
                if(i == 10) on = v->right_hand_drive;
            }
            enabled = i != 2 && (s_cmd_cb || (i != 7 && i != 9));
            snprintf(text, sizeof(text), "%s%s", factory_names[i],
                !enabled && i != 2 ? " : unavailable" : on < 0 ? "" : on ? " : on" : " : off");
            break;
        }
        }
        ui_settings_label_set_text(lv_obj_get_child(r, 0), text);
        row_style(r, p->st.factory_index == i, enabled);
    }
    list_center(p->factory_list, p->st.factory_index, ROW_H);
}
static bool factory_key(ui_settings_page_t *p, uint8_t code)
{
    ui_settings_state_t *st = &p->st;
    if(st->view == UI_SETTINGS_VIEW_FACTORY_PASSWORD) return password_key(p, code);
    unsigned i = st->factory_index, count = factory_count(p);
    bool digits = st->view == UI_SETTINGS_VIEW_FACTORY_ODO;
    unsigned n = 6;
    if(st->view != UI_SETTINGS_VIEW_LANGUAGE && !st->factory_unlocked) {
        password_enter(p);
        return true;
    }
    if(st->view == UI_SETTINGS_VIEW_FACTORY_LOGO) return logo_key(p, code);
    if(code == UI_KEY_UP || code == UI_KEY_DOWN) {
        if(digits && i < n) st->factory_digits[i] = (st->factory_digits[i] + (code == UI_KEY_UP ? 1 : 9)) % 10;
        else st->factory_index = (i + count + (code == UI_KEY_UP ? -1 : 1)) % count;
        return true;
    }
    if(code == UI_KEY_LEFT || code == UI_KEY_RIGHT) {
        st->factory_index = (i + count + (code == UI_KEY_LEFT ? -1 : 1)) % count;
        return true;
    }
    if(code != UI_KEY_OK) return false;
    car_settings_values_t *v = s_settings ? &s_settings->values : NULL;
    car_cmd_t cmd;
    if(st->view == UI_SETTINGS_VIEW_LANGUAGE) {
        if(i == 19) st->view = UI_SETTINGS_VIEW_SYSTEM;
        else if(i < 2 && v) car_settings_set_language(s_settings, i);
    }
    else if(digits) {
        if(i < n) st->factory_index++;
        else if(i == n + 1) {
            st->view = UI_SETTINGS_VIEW_FACTORY;
            st->factory_index = 0;
        }
        else {
            uint32_t value = 0;
            for(unsigned d = 0; d < n; ++d) value = value * 10 + st->factory_digits[d];
            if(s_cmd_cb && car_cmd_set_mileage(&cmd, value)) {
                s_cmd_cb(&cmd);
                st->view = UI_SETTINGS_VIEW_FACTORY;
                st->factory_index = 0;
            }
        }
    }
    else if(st->view == UI_SETTINGS_VIEW_FACTORY_FEATURES) {
        if(i == 11) { st->view = UI_SETTINGS_VIEW_FACTORY; st->factory_index = 5; }
        else if(v) car_settings_set_factory(s_settings, v->factory_features ^ (1U << i),
            v->tire_on, v->door_on, v->fuel_filler_right, v->fuel_tank);
    }
    else if(st->view == UI_SETTINGS_VIEW_FACTORY_TANK) {
        if(i < 2 && s_cmd_cb && v && car_cmd_set_fuel_tank(&cmd, 0, i ? 69 : 57)) {
            s_cmd_cb(&cmd);
            car_settings_set_factory(s_settings, v->factory_features, v->tire_on, v->door_on, v->fuel_filler_right, i ? 69 : 57);
        }
        if(i == 2 || s_cmd_cb) { st->view = UI_SETTINGS_VIEW_FACTORY; st->factory_index = 1; }
    }
    else if(st->view == UI_SETTINGS_VIEW_FACTORY_MODEL) {
        if(i == count - 1) { st->view = UI_SETTINGS_VIEW_FACTORY; st->factory_index = 4; }
        else if(s_cmd_cb && p->factory_models.valid && i < p->factory_models.parsed &&
                i < CAR_MODEL_MAX && car_cmd_set_car_model(&cmd, p->factory_models.entries[i].id)) s_cmd_cb(&cmd);
    }
    else if(v) {
        if(i == 12) { st->view = UI_SETTINGS_VIEW_SYSTEM; st->factory_unlocked = false; }
        else if(i == 0 || i == 1 || i == 4 || i == 5) {
            st->view = i == 0 ? UI_SETTINGS_VIEW_FACTORY_ODO : i == 1 ? UI_SETTINGS_VIEW_FACTORY_TANK :
                i == 4 ? UI_SETTINGS_VIEW_FACTORY_MODEL : UI_SETTINGS_VIEW_FACTORY_FEATURES;
            st->factory_index = 0;
            memset(st->factory_digits, 0, sizeof(st->factory_digits));
        }
        else if(i == 3 || i == 6 || i == 9) {
            if(i == 9 && !s_cmd_cb) return true;
            if(i == 9 && car_cmd_set_fuel_tank(&cmd, 2, !v->fuel_filler_right)) s_cmd_cb(&cmd);
            car_settings_set_factory(s_settings, v->factory_features, i == 3 ? !v->tire_on : v->tire_on,
                i == 6 ? !v->door_on : v->door_on, i == 9 ? !v->fuel_filler_right : v->fuel_filler_right, v->fuel_tank);
        }
        else if(i == 7 && s_cmd_cb) {
            if(car_cmd_set_radar_display(&cmd, !v->radar_on)) s_cmd_cb(&cmd);
            car_settings_set_radar_on(s_settings, !v->radar_on);
        }
        else if(i == 8) car_settings_set_show_4h(s_settings, !v->show_4h);
        else if(i == 10) car_settings_set_appearance(s_settings, v->car_color_rgb, !v->right_hand_drive);
        else if(i == FACTORY_LOGO_ROW) {
            st->view = UI_SETTINGS_VIEW_FACTORY_LOGO;
            st->logo_state = UI_LOGO_CONFIRM;
            st->logo_confirm = false;
        }
    }
    return true;
}
