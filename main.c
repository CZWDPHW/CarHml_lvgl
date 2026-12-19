/*
 * main.c - 仪表页入口（LVGL 9.5 + carmw）
 *
 * PC   (CARMW_PLATFORM_PC)    ：SDL2 窗口 + 内存串口 + 假 MCU + 协作式 pump
 * 板子 (CARMW_PLATFORM_BOARD) ：/dev/fb0 + 真实串口 + 后台收帧线程
 *
 * 两种模式共用同一套 carmw 中间件和 UI 样式，只有数据源/驱动方式不同。
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "lvgl.h"

#include "carmw/car_link.h"
#include "carmw/car_color.h"
#include "carmw/car_state.h"
#include "ui/ui_app.h"
#include "ui/ui_boot.h"
#include "ui/ui_common.h"
#include "ui/car_ui_key.h"
#include "demo_controls.h"
#include "ui/overlays/ov_tips.h"

#if defined(CARMW_PLATFORM_BOARD)
#include <signal.h>
#include <unistd.h>

#include "carmw/car_port_posix.h"
#include "carmw/car_port_memory.h"
#include "carmw/car_protocol.h"
#include "carmw/car_settings.h"
#include "carmw/car_settings_saver.h"
#include "carmw/car_boot_logo.h"
#else
#include "carmw/car_command.h"
#include "carmw/car_port_memory.h"
#include "carmw/car_protocol.h"
#include "ui/ui_snapshot.h"
#include <SDL2/SDL.h>
#include <unistd.h>
#include <signal.h>
#endif

#include "carmw/car_log_cleanup.h"
#include "ui/settings/ui_settings_page.h"
#include "ui/ui_display.h"
#include "ui/overlays/ui_upgrade_popup.h"

#if defined(CARMW_PLATFORM_BOARD)
static bool settings_cleanup_start(void)
{
    return car_log_cleanup_start(CAR_LOG_CLEANUP_ROOT);
}

static unsigned settings_cleanup_status(void)
{
    return (unsigned)car_log_cleanup_status();
}
#endif

#define WINDOW_WIDTH 1920
#define WINDOW_HEIGHT 720
#if defined(CARMW_PLATFORM_BOARD)
/* Keep snapshot sampling, animation and display timers on the same cadence. */
#define REFRESH_MS LV_DEF_REFR_PERIOD
#else
#define REFRESH_MS 20
#endif

#if defined(CARMW_PLATFORM_BOARD)
#define SERIAL_DEVICE "/dev/ttyS1"
#define SERIAL_BAUD 115200
#define PERF_REPORT_MS 2000U

static car_port_posix_t s_posix;
static uint64_t s_perf_window_start_ms;
static uint32_t s_perf_handler_count;
static uint64_t s_perf_handler_total_us;
static uint64_t s_perf_handler_max_us;
static uint64_t s_perf_render_start_us;
static uint64_t s_perf_render_total_us;
static uint64_t s_perf_render_max_us;
static uint32_t s_perf_render_count;
static uint32_t s_perf_slow_render_count;
static uint64_t s_perf_previous_render_us;
static uint64_t s_perf_frame_gap_max_us;
static uint64_t s_perf_flush_start_us;
static uint64_t s_perf_flush_total_us;
static volatile sig_atomic_t s_quit;

static void on_quit_signal(int signo)
{
    (void)signo;
    s_quit = 1;
}

static int ui_should_quit(void)
{
    return s_quit != 0;
}

#else
static int ui_should_quit(void)
{
    return 0; /* 关闭 SDL 窗口时由驱动直接退出进程 */
}
#endif

/* 假 MCU 演示：PC 常开，BOARD 由 --demo 或 CARMW_DEMO=1 开启 */
static car_port_memory_t s_mem;
#if defined(CARMW_PLATFORM_BOARD)
static bool s_demo_mode;
#else
/* --settings：设置页验证开关，见 settings_demo_parse_args */
static bool s_settings_demo;
#endif
static car_port_t s_port;
static car_link_t s_link;//全局基础串口
static lv_timer_t *s_refresh_timer;

#if defined(CARMW_PLATFORM_BOARD)
/* 本地持久设置：运行期只在内存，ACC 关闭统一落盘 */
static car_settings_t s_settings;
static car_settings_saver_t s_settings_saver;
static car_boot_logo_t s_logo;
static car_upgrade_t *s_upgrade;
static car_upgrade_status_t s_upgrade_status;
static bool s_upgrade_reboot_started;
static bool s_upgrade_reboot_blocked;
static bool s_upgrade_reboot;
static uint32_t s_upgrade_reboot_tick;
#else
/* Simulator preferences share the board settings format. */
static car_settings_t s_settings;
static car_settings_t s_dashboard_preferences;
static bool s_color_save_pending;
static uint32_t s_color_edit_tick;

static void flush_dashboard_preferences(void)
{
    if(!s_dashboard_preferences.loaded) return;
    car_settings_t snapshot;
    uint64_t version = car_settings_snapshot(&s_dashboard_preferences, &snapshot);
    if(version && !car_settings_save(&snapshot, version, &s_dashboard_preferences))
        fprintf(stderr, "Could not save dashboard preferences to %s\n", s_dashboard_preferences.path);
    s_color_save_pending = false;
}

static void load_dashboard_preferences(void)
{
    car_settings_reset(&s_settings);
    char *directory = SDL_GetPrefPath(NULL, "car_dashboard_lvgl");
    if(!directory) return;
    char path[sizeof(s_dashboard_preferences.path)];
    int length = snprintf(path, sizeof(path), "%sdashboard.cfg", directory);
    SDL_free(directory);
    if(length < 0 || (size_t)length >= sizeof(path)) return;
    if(!car_settings_load(&s_dashboard_preferences, path)) {
        s_dashboard_preferences.loaded = false;
        return;
    }

    /* Multiple PC demos may be open. Each writer stages its own atomic rename. */
    length = snprintf(s_dashboard_preferences.tmp_path, sizeof(s_dashboard_preferences.tmp_path),
                      "%s.%lu", path, (unsigned long)getpid());
    if(length < 0 || (size_t)length >= sizeof(s_dashboard_preferences.tmp_path)) {
        s_dashboard_preferences.loaded = false;
        return;
    }
    (void)car_settings_set_dial_style(&s_settings, s_dashboard_preferences.values.dial_style);
    s_settings.values.digital_speed_on = s_dashboard_preferences.values.digital_speed_on;
    s_settings.values.car_color_rgb = s_dashboard_preferences.values.car_color_rgb;
    atexit(flush_dashboard_preferences);
}

static void save_dashboard_preferences(uint32_t mask)
{
    if(!s_dashboard_preferences.loaded) return;
    if(mask & CAR_SETTINGS_CHANGED_APPEARANCE) {
        if(car_settings_set_appearance(&s_dashboard_preferences, s_settings.values.car_color_rgb,
                                       s_dashboard_preferences.values.right_hand_drive)) {
            s_color_save_pending = true;
            s_color_edit_tick = lv_tick_get();
        }
    }
    if(!(mask & (CAR_SETTINGS_CHANGED_DIAL_STYLE | CAR_SETTINGS_CHANGED_DIGITAL_SPEED))) return;
    (void)car_settings_set_dial_style(&s_dashboard_preferences, s_settings.values.dial_style);
    (void)car_settings_set_digital_speed_on(&s_dashboard_preferences, s_settings.values.digital_speed_on != 0U);
    flush_dashboard_preferences();
}
#endif

