/* Exercise the dual dials through the production style and settings entry points. */
#include <stdio.h>
#include <string.h>

#include "ui/ui_app.h"
#include "ui/ui_common.h"
#include "ui/ui_fonts.h"

static uint32_t pixels[UI_DESIGN_W * UI_DESIGN_H];
static unsigned failures;
#define CHECK(expr) do { if(!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); ++failures; } } while(0)

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    (void)area;
    (void)data;
    lv_display_flush_ready(display);
}

static lv_obj_t *find(lv_obj_t *parent, const lv_obj_class_t *type, const char *source)
{
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); ++i) {
        lv_obj_t *obj = lv_obj_get_child(parent, (int32_t)i);
        if(lv_obj_check_type(obj, type)) {
            const char *text = NULL;
            if(type == &lv_label_class) text = lv_label_get_text(obj);
            else if(lv_image_src_get_type(lv_image_get_src(obj)) == LV_IMAGE_SRC_FILE)
                text = lv_image_get_src(obj);
            if(text && strcmp(text, source) == 0) return obj;
        }
        lv_obj_t *match = find(obj, type, source);
        if(match) return match;
    }
    return NULL;
}

static void advance(uint32_t ms)
{
    lv_tick_inc(ms);
    lv_anim_refr_now();
}

static void check_face(lv_display_t *display, car_settings_t *settings, car_state_view_t *view)
{
    lv_refr_now(display);
    lv_obj_t *root = ui_app_current_root();
    lv_obj_t *normal = lv_obj_get_child(root, 0);
    lv_obj_t *rpm = find(normal, &lv_image_class, UI_IMG("General13/rotate.png"));
    lv_obj_t *speed = find(normal, &lv_image_class, UI_IMG("General13/speed.png"));
    CHECK(rpm && speed);
    if(!rpm || !speed) return;
    rpm = lv_obj_get_parent(rpm);
    speed = lv_obj_get_parent(speed);
    lv_obj_t *left = find(rpm, &lv_image_class, UI_IMG("General13/point.png"));
    lv_obj_t *right = find(speed, &lv_image_class, UI_IMG("General13/point.png"));
    CHECK(left && right);
    if(!left || !right) return;
    CHECK(lv_image_get_rotation(left) == 2400 && lv_image_get_rotation(right) == 2400);
    advance(800);
    CHECK(lv_image_get_rotation(left) == 1200 && lv_image_get_rotation(right) == 1200);
    view->state.speed_rpm.engine_rpm = 4000;
    view->state.speed_rpm.speed_kph = 135;
    ui_app_apply(view);
    advance(800);
    CHECK(lv_image_get_rotation(left) == 0 && lv_image_get_rotation(right) == 0);
    CHECK(find(speed, &lv_label_class, "135"));
    CHECK(find(rpm, &lv_label_class, "4.0"));

    view->state.speed_rpm.speed_kph = 100;
    view->state.units.valid = false; /* No units frame is required to change this local preference. */
    CHECK(car_settings_set_unit(settings, CAR_UNIT_IMPERIAL, settings->values.unit_temperature,
                                settings->values.unit_fuel, settings->values.unit_pressure));
    ui_app_apply(view);
    advance(120);
    CHECK(lv_image_get_rotation(right) == 3227);
    lv_obj_t *number = find(speed, &lv_label_class, "62");
    lv_obj_t *unit = find(speed, &lv_label_class, "mph");
    CHECK(number && unit && find(speed, &lv_label_class, "180"));
    CHECK(car_settings_set_digital_speed_on(settings, false));
    ui_app_settings_refresh();
    CHECK(number && lv_obj_has_flag(number, LV_OBJ_FLAG_HIDDEN));
    CHECK(unit && lv_obj_has_flag(unit, LV_OBJ_FLAG_HIDDEN));
    CHECK(lv_obj_is_visible(right));
    CHECK(car_settings_set_digital_speed_on(settings, true));
    ui_app_settings_refresh();

    CHECK(find(speed, &lv_label_class, "mph") && find(speed, &lv_label_class, "180"));
    CHECK(!find(speed, &lv_label_class, "270"));

    lv_obj_t *scene_image = find(normal, &lv_image_class, UI_IMG("General12/forester.png"));
    CHECK(scene_image);
    if(!scene_image) return;
    lv_obj_t *scene = lv_obj_get_parent(scene_image);
    CHECK(lv_obj_is_visible(scene));
    ui_key_event_t next = {.code = UI_KEY_NEXT, .pressed = 1};
    ui_app_handle_key(&next);
    CHECK(!lv_obj_is_visible(scene));
    /* 关掉当前所在的轮胎卡：应回落到 cards[] 里第一张可用的卡（导航场景） */
    CHECK(car_settings_set_center_card_mask(settings,
          CAR_SETTINGS_CARD_DEFAULT & ~(UINT32_C(1) << CAR_CARD_TIRE)));
    ui_app_settings_refresh();
    CHECK(lv_obj_is_visible(scene));
    /* 预建的导航卡也要遵循全关状态，重新勾选后恢复。 */
    CHECK(car_settings_set_center_card_mask(settings, 0U));
    ui_app_settings_refresh();
    CHECK(!lv_obj_is_visible(scene));
    ui_app_handle_key(&next);
    CHECK(!lv_obj_is_visible(scene));
    CHECK(car_settings_set_center_card_mask(settings, CAR_SETTINGS_CARD_DEFAULT));
    ui_app_settings_refresh();
    CHECK(lv_obj_is_visible(scene));
    view->state.warnings.levels[2] = CAR_WARN_ON;
    view->state.warnings.levels[23] = CAR_WARN_ON;
    ui_app_apply(view);
    lv_obj_t *engine = find(root, &lv_image_class, UI_IMG("WarnIcon/engine_faulty.png"));
    lv_obj_t *brake = find(root, &lv_image_class, UI_IMG("WarnIcon/park.png"));
    lv_obj_update_layout(root);
    CHECK(engine && brake && lv_obj_is_visible(engine) && lv_obj_is_visible(brake));
    CHECK(engine && lv_obj_get_x(engine) == 1430);
    ui_app_set_carplay_active(true);
    ui_app_apply(view);
    lv_obj_update_layout(root);
    CHECK(!lv_obj_is_visible(normal));
    CHECK(engine && lv_obj_is_visible(engine) && lv_obj_get_x(engine) == 40);
    ui_app_handle_key(&next);
    ui_app_set_carplay_active(false);
    ui_app_apply(view);
    lv_obj_update_layout(root);
    CHECK(lv_obj_is_visible(normal) && lv_obj_is_visible(scene));
    CHECK(engine && lv_obj_get_x(engine) == 1430);
    lv_refr_now(display);
}

