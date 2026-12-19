/*
 * ui_app.c - 页面舞台与样式切换
 *
 * 舞台是屏幕上的全屏透明容器，样式将自己的页面创建在舞台下。
 * 切换样式时先销毁旧组件，再创建新组件，并立即补一次当前状态。
 * 设置菜单是舞台上独立于样式的覆盖层，样式重建不丢层级状态。
 */
#include "ui/ui_app.h"

#include <string.h>
#ifdef CARMW_PLATFORM_PC
#include "src/misc/cache/instance/lv_image_cache.h"
#endif
#ifdef CARMW_PLATFORM_BOARD
#include <stdio.h>
#endif

#include "carmw/car_settings.h"
#include "ui/settings/ui_settings_page.h"
#include "ui/ui_common.h"
#include "ui/ui_i18n.h"
#include "ui/ui_session.h"
#include "ui/overlays/ui_upgrade_popup.h"

/* 设置页无按键自动关闭（Qt settingTimerOut 8000ms） */
#define SETTINGS_TIMEOUT_MS 8000U

/* 车速低于该值才允许打开设置（Qt speed < 5） */
#define SETTINGS_SPEED_LIMIT 5U

static lv_obj_t *s_stage;// 舞台容器
static ui_node_t *s_node;
static const ui_style_desc_t *s_desc;
static car_state_view_t s_last_view;
static bool s_has_view;

#ifdef CARMW_PLATFORM_BOARD
static uint32_t s_style_tick;
static bool s_waiting_for_frame;
static unsigned s_frame_flushes;

static void style_flush_finish(lv_event_t *event)
{
    lv_display_t *display = lv_event_get_target(event);
    if(!s_waiting_for_frame) return;
    ++s_frame_flushes;
    if(lv_display_flush_is_last(display)) {
        s_waiting_for_frame = false;
        fprintf(stderr, "[style] %s first_frame_ms=%u flushes=%u\n", s_desc->id,
                (unsigned)lv_tick_elaps(s_style_tick), s_frame_flushes);
    }
}
#endif

/* 设置菜单：覆盖层对象 + 跨样式保存在这里的会话状态 */
static ui_settings_page_t s_settings_page;
static bool s_settings_open;
static uint32_t s_settings_tick;// 设置页打开时间
static car_settings_t *s_settings_store;
/* 命令通道：设置页下发 + 样式切换后向 MCU 重新取数 */
static ui_app_settings_cmd_cb_t s_cmd_cb;
/* 互联会话标志：无 ZLink SDK 时由演示“已连接”或 6.6 回调置位 */
static bool s_carplay_active;
/* 仪表本体语言：0=简体中文，其它=英文；首次 apply 时同步 */
static bool s_i18n_ready;
static bool s_i18n_chinese;

static bool settings_speed_ok(void)
{
    return s_has_view && s_last_view.has_data &&
           (s_last_view.state.speed_rpm.speed_kph < SETTINGS_SPEED_LIMIT);
}

/*设置可见 = settingsPageOpen && speed < 5 */
static void settings_sync(void)
{
    bool visible = s_settings_open && settings_speed_ok();

    if(s_settings_page.root == NULL || s_settings_page.active == visible) {
        return;
    }

    ui_settings_page_set_active(&s_settings_page, visible);
}

void ui_app_settings_activity(void)
{
    s_settings_tick = lv_tick_get();
}

/*
 * 仪表本体中文化：页面 apply 会重写动态标签，中文模式下每帧补一次翻译。
 * 语言变化（或 force）时先更新全局语言，切回英文时恢复原文与字体。
 */
static void i18n_sync(bool force)
{
    bool chinese = (s_settings_store != NULL) &&
                   (s_settings_store->values.language == 0U);

    if(!force && s_i18n_ready && chinese == s_i18n_chinese) {
        if(chinese && s_node != NULL) {
            ui_i18n_apply(s_node->root);
        }
        return;
    }

    s_i18n_ready = true;
    s_i18n_chinese = chinese;
    ui_i18n_set_language(chinese);

    if(s_node != NULL) {
        ui_i18n_apply(s_node->root);
    }
}

/*
 * 创建全屏舞台容器，并给屏幕铺黑底；
 * 设置覆盖层在首次打开时创建。
 */