/* 设置变更 -> 刷新设置页显示（设置者线程内同步回调） */
static void settings_changed(void *user, uint32_t mask)
{
    (void)user;
#if defined(CARMW_PLATFORM_BOARD)
    (void)mask;
#else
    save_dashboard_preferences(mask);
#endif
    ui_app_settings_refresh();
}

/* 注入给设置页：常规设置的背光/超速报警直接下发到 MCU */
static void settings_send_cmd(const car_cmd_t *cmd)
{
#if defined(CARMW_PLATFORM_BOARD)
    if(s_upgrade_status.visible) return;
#endif
    (void)car_link_exec(&s_link, cmd);
}

#if defined(CARMW_PLATFORM_BOARD)
static bool settings_logo_start(bool on)
{
    if(s_demo_mode || s_logo.pending || !car_upgrade_hold_for_logo(s_upgrade)) return false;
    if(!car_boot_logo_start(&s_logo, &s_settings_saver, "/opt/car", on)) {
        car_upgrade_release_logo(s_upgrade);
        return false;
    }
    return true;
}

static void logo_tick(void)
{
    if(!s_logo.pending || s_logo.pid <= 0) return;
    car_boot_logo_result_t result=car_boot_logo_poll(&s_logo);
    if(result == CAR_BOOT_LOGO_FAILED) {
        car_upgrade_release_logo(s_upgrade);
        ui_app_boot_logo_error();
    } else if(result == CAR_BOOT_LOGO_WRITTEN || result == CAR_BOOT_LOGO_CURRENT) {
        /* The settings dialog already confirmed the restart. */
        s_upgrade_reboot=true;
        s_quit=1;
    }
}

static bool upgrade_logo_enabled(void *user)
{
    (void)user;
    return s_settings.values.boot_logo_on != 0;
}

static bool upgrade_save_settings(void *user)
{
    (void)user;
    return car_settings_saver_flush(&s_settings_saver,CAR_SETTINGS_SAVE_BUDGET_MS);
}

static void upgrade_tick(void)
{
    bool was_visible=s_upgrade_status.visible;
    bool was_busy=s_upgrade_status.busy;
    car_upgrade_poll(s_upgrade,&s_upgrade_status);
    if(s_upgrade_status.busy && !was_busy) {
        s_upgrade_reboot_blocked=false; s_upgrade_reboot_started=false;
    }
    if(s_upgrade_status.visible && !was_visible) ui_app_settings_close();
    unsigned seconds=5;
    if(s_upgrade_status.finished && s_upgrade_status.reboot_required && !s_upgrade_reboot_blocked) {
        if(!s_upgrade_reboot_started) {
            s_upgrade_reboot_started=true; s_upgrade_reboot_tick=lv_tick_get();
        }
        uint32_t elapsed=lv_tick_elaps(s_upgrade_reboot_tick);
        seconds=elapsed>=5000?0:(5000-elapsed+999)/1000;
        if(elapsed>=5000) {
            if(upgrade_save_settings(NULL)) { s_upgrade_reboot=true; s_quit=1; }
            else {
                s_upgrade_reboot_blocked=true;
                ui_upgrade_popup_restart_failed();
                fprintf(stderr,"upgrade: refusing reboot because settings could not be saved\n");
            }
        }
    } else if(!s_upgrade_status.reboot_required) {
        s_upgrade_reboot_started=false;
    }
    ui_upgrade_popup_update(&s_upgrade_status,s_settings.values.language,seconds);
}
#endif

/*
 * 启动样式取持久设置；仅接受当前车型的可用样式。
 * 旧配置里的占位样式（general1）或未知 id 回落到默认样式。
 */
static const char *settings_start_style(void)
{
    const ui_style_desc_t *desc = ui_style_find(s_settings.values.dial_style);
    const ui_style_desc_t *def = ui_style_default();

    if(def == NULL) {
        return NULL;
    }

    if(desc == NULL || !desc->available ||
       strcmp(desc->vehicle, def->vehicle) != 0) {
        return def->id;
    }

    return desc->id;
}

/* ------------------------------------------------------------------ */
/* 假 MCU（PC 常开；BOARD 演示模式复用同一套帧）                        */
/* ------------------------------------------------------------------ */

static void push_frame(uint8_t cmd_id, uint8_t op,
                       const uint8_t *payload, uint16_t len)
{
    uint8_t frame[CAR_FRAME_OVERHEAD + CAR_CMD_PAYLOAD_MAX];
    size_t frame_len;

    if(len > CAR_CMD_PAYLOAD_MAX) {
        return;
    }

    frame_len = car_frame_encode(cmd_id, op, payload, len, frame, sizeof(frame));

    if(frame_len != 0) {
        car_port_memory_push(&s_mem, frame, frame_len);
    }
}

/* 处理屏发出的字节：对初始化请求回 STATUS{0x01}（演示与固定场景共用） */
static void fake_mcu_service(void)
{
    uint8_t buffer[256];
    size_t count = car_port_memory_take(&s_mem, buffer, sizeof(buffer));
    size_t offset = 0;

    while(offset < count) {
        if(buffer[offset] == CAR_FRAME_HEAD) {
            car_frame_view_t view;

            if(!car_frame_inspect(buffer + offset, count - offset, &view)) {
                break;
            }

            if(view.cmd_id == 0x00 && view.op == (uint8_t)CAR_OP_SET_GET) {
                const uint8_t initialized[1] = {0x01};
                push_frame(0x00, (uint8_t)CAR_OP_STATUS, initialized, 1);
            }

            offset += (size_t)CAR_FRAME_OVERHEAD + view.len;
        }
        else {
            offset++; /* 单字节 ACK/NACK */
        }
    }
}

#if !defined(CARMW_PLATFORM_BOARD)
/* ------------------------------------------------------------------ */
/* PC 固定场景（仅 PC 演示用，板端不编译）                             */
/*                                                                    */
/* 目的：截图/页面验收时关闭自动轮播与真实时钟，用一组固定输入复现      */
/* 同一状态。场景 ID 稳定，重复运行必须得到相同数值与图层。             */
/* ------------------------------------------------------------------ */

/* 各组警示灯的故障码，全部按常亮下发；超过 15 个码时按帧上限分包 */
static const uint8_t s_codes_top[] = {16, 12, 15, 229, 9, 11, 10};
static const uint8_t s_codes_left[] = {
    5, 23, 46, 91, 24, 210, 216, 228, 107, 108, 207, 19, 20, 49, 52,
    50, 51, 8, 204, 232, 233, 234, 235, 220, 13, 14, 6, 4, 59, 129, 173, 7,
    35, 212, 70, 209, 153, 186, 198,
};
static const uint8_t s_codes_right[] = {
    206, 25, 139, 140, 241, 203, 36, 33, 238, 236, 237, 222, 17, 18, 3,
};
static const uint8_t s_codes_bottom[] = {2, 27, 219, 28, 26, 30, 94};