/* Violet 没有模式文字，背景仍应跟随驾驶模式切换并在退出时隐藏。 */
static void check_violet_background(car_state_view_t *view)
{
    static const struct {
        uint8_t mode;
        const char *image;
    } cases[] = {
        {3, UI_IMG("General12/sport.png")},
        {4, UI_IMG("General12/sport_plus.png")},
        {6, UI_IMG("General12/desert.png")},
        {7, UI_IMG("General12/snow.png")},
        {8, UI_IMG("General12/mud.png")},
    };
    CHECK(ui_app_set_style("violet_twin"));
    lv_obj_t *root = ui_app_current_root();
    lv_obj_t *background = NULL;
    view->state.drive_mode_valid = true;
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        view->state.drive_mode = cases[i].mode;
        ui_app_apply(view);
        lv_obj_update_layout(root);
        lv_obj_t *image = find(root, &lv_image_class, cases[i].image);
        CHECK(image && lv_obj_is_visible(image));
        if(!image) return;
        if(!background) background = image;
        CHECK(image == background);
    }
    view->state.drive_mode = 1;
    ui_app_apply(view);
    CHECK(!lv_obj_is_visible(background));
    view->state.drive_mode = 7;
    ui_app_apply(view);
    CHECK(lv_obj_is_visible(background));
    view->state.drive_mode_valid = false;
    ui_app_apply(view);
    CHECK(!lv_obj_is_visible(background));
}

int main(void)
{
    ui_lv_init();
    lv_display_t *display = lv_display_create(UI_DESIGN_W, UI_DESIGN_H);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display, pixels, NULL, sizeof(pixels), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    CHECK(ui_app_init());
    car_settings_t settings;
    car_settings_reset(&settings);
    ui_app_settings_set_settings(&settings);
    car_state_view_t view = {.has_data = true};
    car_state_init(&view.state);
    view.state.speed_rpm.valid = true;
    view.state.units.valid = true;
    view.state.fuel.valid = true;
    view.state.fuel.percent = 62;
    view.state.coolant.valid = true;
    view.state.coolant.percent = 48;
    view.state.gear.valid = true;
    strcpy(view.state.gear.text, "D");
    view.state.clock.valid = true;
    view.state.clock.hour = 12;
    view.state.clock.minute = 0;
    view.state.mileage.valid = true;
    view.state.mileage.odometer_raw = 112232;
    view.state.mileage.trip_type = 1;
    view.state.mileage.trip_a_raw = 3998;
    view.state.drive_mode_valid = true;
    view.state.drive_mode = 1;
    ui_app_apply(&view);
    CHECK(ui_app_switch_style("general13"));
    check_face(display, &settings, &view);
#ifdef CARMW_PLATFORM_PC
    CHECK(ui_app_reload_images());
    CHECK(strcmp(ui_app_current_style()->id, "general13") == 0);
    CHECK(find(ui_app_current_root(), &lv_image_class, UI_IMG("General13/speed.png")));
    lv_refr_now(display);
#endif
    unsigned expected_timers = 0;
    for(unsigned i = 0; i < 3; ++i) {
        CHECK(ui_app_style_switch_next());
        CHECK(ui_app_style_switch_next());
        CHECK(ui_app_style_switch_next());
        CHECK(strcmp(ui_app_current_style()->id, "general13") == 0);
        lv_refr_now(display);
        advance(100);
        unsigned timers = 0;
        for(lv_timer_t *t = lv_timer_get_next(NULL); t; t = lv_timer_get_next(t)) ++timers;
        if(i == 0) expected_timers = timers;
        CHECK(timers == expected_timers);
    }
    check_violet_background(&view);
    ui_app_deinit();
    advance(2000);
    lv_display_delete(display);
    return failures ? 1 : 0;
}