bool ui_app_init(void)
{
    lv_obj_t *scr;// 当前屏幕对象

    if(s_stage != NULL) {// 已初始化舞台容器
        return true;
    }

    scr = lv_screen_active();// 获取当前屏幕对象
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);// 设置屏幕背景颜色为黑色
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);// 设置屏幕背景透明度为完全不透明

    s_stage = lv_obj_create(scr);// 创建舞台容器
    lv_obj_remove_style_all(s_stage);// 移除所有样式
    lv_obj_remove_flag(s_stage, LV_OBJ_FLAG_SCROLLABLE);// 移除滚动标志
    lv_obj_set_size(s_stage, lv_pct(100), lv_pct(100));// 设置舞台容器大小为 100%
    lv_obj_set_pos(s_stage, 0, 0);// 设置舞台容器位置为 (0, 0)
    lv_obj_set_style_bg_color(s_stage, lv_color_black(), 0);// 设置舞台容器背景颜色为黑色
    lv_obj_set_style_bg_opa(s_stage, LV_OPA_COVER, 0);// 设置舞台容器背景透明度为完全覆盖

    ui_session_reset();// 重置会话状态
    ui_settings_state_init(&s_settings_page.st);// 初始化设置菜单状态
    s_settings_open = false;// 设置菜单默认关闭
#ifdef CARMW_PLATFORM_BOARD
    lv_display_add_event_cb(lv_obj_get_display(s_stage), style_flush_finish, LV_EVENT_FLUSH_FINISH, NULL);
#endif

    return true;
}

/* 先卸载当前样式组件，再销毁设置覆盖层与舞台 */
void ui_app_deinit(void)
{
    ui_upgrade_popup_destroy();
    if(s_node != NULL) {
        if(s_node->vt->on_hide != NULL) {
            s_node->vt->on_hide(s_node);
        }
        if(s_node->vt->destroy != NULL) {
            s_node->vt->destroy(s_node);
        }
        lv_free(s_node);
        s_node = NULL;
    }

    ui_settings_page_destroy(&s_settings_page);
    s_settings_open = false;
    /* 样式重建后由 main.c 重新注入设置；期间不能拿旧指针刷新 */
    s_settings_store = NULL;
    ui_settings_page_set_settings(NULL);
    s_carplay_active = false;

    if(s_stage != NULL) {
#ifdef CARMW_PLATFORM_BOARD
        s_waiting_for_frame = false;
        lv_display_remove_event_cb_with_user_data(lv_obj_get_display(s_stage), style_flush_finish, NULL);
#endif
        lv_obj_delete(s_stage);
        s_stage = NULL;
    }

    s_desc = NULL;
    s_has_view = false;
    s_i18n_ready = false;
    ui_session_reset();
}

/*
 * 切换样式：卸载旧节点 → 按描述分配并清零私有结构 → create。
 * 任一环节失败时回滚到“无样式”状态并返回 false。
 * 设置覆盖层在舞台上层，不受影响；装好后重新提到最前。
 */
static bool load_style(const char *id, bool reload)
{
    const ui_style_desc_t *desc = ui_style_find(id);

    if(desc == NULL || s_stage == NULL) {
        return false;
    }

    if(!reload && s_desc == desc && s_node != NULL) {
        return true;
    }

#ifdef CARMW_PLATFORM_BOARD
    const char *previous = s_desc ? s_desc->id : "startup";
    s_style_tick = lv_tick_get();
    s_waiting_for_frame = false;
#endif
    if(s_node != NULL) {
        if(s_node->vt->on_hide != NULL) {
            s_node->vt->on_hide(s_node);
        }
        if(s_node->vt->destroy != NULL) {
            s_node->vt->destroy(s_node);
        }
        lv_free(s_node);
        s_node = NULL;
    }

#ifdef CARMW_PLATFORM_BOARD
    uint32_t create_tick = lv_tick_get();
#endif
    s_desc = desc;
    s_node = lv_malloc(desc->node->size);

    if(s_node == NULL) {
        s_desc = NULL;
        return false;
    }

    memset(s_node, 0, desc->node->size);
    s_node->vt = desc->node;

    if(!desc->node->create(s_node, s_stage)) {
        lv_free(s_node);
        s_node = NULL;
        s_desc = NULL;
        return false;
    }

#ifdef CARMW_PLATFORM_BOARD
    uint32_t apply_tick = lv_tick_get();
#endif
    if(s_has_view && s_node->vt->apply != NULL) {
        s_node->vt->apply(s_node, &s_last_view);
    }

    i18n_sync(true);

    if(s_settings_page.root != NULL) {
        lv_obj_set_pos(s_settings_page.root, desc->settings_pos.x, desc->settings_pos.y);
        lv_obj_move_foreground(s_settings_page.root);
    }

    lv_obj_invalidate(s_stage);
#ifdef CARMW_PLATFORM_BOARD
    s_frame_flushes = 0;
    s_waiting_for_frame = true;
    fprintf(stderr, "[style] %s -> %s teardown_ms=%u create_ms=%u apply_ms=%u\n",
            previous, desc->id, (unsigned)(create_tick - s_style_tick),
            (unsigned)(apply_tick - create_tick), (unsigned)lv_tick_elaps(apply_tick));
#endif
    return true;
}