/* 调试全亮：四组码合并 + 小车门 22，供 lamps_all 场景一次性下发 */
static const uint8_t s_codes_all[] = {
    16, 12, 15, 229, 9, 11, 10, 22,64,44,211,
    5, 23, 46, 91, 24, 210, 216, 228, 107, 108, 207, 19, 20, 49, 52,
    50, 51, 8, 204, 232, 233, 234, 235, 220, 13, 14, 6, 4, 59, 129, 173, 7,
    35, 212, 70, 209, 153, 186, 198,
    206, 25, 139, 140, 241, 203, 36, 33, 238, 236, 237, 222, 17, 18, 3,
    2, 27, 219, 28, 26,
};

#define SCENARIO_NO_INJECT 0xFFU

typedef struct {
    const char *id;          /* 稳定场景 ID，命令行 --scenario=<id> */
    uint16_t speed_kph;
    uint16_t rpm;
    uint8_t gear_pos;        /* 'P' / 'R' / 'N' / 'D' */
    bool mile;               /* true 走英里制 */
    uint8_t card;            /* 中心卡片序号，0 = 导航 */
    uint8_t door_bits;       /* 0 全关；位映射同 Qt 非右舵 */
    uint8_t tire_state;      /* 1 正常 / 2 偏低（触发胎压覆盖层） */
    bool radar_on;
    bool cruise_on;
    bool fuel_low;
    uint16_t tips_id;        /* 0 不弹通用提示 */
    uint8_t media_mode;      /* SCENARIO_NO_INJECT 不注入 */
    uint8_t connect_state;   /* SCENARIO_NO_INJECT 不注入 */
    const uint8_t *lamp_codes;
    uint8_t lamp_count;
    bool no_data;            /* true 时不发任何车况帧 */
} scenario_t;// 场景结构体

