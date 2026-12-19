#include "test_util.h"
#include "ui/settings/ui_settings_page.h"
#include "ui/ui_common.h"

int g_checks;
int g_failures;

static unsigned logo_calls;
static bool logo_start(bool on)
{
    ++logo_calls;
    return on;
}

static void test_logo_dialog(void)
{
    car_settings_t settings;
    car_settings_reset(&settings);
    settings.values.language = 0;
    ui_settings_page_set_settings(&settings);
    ui_settings_page_t page = {0};
    CHECK(ui_settings_page_create(&page, lv_screen_active()));
    page.st.view = UI_SETTINGS_VIEW_FACTORY;
    page.st.factory_unlocked = true;
    page.st.factory_index = 11;
    ui_settings_page_set_active(&page, true);
    const ui_key_event_t ok = {.code = UI_KEY_OK, .pressed = 1};
    const ui_key_event_t left = {.code = UI_KEY_LEFT, .pressed = 1};
    lv_obj_t *label = lv_obj_get_child(page.factory_rows[11], 0);
    CHECK(!strcmp(lv_label_get_text(label), "开机标志：开启"));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(page.st.view == UI_SETTINGS_VIEW_FACTORY_LOGO && !page.st.logo_confirm);
    CHECK(!strcmp(lv_label_get_text(page.logo_message), "确认关闭开机标志"));
    CHECK(!strcmp(lv_label_get_text(page.logo_hint), "更新后系统将自动重启"));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(page.st.view == UI_SETTINGS_VIEW_FACTORY && !car_settings_dirty(&settings));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(ui_settings_page_key(&page, &left));
    CHECK(ui_settings_page_back(&page));
    CHECK(page.st.factory_index == 11 && !car_settings_dirty(&settings));

    ui_settings_page_set_logo_cb(logo_start);
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(ui_settings_page_key(&page, &left));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(page.st.logo_state == UI_LOGO_FAILED && logo_calls == 1);
    CHECK(!strcmp(lv_label_get_text(page.logo_message), "开机标志更新失败"));
    page.st.logo_state = UI_LOGO_UPDATING;
    ui_settings_page_apply(&page);
    CHECK(!strcmp(lv_label_get_text(page.logo_message), "正在更新开机标志"));
    CHECK(!strcmp(lv_label_get_text(page.logo_hint), "请不要断电"));
    lv_tick_inc(10000);
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(page.st.logo_state == UI_LOGO_UPDATING && logo_calls == 1);
    page.st.logo_state = UI_LOGO_FAILED;
    CHECK(ui_settings_page_back(&page));
    ui_settings_page_set_logo_cb(NULL);
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(ui_settings_page_key(&page, &left));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(!settings.values.boot_logo_on && !strcmp(lv_label_get_text(label), "开机标志：关闭"));

    settings.values.language = 1;
    ui_settings_page_set_logo_cb(logo_start);
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(!strcmp(lv_label_get_text(page.logo_message), "Enable the boot logo?"));
    CHECK(!strcmp(lv_label_get_text(page.logo_hint), "The system will restart after the update"));
    CHECK(ui_settings_page_key(&page, &left));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(ui_settings_page_key(&page, &ok));
    CHECK(ui_settings_page_back(&page));
    CHECK(page.st.view == UI_SETTINGS_VIEW_FACTORY_LOGO && page.st.logo_state == UI_LOGO_UPDATING);
    CHECK(logo_calls == 2);
    ui_settings_page_set_logo_cb(NULL);
    ui_settings_page_destroy(&page);
    ui_settings_page_set_settings(NULL);
}

static void flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_display_flush_ready(display);
}

int main(void)
{
    static uint32_t pixels[1920 * 32];
    ui_lv_init();
    lv_display_t *display = lv_display_create(1920, 720);
    if(!display) return 1;
    lv_display_set_flush_cb(display, flush_cb);
    lv_display_set_buffers(display, pixels, NULL, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
    test_logo_dialog();
    lv_display_delete(display);
    lv_deinit();
    printf("Boot logo UI: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