bool ui_app_set_style(const char *id)
{
    return load_style(id, false);
}

#ifdef CARMW_PLATFORM_PC
bool ui_app_reload_images(void)
{
    /* Some widgets own decoded pixels. Recreate them as well as clearing LVGL's cache. */
    static const char *last_id;
    if(s_desc) last_id = s_desc->id;
    if(!last_id || !s_stage) return false;
    lv_image_cache_drop(NULL);
    return load_style(last_id, true);
}
#endif

/* 在注册表中找到当前样式的序号，切到下一个（末尾回到开头） */
bool ui_app_next_style(void)
{
    size_t count = ui_style_count();
    size_t index = 0;

    if(count == 0) {
        return false;
    }

    if(s_desc != NULL) {
        for(size_t i = 0; i < count; i++) {
            if(ui_style_at(i) == s_desc) {
                index = i;
                break;
            }
        }
    }

    return ui_app_set_style(ui_style_at((index + 1) % count)->id);
}

/*
 * Qt SerialComManmager::sendSwitchUI：切盘后重新读取会随页面重建而丢失的数据。
 * 顺序与 Qt 一致：故障码 0x02 → 档位 0x33 → 胎压 0x0A → 高配子帧 0x16/0x1A →
 * 主/小芯片/有线版本 0x30/0x31/0x29。
 */
static void style_refresh_send(void)
{
    static const uint8_t ids[] = { 0x02U, 0x33U, 0x0AU, 0x30U, 0x31U, 0x29U };
    car_cmd_t cmd;
    uint8_t high_func = 0x1AU;

    if(s_cmd_cb == NULL) {
        return;
    }

    for(size_t i = 0U; i < sizeof(ids) / sizeof(ids[0]); ++i) {
        if(car_cmd_request(&cmd, ids[i])) {
            s_cmd_cb(&cmd);
        }
    }

    if(car_cmd_set_payload(&cmd, 0x16U, (uint8_t)CAR_OP_GET,
                           &high_func, 1U)) {
        s_cmd_cb(&cmd);
    }
}

/* 统一样式切换入口：31 与设置页共用，负责保存与 MCU 重取数 */
bool ui_app_switch_style(const char *id)
{
    const ui_style_desc_t *desc = ui_style_find(id);

    if(desc == NULL || !desc->available) {
        return false;
    }

    if(desc == s_desc && s_node != NULL) {
        return true;
    }

    if(!ui_app_set_style(desc->id)) {
        return false;
    }

    if(s_settings_store != NULL) {
        (void)car_settings_set_dial_style(s_settings_store, desc->id);
    }

    style_refresh_send();
    return true;
}

/* Qt onSteeringKeySwitch：只在当前车型的合法样式间循环 */
bool ui_app_style_switch_next(void)
{
    const ui_style_desc_t *next = ui_style_next_for_vehicle(s_desc);

    if(next == NULL || next == s_desc) {
        return false;
    }

    return ui_app_switch_style(next->id);
}

/* 当前车型由已装载样式决定；未装载时按默认样式所属车型 */
static const char *style_vehicle(void)
{
    const ui_style_desc_t *desc = (s_desc != NULL) ? s_desc : ui_style_default();

    return (desc != NULL) ? desc->vehicle : NULL;
}

size_t ui_app_style_option_count(void)
{
    return ui_style_vehicle_count(style_vehicle());
}

const ui_style_desc_t *ui_app_style_option_at(size_t index)
{
    return ui_style_vehicle_at(style_vehicle(), index);
}