static const scenario_t s_scenarios[] = {
    {"normal", 100, 2000, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"unit_mile", 100, 2000, 'D', true, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"no_data", 0, 0, 'P', false, 0, 0, 0, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, true},
    {"card_nav", 100, 2000, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_4i", 100, 2000, 'D', false, 1, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_tire", 100, 2000, 'D', false, 2, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_itinerary", 100, 2000, 'D', false, 3, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_chassis", 100, 2000, 'D', false, 4, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_short_term", 100, 2000, 'D', false, 5, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_instant", 100, 2000, 'D', false, 6, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_eco", 100, 2000, 'D', false, 4, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_music", 100, 2000, 'D', false, 8, 0, 1, false, false, false, 0,
     4U, SCENARIO_NO_INJECT, NULL, 0, false},
    {"card_connect", 100, 2000, 'D', false, 9, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, 2U, NULL, 0, false},
    {"overlay_door", 40, 1400, 'P', false, 0, 0x1FU, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"overlay_tire", 40, 1400, 'D', false, 0, 0, 2, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"overlay_radar", 40, 1400, 'D', false, 0, 0, 1, true, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"overlay_cruise", 80, 1600, 'D', false, 0, 0, 1, false, true, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"lamps_top", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, s_codes_top, 7, false},
    {"lamps_left", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, s_codes_left,
     (uint8_t)(sizeof(s_codes_left) / sizeof(s_codes_left[0])), false},
    {"lamps_right", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, s_codes_right,
     (uint8_t)(sizeof(s_codes_right) / sizeof(s_codes_right[0])), false},
    {"lamps_bottom", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, s_codes_bottom,
     (uint8_t)(sizeof(s_codes_bottom) / sizeof(s_codes_bottom[0])), false},
    {"lamps_all", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, s_codes_all,
     (uint8_t)(sizeof(s_codes_all) / sizeof(s_codes_all[0])), false},
    {"fuel_low", 60, 1500, 'D', false, 0, 0, 1, false, false, true, 0,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
    {"tips_warning", 60, 1500, 'D', false, 0, 0, 1, false, false, false, 23U,
     SCENARIO_NO_INJECT, SCENARIO_NO_INJECT, NULL, 0, false},
};

static const scenario_t *s_scenario;// 当前场景指针
static bool s_scenario_error;// 场景错误标志

/* 把场景固定输入拆成各业务帧，数值与会变化的演示状态无关 */
static void scenario_push_frames(const scenario_t *sc)
{
    uint8_t payload[16];

    /* 车速 / 转速 */
    payload[0] = (uint8_t)(sc->speed_kph >> 8);
    payload[1] = (uint8_t)(sc->speed_kph & 0xFFU);
    payload[2] = (uint8_t)(sc->rpm >> 8);
    payload[3] = (uint8_t)(sc->rpm & 0xFFU);
    push_frame(0x04, (uint8_t)CAR_OP_STATUS, payload, 4);

    /* 燃油：续航 520km、油量 78%、icon_state 2 为燃油低 */
    payload[0] = (uint8_t)(520U >> 8);
    payload[1] = (uint8_t)(520U & 0xFFU);
    payload[2] = 78U;
    payload[3] = sc->fuel_low ? 2U : 1U;
    payload[4] = 65U;
    payload[5] = 0U;
    push_frame(0x06, (uint8_t)CAR_OP_STATUS, payload, 6);

    /* 档位：字符串形式，与 Qt 固定状态一致只发单字符（不带 D1..D4 序号） */
    payload[0] = 0x03U;
    payload[1] = sc->gear_pos;
    payload[2] = 0U;
    payload[3] = 0U;
    payload[4] = 0U;
    push_frame(0x33, (uint8_t)CAR_OP_STATUS, payload, 5);

    /* 里程：trip_type 1 = TRIP A；ODO 1122232 km，Trip A 399.8 km，
     * Trip B 322.2 km，与 Qt GlobalData 默认值一致 */
    payload[0] = 1U;
    payload[1] = (uint8_t)((1122232UL >> 16) & 0xFFU);
    payload[2] = (uint8_t)((1122232UL >> 8) & 0xFFU);
    payload[3] = (uint8_t)(1122232UL & 0xFFU);
    payload[4] = (uint8_t)((3998UL >> 16) & 0xFFU);
    payload[5] = (uint8_t)((3998UL >> 8) & 0xFFU);
    payload[6] = (uint8_t)(3998UL & 0xFFU);
    payload[7] = (uint8_t)((3222UL >> 16) & 0xFFU);
    payload[8] = (uint8_t)((3222UL >> 8) & 0xFFU);
    payload[9] = (uint8_t)(3222UL & 0xFFU);
    push_frame(0x08, (uint8_t)CAR_OP_STATUS, payload, 10);

    /* 单位：bit0 英里制 */
    payload[0] = sc->mile ? 0x01U : 0x00U;
    payload[1] = 0x00U;
    payload[2] = 0x00U;
    push_frame(0x39, (uint8_t)CAR_OP_STATUS, payload, 3);

    /* 车门 / 水温 */
    payload[0] = sc->door_bits;
    push_frame(0x0B, (uint8_t)CAR_OP_STATUS, payload, 1);

    payload[0] = 60U;
    payload[1] = 88U;
    payload[2] = 1U;
    push_frame(0x15, (uint8_t)CAR_OP_STATUS, payload, 3);

    /* 时钟固定为 12:34:00（24 小时制），不受本机时间影响 */
    payload[0] = 26U;
    payload[1] = 11U;
    payload[2] = 4U;
    payload[3] = 12U | 0x80U;
    payload[4] = 34U;
    payload[5] = 0U;
    push_frame(0x32, (uint8_t)CAR_OP_STATUS, payload, 6);

    /* 车外温度 22.0℃（raw 0xA8）；转向灯全灭 */
    payload[0] = 60U;
    payload[1] = 124U;
    payload[2] = 40U;
    payload[3] = 0xA8U;
    payload[4] = 70U;
    payload[5] = (uint8_t)(0x30U + 90U);
    push_frame(0x38, (uint8_t)CAR_OP_STATUS, payload, 6);

    payload[0] = 0U;
    push_frame(0x35, (uint8_t)CAR_OP_STATUS, payload, 1);

    /* 复位后统计：3h12m / 1560km / 62km/h */
    payload[0] = 0U;
    payload[1] = 85U;
    payload[2] = 0U;
    payload[3] = 62U;
    payload[4] = 0U;
    payload[5] = 0U;
    payload[6] = 192U;
    payload[7] = 0U;
    payload[8] = (uint8_t)((1560U >> 8) & 0xFFU);
    payload[9] = (uint8_t)(1560U & 0xFFU);
    push_frame(0x0C, (uint8_t)CAR_OP_STATUS, payload, 10);

    /* 短期记忆：平均油耗 8.5 / 平均车速 62 / 192min / 12km */
    payload[0] = 0x00U;
    payload[1] = 85U;
    payload[2] = 0x00U;
    payload[3] = 62U;
    payload[4] = 0x00U;
    payload[5] = 192U;
    payload[6] = 0x00U;
    payload[7] = 12U;
    push_frame(0x0E, (uint8_t)CAR_CH_TRIP, payload, 8);

    /* 瞬时油耗 8.5 L/100km；ECO 开启、评分 128 */
    payload[0] = 0x00U;
    payload[1] = 85U;
    push_frame(0x11, (uint8_t)CAR_OP_STATUS, payload, 2);

    payload[0] = 0x10U;
    payload[1] = 128U;
    push_frame(0x0F, (uint8_t)CAR_OP_STATUS, payload, 2);

    /* 底盘：转向角 64° 向右，升降 + 四驱指示全亮 */
    payload[0] = (uint8_t)(0x80U | 64U);
    payload[1] = 0x1FU;
    push_frame(0x26, (uint8_t)CAR_CH_TRAJECTORY, payload, 2);

    /* 定速巡航：设定 80km/h；车道辅助按是否演示巡航覆盖层切换 */
    payload[0] = 0x00U;
    payload[1] = sc->cruise_on ? 0x01U : 0x00U;
    payload[2] = 80U;
    payload[3] = 0x48U;
    payload[4] = 0x00U;
    push_frame(0x13, (uint8_t)CAR_OP_STATUS, payload, 5);

    payload[0] = 0x0EU;
    payload[1] = 0x00U;
    payload[2] = sc->cruise_on ? 1U : 0U;   /* laneCenter */
    payload[3] = 0x00U;
    payload[4] = sc->cruise_on ? 1U : 0U;   /* car.position */
    payload[5] = 0x00U;
    payload[6] = 0x00U;
    push_frame(0x16, (uint8_t)CAR_OP_STATUS, payload, 7);

    /* lamps_all：打开三项驾驶辅助设置，并注入驱动模式，让底部门控灯常亮 */
    if(sc->lamp_codes == s_codes_all) {
        static const uint8_t assist_idx[3] = {0x41U, 0x42U, 0x43U};
        uint8_t i;

        for(i = 0U; i < 3U; ++i) {
            payload[0] = 0x86U;
            payload[1] = assist_idx[i];
            payload[2] = 0x00U;
            push_frame(0x16, (uint8_t)CAR_OP_STATUS, payload, 3);
        }

        payload[0] = 6U;   /* 驱动模式 6：XMode 雪地前 */
        push_frame(0x19, (uint8_t)CAR_OP_STATUS, payload, 1);
    }

    /* 胎压：四轮 240/245/238/243，左前按 tire_state 取 2 触发覆盖层 */
    {
        static const uint16_t kpa[4] = {240U, 245U, 238U, 243U};
        uint8_t i;

        for(i = 0U; i < 4U; ++i) {
            uint8_t state = (i == 0U) ? sc->tire_state : 1U;

            payload[i * 2U] = (uint8_t)(((kpa[i] >> 8) & 0x0FU) |
                                        (uint8_t)(state << 4));
            payload[i * 2U + 1U] = (uint8_t)(kpa[i] & 0xFFU);
        }
        payload[8] = 0x00U;
        payload[9] = 0x00U;
        push_frame(0x0A, (uint8_t)CAR_OP_STATUS, payload, 10);
    }

    /* 泊车雷达：前 4 路有目标（颜色按路号 0/1/2 轮换），display_on 跟随场景 */
    {
        uint8_t i;

        for(i = 0U; i < 5U; ++i) {
            payload[i] = 0x3FU;
            payload[i + 5U] = 0x3FU;
        }

        if(sc->radar_on) {
            for(i = 0U; i < 4U; ++i) {
                payload[i] = (uint8_t)(((i % 3U) << 6) | (uint8_t)(20U + i * 3U));
            }
        }

        payload[10] = sc->radar_on ? 0x01U : 0x00U;
        push_frame(0x22, (uint8_t)CAR_OP_STATUS, payload, 11);
    }

    /* 警示灯：整组常亮，按 15 码/帧分包 */
    if(sc->lamp_codes != NULL) {
        uint8_t start = 0U;

        while(start < sc->lamp_count) {
            uint8_t count = (uint8_t)(sc->lamp_count - start);
            uint8_t i;

            if(count > 15U) {
                count = 15U;
            }

            payload[0] = 1U;   /* 常亮 */
            for(i = 0U; i < count; ++i) {
                payload[i + 1U] = sc->lamp_codes[start + i];
            }
            push_frame(0x02, (uint8_t)CAR_OP_STATUS, payload,
                       (uint16_t)(count + 1U));
            start = (uint8_t)(start + count);
        }
    }

    /* 通用提示：id / icon / 3 秒 */
    if(sc->tips_id != 0U) {
        payload[0] = (uint8_t)((sc->tips_id >> 8) & 0xFFU);
        payload[1] = (uint8_t)(sc->tips_id & 0xFFU);
        payload[2] = (uint8_t)sc->tips_id;
        payload[3] = 3U;
        push_frame(0x03, (uint8_t)CAR_OP_STATUS, payload, 4);
    }
}

/* 固定场景的 33ms 回调：不轮播、不读真实时钟、不注入演示媒体轮换 */
static void scenario_tick(void)
{
    const scenario_t *sc = s_scenario;

    fake_mcu_service();

    if(sc == NULL || sc->no_data) {
        return;
    }

    scenario_push_frames(sc);

    if(sc->media_mode != SCENARIO_NO_INJECT) {
        if(sc->media_mode == 0U) {
            ui_app_demo_media(0U, "FM TP", "FM RADIO", "98.5");
        }
        else {
            ui_app_demo_media(sc->media_mode, "MEDIA", "Demo Song - Demo Artist",
                              "Now playing: demo lyric line one, line two and line three.");
        }
    }

    if(sc->connect_state != SCENARIO_NO_INJECT) {
        ui_app_demo_connect(sc->connect_state, "CarPlay", "DASH-BT");
    }
}

/* 解析 --scenario=<id>；没有该参数返回 NULL（走普通演示） */
static const scenario_t *scenario_parse(int argc, char **argv)
{
    size_t i;

    for(i = 1; i < (size_t)argc; ++i) {
        const char *arg = argv[i];
        const char *id;
        size_t s;

        if(strncmp(arg, "--scenario=", 11) != 0) {
            continue;
        }

        id = arg + 11;

        for(s = 0; s < sizeof(s_scenarios) / sizeof(s_scenarios[0]); ++s) {
            if(strcmp(id, s_scenarios[s].id) == 0) {
                return &s_scenarios[s];
            }
        }

        fprintf(stderr, "unknown scenario: %s\n", id);
        fprintf(stderr, "available:");
        for(s = 0; s < sizeof(s_scenarios) / sizeof(s_scenarios[0]); ++s) {
            fprintf(stderr, " %s", s_scenarios[s].id);
        }
        fprintf(stderr, "\n");

        s_scenario_error = true;
        return NULL;
    }

    return NULL;
}

/* --snapshot=<path>：配合 SIGUSR1 在当前界面状态下截一张 PNG（PC 专用，用于 D1 视觉对比） */
static const char *s_snapshot_path;
static volatile sig_atomic_t g_snapshot_requested;

static void on_snapshot_signal(int signo)
{
    (void)signo;
    g_snapshot_requested = 1;
}

static const char *snapshot_parse(int argc, char **argv)
{
    size_t i;

    for(i = 1; i < (size_t)argc; ++i) {
        if(strncmp(argv[i], "--snapshot=", 11) == 0) {
            return argv[i] + 11;
        }
    }

    return NULL;
}

/*
 * --car-color=#RRGGBB：覆盖车身颜色。
 * 颜色属本地设置而非串口数据，因此在取到快照后覆盖视图字段。
 */
static bool s_car_color_set;
static car_color_t s_car_color;

static void car_color_parse_args(int argc, char **argv)
{
    size_t i;

    for(i = 1; i < (size_t)argc; ++i) {
        if(strncmp(argv[i], "--car-color=", 12) != 0) {
            continue;
        }
        if(car_color_parse(argv[i] + 12, &s_car_color)) {
            s_car_color_set = true;
        }
        else {
            fprintf(stderr, "invalid --car-color (want #RRGGBB): %s\n", argv[i] + 12);
        }
    }
}

/*
 * --out-temp：显示车外温度（对应 Qt 设置项 SettingsMgr.outTemperature）。
 * 该设置项缺省关闭，PC 上由启动参数打开，板端等待阶段6设置体系接入。
 */
static bool s_out_temp_on;

static void out_temp_parse_args(int argc, char **argv)
{
    size_t i;

    for(i = 1; i < (size_t)argc; ++i) {
        if(strcmp(argv[i], "--out-temp") == 0) {
            s_out_temp_on = true;
        }
    }
}

/*
 * --settings：PC 验证设置页专用。假 MCU 车速置 0（满足设置页 speed<5 门控），
 * 并上报 0x05 系统设置 time_source=2（仪表），使日期页进入 5 列滚轮分支。
 * 默认演示行为不变。
 */
static void settings_demo_parse_args(int argc, char **argv)
{
    size_t i;

    for(i = 1; i < (size_t)argc; ++i) {
        if(strcmp(argv[i], "--settings") == 0) {
            s_settings_demo = true;
            fprintf(stderr, "settings demo: speed=0, time_source=INSTRUMENT\n");
        }
    }
}

#endif /* !CARMW_PLATFORM_BOARD */

/* ------------------------------------------------------------------ */
/* 入口                                                               */
/* ------------------------------------------------------------------ */

#if !defined(CARMW_PLATFORM_BOARD)
/*
 * PC 演示：用键盘模拟方向盘按键（板端由真实 0x20 帧驱动同一接口）。
 * 设置页可见：←/→/↑/↓ 传方向码（板端短按语义）；
 * 否则：←/↑ = 上一张卡片，→/↓ = 下一张卡片（板端长按语义）。
 * Enter = 23 确定（设置页内为 OK，未打开时先打开设置），Backspace = 13 返回。
 */
static void poll_keys(void)
{
    static uint8_t s_prev[6];
    static const SDL_Scancode s_sc[6] = {
        SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_UP,   SDL_SCANCODE_DOWN,
        SDL_SCANCODE_RETURN, SDL_SCANCODE_BACKSPACE,
    };
    /* 设置页方向码：与 s_sc 前 4 项一一对应 */
    static const uint8_t s_dir[4] = {
        UI_KEY_LEFT, UI_KEY_RIGHT, UI_KEY_UP, UI_KEY_DOWN,
    };
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    uint8_t i;

    for(i = 0U; i < 6U; ++i) {
        uint8_t now = (keys[s_sc[i]] != 0) ? 1U : 0U;

        /* 只在按下沿触发一次，避免按住时连续翻页 */
        if(now != 0U && s_prev[i] == 0U) {
            ui_key_event_t evt;

            evt.code = UI_KEY_OK;
            evt.pressed = 1U;

            if(i < 4U) {
                /*
                 * 板端短按方向键在设置页内导航，长按才翻卡；
                 * PC 无长按，按设置页是否可见区分两种语义。
                 */
                evt.code = ui_app_settings_visible()
                               ? s_dir[i]
                               : ((i == 0U || i == 2U) ? UI_KEY_PREV
                                                      : UI_KEY_NEXT);
                ui_app_handle_key(&evt);
            }
            else if(i == 4U) {
                if(!ui_app_settings_is_open()) {
                    /* 23：车速 < 5 时打开设置（未收到速度帧时也允许打开） */
                    if(ui_app_settings_speed_ok() || !ui_app_has_data()) {
                        ui_app_settings_open();
                    }
                }
                else {
                    /* 设置页已打开：OK 交给页面（进分类/确认/保存） */
                    ui_app_handle_key(&evt);
                }
            }
            else if(i == 5U) {
                /* 13：设置页可见时返回上级，否则回首页 */
                if(!ui_app_settings_back()) {
                    ui_app_handle_key(&evt);
                }
            }
            else {
                ui_app_handle_key(&evt);
            }
        }

        s_prev[i] = now;
    }
}
#endif

/* 33ms 周期刷新：PC 先推进假 MCU 并 pump，再取一次快照交给 UI */
/**
 * @brief 刷新定时器回调
 * @param timer 定时器对象
 */
static void refresh_timer(lv_timer_t *timer)
{
    car_state_view_t view;

    (void)timer;

#if defined(CARMW_PLATFORM_BOARD)
    if(s_demo_mode) {
        /* 板端演示：内存串口 + 假 MCU，与 PC 演示同一套帧 */
        fake_mcu_service();
        car_link_pump(&s_link, 0);
        (void)car_ui_key_pump(&s_link);
        car_port_memory_advance(&s_mem, REFRESH_MS);
    }
    else {
        upgrade_tick();
        logo_tick();
        /* 真实方向盘按键（0x20）：取出队列并映射到界面 */
        (void)car_ui_key_pump(&s_link);
    }
#else
    static bool f5_held;
    bool f5 = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_F5] != 0;
    if(f5 && !f5_held && !ui_app_reload_images()) {
        fprintf(stderr, "Image reload failed. Check ./assets/src and press F5 to retry.\n");
    }
    f5_held = f5;
    if(s_scenario != NULL) {
        /* 固定场景：只回固定输入，不轮播、不读真实时钟 */
        scenario_tick();
        car_link_pump(&s_link, 0);// 从场景队列中取出帧
    }
    else {
        fake_mcu_service();
        car_link_pump(&s_link, 0);// 从场景队列中取出帧
        (void)car_ui_key_pump(&s_link);
        poll_keys();// 处理键盘按键
    }
#endif

    car_link_view(&s_link, &view);// 取快照
#if !defined(CARMW_PLATFORM_BOARD)
    if(s_color_save_pending && lv_tick_elaps(s_color_edit_tick) >= 400U)
        flush_dashboard_preferences();
    if(s_out_temp_on) {
        view.state.outside_temp_on = true;
    }
#endif

#if defined(CARMW_PLATFORM_BOARD)
    /* 首个有效的 0x34 也可能就是熄火帧。保存策略由 saver 独立处理。 */
    if(!s_demo_mode && view.state.acc.valid) {
        car_settings_saver_acc(&s_settings_saver, view.state.acc.on);
        if(view.changed & CAR_CH_ACC) {
            ui_boot_set_acc(view.state.acc.on);
        }
    }
#endif

    ui_app_apply(&view);

#if !defined(CARMW_PLATFORM_BOARD)
    car_port_memory_advance(&s_mem, REFRESH_MS);
#endif
}