/* 返回当前样式描述，供 PC 演示按钮等外部查询 */
const ui_style_desc_t *ui_app_current_style(void)
{
    return s_desc;
}

lv_obj_t *ui_app_current_root(void)
{
    return (s_node != NULL) ? s_node->root : NULL;
}

/* 设置页覆盖层的根对象（未创建时为 NULL，供测试/截图遍历） */
lv_obj_t *ui_app_settings_root(void)
{
    return s_settings_page.root;
}

/* 本地设置的单位优先于 MCU 帧里的单位位（Qt GlobalData / SettingsMgr 以设置为准） */
static void settings_override_units(void)
{
    if(s_settings_store == NULL) {
        return;
    }
    /* 温度单位 Qt 只看 SettingsMgr.tempType，不依赖单位帧 */
    s_last_view.state.units.fahrenheit =
        s_settings_store->values.unit_temperature == (uint8_t)CAR_UNIT_IMPERIAL;
    /* Local mileage preference also applies before the first MCU units frame. */
    s_last_view.state.units.mile =
        s_settings_store->values.unit_mileage == (uint8_t)CAR_UNIT_IMPERIAL;
    /* 油耗/压力保留 0/1/2 原始档位，由消费端按档位换算 */
    s_last_view.state.units.fuel_unit = s_settings_store->values.unit_fuel;
    s_last_view.state.units.pressure_unit = s_settings_store->values.unit_pressure;
    /* 行车信息显示开关同样以设置为准（Qt 直接绑定 SettingsMgr） */
    s_last_view.state.outside_temp_on = s_settings_store->values.out_temperature != 0U;
    s_last_view.state.digital_speed_on = s_settings_store->values.digital_speed_on != 0U;
    s_last_view.state.gear_on = s_settings_store->values.gear_on != 0U;
    s_last_view.state.avg_fuel_on = s_settings_store->values.avg_fuel_on != 0U;
    /* 常规设置与 ECO 指示同样直接绑定本地设置 */
    s_last_view.state.eco_indicator = s_settings_store->values.eco_indicator != 0U;
    s_last_view.state.eco_or_fuel = s_settings_store->values.eco_or_fuel != 0U;
    s_last_view.state.speed_limit_on = s_settings_store->values.speed_limit_on != 0U;
    s_last_view.state.daylight = s_settings_store->values.daylight;
    s_last_view.state.nightlight = s_settings_store->values.nightlight;
    /* 雷达与四驱可见性是本地偏好，不是 MCU 实时状态 */
    s_last_view.state.right_hand_drive = s_settings_store->values.right_hand_drive != 0U;
    s_last_view.state.radar_on = s_settings_store->values.radar_on != 0U;
    s_last_view.state.factory_hide_tire = !s_settings_store->values.tire_on;
    s_last_view.state.factory_hide_door = !s_settings_store->values.door_on;
    s_last_view.state.show_4h = s_settings_store->values.show_4h != 0U;
    /* Qt enableAutoStop：工厂功能位 bit10，控制森林人底部自动启停灯位可见性 */
    s_last_view.state.factory_auto_stop =
        (s_settings_store->values.factory_features & (1U << 10)) != 0U;
    uint32_t rgb = s_settings_store->values.car_color_rgb;
    s_last_view.state.car_color.red = (uint8_t)(rgb >> 16);
    s_last_view.state.car_color.green = (uint8_t)(rgb >> 8);
    s_last_view.state.car_color.blue = (uint8_t)rgb;
    s_last_view.state.car_color.valid = true;
}

const car_state_t *ui_app_current_state(void)
{
    return s_has_view && s_last_view.has_data ? &s_last_view.state : NULL;
}

static void settings_apply_view(void)
{
    ui_settings_page_set_trip_stats(&s_settings_page,
                                    s_last_view.state.trip_stats.drive_minutes,
                                    s_last_view.state.trip_stats.distance_km,
                                    s_last_view.state.trip_stats.avg_speed_kph,
                                    s_last_view.state.units.valid && s_last_view.state.units.mile);

    /* ECO 历史页的“当前”白柱跟随实时平均油耗（Qt GlobalData.items.avgfuel） */
    ui_settings_page_set_eco_current(&s_settings_page,
                                     s_last_view.has_data && s_last_view.state.trip.valid,
                                     s_last_view.state.trip.avg_fuel_x10);

    /* 驾驶辅助三项只显示 MCU 回读值，设置页不做本地翻转 */
    ui_settings_page_set_driver_assist(
        &s_settings_page,
        s_last_view.state.driver_assist.emergency_braking,
        s_last_view.state.driver_assist.lane_departure_warning,
        s_last_view.state.driver_assist.blind_spot_warning);
    /* 电动助力转向只显示 MCU 回读值（0x16 index 9） */
    ui_settings_page_set_steering_mode(
        &s_settings_page, s_last_view.state.driver_assist.steering_mode);
    /* 驻车辅助/底盘控制只显示 MCU 回读值（0x16 index 4~8/17~19/26/27） */
    ui_settings_page_set_parking_chassis(
        &s_settings_page, &s_last_view.state.parking_chassis);
    s_settings_page.factory_models = s_last_view.state.car_model;
    ui_settings_page_set_date(&s_settings_page, &s_last_view.state.clock);
    ui_settings_page_set_speed_warning(
        &s_settings_page, s_last_view.state.speed_warning.valid,
        s_last_view.state.speed_warning.speed_kph);
    /* 车辆设置项同样只显示 MCU 0x16 回读值 */
    ui_settings_page_set_vehicle_settings(&s_settings_page,
                                          &s_last_view.state.vehicle_setting);
    /* 保养公里数按项目注入（0x36 Status 回读） */
    ui_settings_page_set_service(&s_settings_page,
                                 &s_last_view.state.maintenance);
    ui_settings_page_set_version(
        &s_settings_page, s_last_view.state.version.main,
        s_last_view.state.version.main_valid, s_last_view.state.version.chip,
        s_last_view.state.version.chip_valid, s_last_view.state.version.wired,
        s_last_view.state.version.wired_valid);
}

/* 缓存最新快照后再转发，保证样式切换后能立即补一次状态 */
void ui_app_apply(const car_state_view_t *view)
{
    if(view == NULL) {
        return;
    }

    s_last_view = *view;
    s_has_view = true;
    settings_override_units();
    /* 互联会话是 UI 会话状态，链接层不产生，按 ui_app_set_carplay_active 注入 */
    s_last_view.state.carplay_active = s_carplay_active;

    if(s_settings_open) settings_apply_view();

    /* 会话状态与当前样式无关：样式切走期间也按快照持续消费事件计时 */
    if(view->has_data) {
        ui_session_apply(&s_last_view.state);
    }

    if(s_node != NULL && s_node->vt->apply != NULL) {
        s_node->vt->apply(s_node, &s_last_view);
    }

    i18n_sync(false);

    /* 车速超过门限时  直接隐藏设置页（settingsPageOpen 不清除） */
    settings_sync();

    /* 8 秒无按键： settingTimerOut 触发 reSettings */
    if(s_settings_open &&
       lv_tick_elaps(s_settings_tick) >= SETTINGS_TIMEOUT_MS) {//当前时间减去打开时间是否为8秒
        ui_app_settings_close();
    }
}

/* 按键事件：设置页 → 样式，逐级下发 */
void ui_app_handle_key(const ui_key_event_t *evt)
{
    if(evt == NULL || ui_upgrade_popup_active()) {
        return;
    }

    if(s_settings_open) {
        ui_app_settings_activity();
    }

    if(s_settings_open && ui_settings_page_key(&s_settings_page, evt)) {
        return;
    }
    if(s_node != NULL && s_node->vt->on_key != NULL) {
        s_node->vt->on_key(s_node, evt);
        i18n_sync(false);
    }
}

/* 注入设置存储：缓存并交给设置覆盖层 */
void ui_app_settings_set_settings(car_settings_t *settings)
{
    s_settings_store = settings;
    ui_settings_page_set_settings(settings);

    if(settings != NULL && s_settings_open) {
        ui_settings_page_refresh(&s_settings_page);
    }
}

/* 注入命令通道：设置页下发 + 样式切换后的 MCU 重取数 */
void ui_app_settings_set_cmd_cb(ui_settings_page_cmd_cb_t cb)
{
    s_cmd_cb = cb;
    ui_settings_page_set_cmd_cb(cb);
}

bool ui_app_settings_is_open(void)
{
    return s_settings_open;
}

bool ui_app_settings_visible(void)
{
    return s_settings_open && settings_speed_ok();
}

bool ui_app_settings_speed_ok(void)
{
    return settings_speed_ok();
}