#if !defined(CARMW_PLATFORM_BOARD)
static lv_obj_t *s_style_label;

/* 按钮回调：循环切到下一个样式，并同步按钮上的样式名 */
static void style_button_cb(lv_event_t *e)
{
    const ui_style_desc_t *desc;

    (void)e;

    if(!ui_app_style_switch_next()) {
        return;
    }

    desc = ui_app_current_style();
    if(desc != NULL && s_style_label != NULL) {
        lv_label_set_text(s_style_label, desc->name);
    }
}

/* PC 演示用：右上角临时按钮，循环切换样式 */
static void style_button_create(void)
{
    const ui_style_desc_t *desc = ui_app_current_style();
    lv_obj_t *btn = lv_button_create(lv_screen_active());

    lv_obj_set_size(btn, 190, 36);
    lv_obj_set_pos(btn, 1710, 10);
    lv_obj_add_event_cb(btn, style_button_cb, LV_EVENT_CLICKED, NULL);

    s_style_label = lv_label_create(btn);
    lv_label_set_text(s_style_label, desc != NULL ? desc->name : "STYLE");
    lv_obj_center(s_style_label);
}

/*
 * --tips-only：跳过仪表页面，只在纯黑屏幕上创建提示弹窗，
 * 按钮直接把事件写进本地 car_state_t，用于单独调试文案/图标。
 */
static bool s_tips_only;
static ov_tips_t s_tips_only_ov;
static car_state_t s_tips_only_state;

static void tips_debug_buttons_create(void);

static void tips_only_timer(lv_timer_t *timer)
{
    (void)timer;
    ov_tips_apply(&s_tips_only_ov, &s_tips_only_state, false);
}

static void tips_only_start(void)
{
    lv_obj_t *scr = lv_screen_active();

    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    car_state_init(&s_tips_only_state);
    if(ov_tips_create(&s_tips_only_ov, scr)) {
        tips_debug_buttons_create();
        lv_timer_create(tips_only_timer, REFRESH_MS, NULL);
    }
}

/*
 * 0x40 告警位图调试注入：id 从 1 起、每字节 8 位、LSB 优先。
 * data[0] 是子命令，所以 id 对应下标 = (id-1)/8 + 1，位号 = (id-1)%8。
 */
static void tips_debug_send_id(uint16_t id)
{
    uint8_t payload[5] = {0x40U, 0U, 0U, 0U, 0U};
    uint16_t index;
    uint8_t bit;

    if(id == 0U) {
        return;
    }

    index = (uint16_t)((id - 1U) / 8U) + 1U;
    bit = (uint8_t)((id - 1U) % 8U);
    if(index >= (uint16_t)sizeof(payload)) {
        return;
    }

    if(s_tips_only) {
        car_state_warn_event_push(&s_tips_only_state, id);
        return;
    }

    payload[index] = (uint8_t)(1U << bit);
    push_frame(0x16U, (uint8_t)CAR_OP_STATUS, payload, (uint16_t)(index + 1U));
}

static void tips_debug_btn_cb(lv_event_t *e)
{
    tips_debug_send_id((uint16_t)(uintptr_t)lv_event_get_user_data(e));
}

/* PC 演示用：左侧两列按钮，逐个注入 id 1~15 的 0x40 告警 */
static void tips_debug_buttons_create(void)
{
    enum {
        TIPS_TEST_ID_MIN = 1,
        TIPS_TEST_ID_MAX = 15,
        TIPS_BTN_COLS = 2,
        TIPS_BTN_W = 168,
        TIPS_BTN_H = 30,
        TIPS_BTN_STEP = 36
    };
    const int32_t count = TIPS_TEST_ID_MAX - TIPS_TEST_ID_MIN + 1;
    const int32_t rows = (count + TIPS_BTN_COLS - 1) / TIPS_BTN_COLS;
    lv_obj_t *panel = lv_obj_create(lv_layer_top());
    int32_t i;

    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 12 + TIPS_BTN_COLS * (TIPS_BTN_W + 6),
                    12 + rows * TIPS_BTN_STEP);
    lv_obj_set_pos(panel, 6, 240);
    lv_obj_set_style_bg_color(panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_50, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 6, 0);
    lv_obj_set_style_pad_all(panel, 6, 0);

    for(i = 0; i < count; ++i) {
        const int32_t col = i / rows;
        const int32_t row = i % rows;
        const uint16_t id = (uint16_t)(TIPS_TEST_ID_MIN + i);
        lv_obj_t *btn = lv_button_create(panel);
        lv_obj_t *text;

        lv_obj_set_size(btn, TIPS_BTN_W, TIPS_BTN_H);
        lv_obj_set_pos(btn, 6 + col * (TIPS_BTN_W + 6),
                       6 + row * TIPS_BTN_STEP);
        lv_obj_add_event_cb(btn, tips_debug_btn_cb, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)id);

        text = lv_label_create(btn);
        lv_label_set_text_fmt(text, "id %u", (unsigned)id);
        lv_obj_center(text);
    }
}
#endif

#if defined(CARMW_PLATFORM_BOARD)
static uint64_t perf_now_us(void)
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000ULL + (uint64_t)now.tv_nsec / 1000ULL;
}

static void perf_display_event(lv_event_t *event)
{
    uint64_t now = perf_now_us();
    switch(lv_event_get_code(event)) {
    case LV_EVENT_RENDER_START:
        if(s_perf_previous_render_us != 0U) {
            uint64_t gap = now - s_perf_previous_render_us;
            if(gap > s_perf_frame_gap_max_us) s_perf_frame_gap_max_us = gap;
        }
        s_perf_previous_render_us = now;
        s_perf_render_start_us = now;
        break;
    case LV_EVENT_RENDER_READY: {
        uint64_t elapsed = now - s_perf_render_start_us;
        ++s_perf_render_count;
        s_perf_render_total_us += elapsed;
        if(elapsed > s_perf_render_max_us) s_perf_render_max_us = elapsed;
        if(elapsed > 16667U) ++s_perf_slow_render_count;
        break;
    }
    case LV_EVENT_FLUSH_START:
        s_perf_flush_start_us = now;
        break;
    case LV_EVENT_FLUSH_FINISH:
        s_perf_flush_total_us += now - s_perf_flush_start_us;
        break;
    default:
        break;
    }
}