bool ui_app_has_data(void)
{
    return s_has_view && s_last_view.has_data;
}

void ui_app_settings_open(void)
{
    if(ui_upgrade_popup_active() || !s_stage) return; /* 升级弹窗期间禁用 */
    if(!s_settings_page.root) {      /* 只有第一次为真 */
#ifdef CARMW_PLATFORM_BOARD
        uint32_t start = lv_tick_get();
#endif
        if(!ui_settings_page_create(&s_settings_page, s_stage)) return;
#ifdef CARMW_PLATFORM_BOARD
        fprintf(stderr, "[settings] create_ms=%u\n", (unsigned)lv_tick_elaps(start));
#endif
    }

    if(s_has_view) settings_apply_view();/* :584 把车况灌进页面 */
    s_settings_open = true;
    ui_app_settings_activity();
    /* 打开时从根页重新开始（reSettings 后必然是根页） */
    ui_settings_state_init(&s_settings_page.st);
    /* 调用方已校验车速（speed < 5），这里不受快照门控影响 */
    ui_settings_page_set_active(&s_settings_page, true);//真正显示
}

/*关闭、停表、回到根页并清空选择 */
void ui_app_settings_close(void)
{
    s_settings_open = false;
    ui_settings_state_init(&s_settings_page.st);
    ui_settings_page_set_active(&s_settings_page, false);
}

void ui_app_boot_logo_error(void)
{
    if(!s_settings_open || s_settings_page.st.view != UI_SETTINGS_VIEW_FACTORY_LOGO ||
       s_settings_page.st.logo_state != UI_LOGO_UPDATING) return;
    s_settings_page.st.logo_state = UI_LOGO_FAILED;
    ui_app_settings_activity();
    ui_settings_page_refresh(&s_settings_page);
}

/* 设置值变化后刷新显示：设置页 + 用缓存快照重刷样式，让单位/卡片立即生效 */
void ui_app_settings_refresh(void)
{
    if(s_settings_store == NULL) {
        return;
    }

    if(s_settings_open) ui_settings_page_refresh(&s_settings_page);

    /* 只重刷样式，不再走 ui_session_apply，避免重复消费事件计时 */
    if(s_has_view && s_node != NULL && s_node->vt->apply != NULL) {
        settings_override_units();
        s_node->vt->apply(s_node, &s_last_view);
    }

    i18n_sync(true);
}

uint32_t ui_app_center_card_mask(void)
{
    return (s_settings_store != NULL) ? s_settings_store->values.center_card_mask
                                      : CAR_SETTINGS_CARD_DEFAULT;//从保存的设置里取中心卡片哪些是显示
}

/* 13：子页返回上级；根页没有上级时关闭设置 */
bool ui_app_settings_back(void)
{
    if(!s_settings_open) {
        return false;
    }

    ui_app_settings_activity();
    if(ui_settings_page_back(&s_settings_page)) {
        return true;
    }

    ui_app_settings_close();
    return true;
}

bool ui_app_settings_dismiss_readonly(void)
{
    if(!ui_app_settings_visible() ||
       !ui_settings_page_dismiss_readonly(&s_settings_page)) {
        return false;
    }
    ui_app_settings_activity();
    return true;
}

/* Qt setNextOrBackIndex：根页按索引前进，子页等同上/下选择 */
void ui_app_settings_next_or_back(void)
{
    if(!s_settings_open) {
        return;
    }

    ui_app_settings_activity();
    ui_settings_page_next_or_back(&s_settings_page);
}

void ui_app_demo_media(uint8_t mode, const char *title,
                       const char *line1, const char *line2)
{
    if(s_node != NULL && s_node->vt->on_demo_media != NULL) {
        s_node->vt->on_demo_media(s_node, mode, title, line1, line2);
    }
}

void ui_app_demo_connect(uint8_t state, const char *mode_text,
                         const char *bt_name)
{
    /* Qt 在 ZLink 会话启动后置 carPlayModel=true；无 SDK 时用演示“已连接”模拟 */
    s_carplay_active = (state == 2U);

    if(s_node != NULL && s_node->vt->on_demo_connect != NULL) {
        s_node->vt->on_demo_connect(s_node, state, mode_text, bt_name);
    }
}

/* 6.6 真实互联 SDK 接入后由会话回调驱动；当前板端无调用则保持 false */
void ui_app_set_carplay_active(bool active)
{
    s_carplay_active = active;
}