static void perf_report(uint64_t now_ms)
{
    uint64_t elapsed_ms;

    if(s_perf_window_start_ms == 0U) {
        s_perf_window_start_ms = now_ms;
        return;
    }

    elapsed_ms = now_ms - s_perf_window_start_ms;
    if(elapsed_ms < PERF_REPORT_MS) {
        return;
    }

    fprintf(stderr, "perf: handler=%u handler_hz=%.1f avg=%lluus max=%lluus "
            "fps=%.1f render_avg=%lluus render_max=%lluus slow_render=%u "
            "frame_gap_max=%lluus flush_total=%lluus window=%llums\n",
            (unsigned)s_perf_handler_count,
            (double)s_perf_handler_count * 1000.0 / (double)elapsed_ms,
            (unsigned long long)(s_perf_handler_count != 0U ?
                                 s_perf_handler_total_us / s_perf_handler_count : 0U),
            (unsigned long long)s_perf_handler_max_us,
            (double)s_perf_render_count * 1000.0 / (double)elapsed_ms,
            (unsigned long long)(s_perf_render_count != 0U ?
                                 s_perf_render_total_us / s_perf_render_count : 0U),
            (unsigned long long)s_perf_render_max_us,
            (unsigned)s_perf_slow_render_count,
            (unsigned long long)s_perf_frame_gap_max_us,
            (unsigned long long)s_perf_flush_total_us,
            (unsigned long long)elapsed_ms);
    s_perf_window_start_ms = now_ms;
    s_perf_handler_count = 0U;
    s_perf_handler_total_us = 0U;
    s_perf_handler_max_us = 0U;
    s_perf_render_count = 0U;
    s_perf_render_total_us = 0U;
    s_perf_render_max_us = 0U;
    s_perf_slow_render_count = 0U;
    s_perf_frame_gap_max_us = 0U;
    s_perf_flush_total_us = 0U;
}
#endif

static void ui_loop(void)
{
#if defined(CARMW_PLATFORM_BOARD)
    s_perf_window_start_ms = perf_now_us() / 1000U;
#endif
    while(!ui_should_quit()) {
        uint32_t idle;
        struct timespec delay;
#if defined(CARMW_PLATFORM_BOARD)
        uint64_t handler_start = perf_now_us();
#endif

        idle = lv_timer_handler();
#if defined(CARMW_PLATFORM_BOARD)
        {
            uint64_t handler_end = perf_now_us();
            uint64_t handler_us = handler_end - handler_start;
            uint64_t now_ms = handler_end / 1000U;

            s_perf_handler_count++;
            s_perf_handler_total_us += handler_us;
            if(handler_us > s_perf_handler_max_us) {
                s_perf_handler_max_us = handler_us;
            }
            perf_report(now_ms);
        }
#endif

#if !defined(CARMW_PLATFORM_BOARD)
        if(g_snapshot_requested != 0) {
            g_snapshot_requested = 0;
            ui_snapshot_save(lv_screen_active(), s_snapshot_path);
        }
#endif

        if(idle < 1U) {
            idle = 1U;
        }
        if(idle > REFRESH_MS) {
            idle = REFRESH_MS;
        }

        delay.tv_sec = 0;
        delay.tv_nsec = (long)idle * 1000000L;
        (void)nanosleep(&delay, NULL);
    }
}

int main(int argc, char **argv)
{
    lv_display_t *display;

#if defined(CARMW_PLATFORM_BOARD)
    /* 如果参数是 --check-usb，就只扫描升级文件，不启动 LVGL、串口或升级监控。*/
    if(argc>=2 && !strcmp(argv[1],"--check-usb")) {
        car_upgrade_package_t package;
        if(argc>3) return 2;
        bool found=argc==3 ? car_upgrade_scan_volume(argv[2], &package)
                           : car_upgrade_find_usb("/mnt/usb", &package);
        if(!found) {
            fprintf(stderr,"No upgrade files detected in %s\n",argc==3?argv[2]:"/mnt/usb");
            return 1;
        }
        printf("USB scan OK: %s  app=%d system=%d mcu=%d logo=%d\n",package.volume,
               !!package.app[0],!!package.system[0],!!package.mcu[0],!!package.logo[0]);
        return 0;
    }
    const char *serial_device = getenv("CARMW_SERIAL");
    const char *demo_env = getenv("CARMW_DEMO");
    int argi;

    for(argi = 1; argi < argc; ++argi) {
        if(strcmp(argv[argi], "--demo") == 0) {
            s_demo_mode = true;
        }
    }
    if(demo_env != NULL && demo_env[0] != '\0' && strcmp(demo_env, "0") != 0) {
        s_demo_mode = true;
    }
#ifdef CARMW_EMBED_ASSETS
    /* 首次启动时，看门狗可能会弃用所选的发布目录。 */
    if(!s_demo_mode && chdir("/opt/car")!=0) perror("chdir /opt/car");
#endif
    signal(SIGINT, on_quit_signal);
    signal(SIGTERM, on_quit_signal);
    if(s_demo_mode) {
        car_port_memory_attach(&s_port, &s_mem);
    }
    else {
        car_port_posix_attach(&s_port, &s_posix,
                              (serial_device != NULL && serial_device[0] != '\0') ? serial_device : SERIAL_DEVICE,
                              SERIAL_BAUD);
    }
#else
    car_port_memory_attach(&s_port, &s_mem);

    /* --scenario=<id> 进入固定场景；其余参数保持原演示行为 */
    s_scenario = scenario_parse(argc, argv);
    if(s_scenario_error) {
        return 1;
    }

    s_snapshot_path = snapshot_parse(argc, argv);
    if(s_snapshot_path != NULL) {
        signal(SIGUSR1, on_snapshot_signal);
    }

    {
        int argi;

        for(argi = 1; argi < argc; ++argi) {
            if(strcmp(argv[argi], "--tips-only") == 0) {
                s_tips_only = true;
            }
        }
    }

    car_color_parse_args(argc, argv);
    out_temp_parse_args(argc, argv);
    settings_demo_parse_args(argc, argv);
#endif

    if(!car_link_init(&s_link, &s_port)) {
        fprintf(stderr, "car_link_init failed\n");
        return 1;
    }

#if defined(CARMW_PLATFORM_BOARD)
    /* 后台收帧线程：所有串口读写都在该线程，UI 线程只取快照 */
    if(!s_demo_mode && !car_link_start(&s_link)) {
        fprintf(stderr, "car_link_start failed\n");
        car_link_deinit(&s_link);
        return 1;
    }
#endif

    ui_lv_init();

#if defined(CARMW_PLATFORM_BOARD)
    display = lv_linux_fbdev_create();// 创建 fbdev 显示设备

    if(display == NULL || lv_linux_fbdev_set_file(display, "/dev/fb0") != LV_RESULT_OK) {// 设置 fbdev 显示设备文件
        fprintf(stderr, "fbdev init failed: /dev/fb0\n");
        car_link_stop(&s_link);
        car_link_deinit(&s_link);
        return 1;
    }
    lv_display_add_event_cb(display, perf_display_event, LV_EVENT_RENDER_START, NULL);
    lv_display_add_event_cb(display, perf_display_event, LV_EVENT_RENDER_READY, NULL);
    lv_display_add_event_cb(display, perf_display_event, LV_EVENT_FLUSH_START, NULL);
    lv_display_add_event_cb(display, perf_display_event, LV_EVENT_FLUSH_FINISH, NULL);
    ui_display_require_opaque_xrgb(display);
#else
    display = lv_sdl_window_create(WINDOW_WIDTH, WINDOW_HEIGHT);

    if(display == NULL) {
        fprintf(stderr, "SDL window create failed\n");
        car_link_deinit(&s_link);
        return 1;
    }

    lv_sdl_mouse_create();
    lv_sdl_keyboard_create();
#endif

    if(ui_should_quit()) {
        ui_boot_play_shutdown(NULL);
        car_link_stop(&s_link);
        car_link_deinit(&s_link);
        lv_deinit();
        return 0;
    }

#if defined(CARMW_PLATFORM_BOARD)
    /* 本地设置：启动时读入内存，之后运行期只改内存，ACC 关闭时统一落盘 */
    if(!car_settings_load(&s_settings, CAR_SETTINGS_DEFAULT_PATH)) {// 加载本地设置
        fprintf(stderr, "car_settings_load failed: %s, 使用默认设置\n",
                CAR_SETTINGS_DEFAULT_PATH);
    }
    else {
        fprintf(stderr, "settings: load %s (unit=%u style=%s cards=0x%lx)\n",
                CAR_SETTINGS_DEFAULT_PATH,
                (unsigned)s_settings.values.unit_mileage,
                s_settings.values.dial_style,
                (unsigned long)s_settings.values.center_card_mask);
    }
    if(!s_demo_mode && !car_settings_saver_start(&s_settings_saver, &s_settings)) {
        fprintf(stderr, "car_settings_saver_start failed\n");
        car_link_stop(&s_link);
        car_link_deinit(&s_link);
        return 1;
    }
#else
    load_dashboard_preferences();
    if(s_car_color_set)
        s_settings.values.car_color_rgb = ((uint32_t)s_car_color.red << 16) |
                                          ((uint32_t)s_car_color.green << 8) | s_car_color.blue;
    /* lamps_all 调试场景：打开 4H 门控，让码 36/33 也常亮 */
    if(s_scenario != NULL && s_scenario->lamp_codes == s_codes_all) {
        (void)car_settings_set_show_4h(&s_settings, true);
    }
#endif
    car_settings_set_notify(&s_settings, settings_changed, NULL);// 设置本地设置变更通知回调

#if !defined(CARMW_PLATFORM_BOARD)
    if(s_tips_only) {
        tips_only_start();// 纯黑屏幕 + 弹窗 + 注入按钮
        ui_loop();
        car_log_cleanup_shutdown();
        car_link_deinit(&s_link);
        return 0;
    }
#endif

    if(!ui_app_init()) {// 初始化 UI 应用
        fprintf(stderr, "ui_app_init failed\n");
        return 1;
    }
    ui_app_settings_set_settings(&s_settings);// 设置 UI 应用本地设置
    ui_app_settings_set_cmd_cb(settings_send_cmd);// 设置 UI 应用命令回调
#if defined(CARMW_PLATFORM_BOARD)
    ui_settings_page_set_cleanup_cb(settings_cleanup_start, settings_cleanup_status);
    if(!s_demo_mode) ui_settings_page_set_logo_cb(settings_logo_start);
#endif

    if(!ui_app_set_style(settings_start_style())) {// 设置 UI 应用样式
        fprintf(stderr, "ui_app_set_style failed\n");
        return 1;
    }

#if !defined(CARMW_PLATFORM_BOARD)
    if(s_scenario != NULL) {
        /* 场景启动后直接切到目标卡片 */
        ui_key_event_t evt;
        uint8_t i;

        evt.code = UI_KEY_NEXT;
        evt.pressed = 1U;
        for(i = 0U; i < s_scenario->card; ++i) {
            ui_app_handle_key(&evt);
        }
        style_button_create();
    } else {
        demo_controls_create(push_frame, &s_settings, s_settings_demo);
    }
#else
    if(s_demo_mode) {
        if(lv_evdev_discovery_start(NULL, NULL) != LV_RESULT_OK) {
            fprintf(stderr, "demo: could not start /dev/input discovery\n");
        }
        demo_controls_create(push_frame, &s_settings, false);
    }
#endif

    s_refresh_timer = lv_timer_create(refresh_timer, REFRESH_MS, NULL);// 创建刷新定时器

#if defined(CARMW_PLATFORM_BOARD)
    if(!s_demo_mode) {
        const car_upgrade_config_t upgrade_config={
            .usb_root="/mnt/usb", .app_home="/opt/car", .system_root="/",
            .serial=SERIAL_DEVICE, .baud=SERIAL_BAUD,
            .save_settings=upgrade_save_settings, .logo_enabled=upgrade_logo_enabled
        };
        s_upgrade=car_upgrade_create(&upgrade_config,&s_link);
        if(!s_upgrade) fprintf(stderr,"upgrade: could not start USB upgrade monitor\n");
    }
#endif

#if defined(CARMW_PLATFORM_BOARD)
    if(s_demo_mode) {
        printf("carmw UI demo: fbdev /dev/fb0 + 假 MCU（演示模式，无串口）, Ctrl+C 退出\n");
    }
    else {
        printf("carmw UI demo: fbdev /dev/fb0 + %s@%d, Ctrl+C 退出\n",
               SERIAL_DEVICE, SERIAL_BAUD);
    }
#else
    printf("carmw UI demo: %dx%d, 关闭窗口退出\n", WINDOW_WIDTH, WINDOW_HEIGHT);
#endif
    ui_loop();
    ui_boot_play_shutdown(NULL);
    car_log_cleanup_shutdown();

#if defined(CARMW_PLATFORM_BOARD)
    /* 关闭顺序：停 UI 定时器 -> 补存设置 -> join 收帧线程 -> 关串口 -> 销毁 UI */
    lv_timer_delete(s_refresh_timer);
    car_upgrade_destroy(s_upgrade);
    s_upgrade=NULL;
    if(!s_demo_mode) {
        if(!car_settings_saver_flush(&s_settings_saver, CAR_SETTINGS_SAVE_BUDGET_MS)) {
            fprintf(stderr, "car_settings flush failed, 仍有未落盘修改\n");
        }
        car_settings_saver_stop(&s_settings_saver);
    }
    car_link_stop(&s_link);
    car_link_deinit(&s_link);
    ui_app_deinit();
    lv_deinit();
    printf("carmw UI demo: exit\n");
    if(s_upgrade_reboot) {
        /* Normal shutdown has saved settings and released the serial port. */
        execl("/sbin/reboot","reboot",(char *)NULL);
        fprintf(stderr,"upgrade: reboot exec failed; requesting watchdog fallback\n");
        return 75;
    }
#endif

    return 0;
}
