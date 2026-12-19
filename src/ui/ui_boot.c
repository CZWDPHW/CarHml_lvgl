#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "ui/ui_boot.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "lvgl.h"
#include "carmw/car_port.h"
#include "ui/ui_common.h"
#include "ui/ui_theme.h"

#define UI_BOOT_GIF "Boot/car_startup.gif"
#define UI_BOOT_SHUTDOWN_GIF "Boot/car_shutdown.gif"
#define UI_SHUTDOWN_HOLD_MS 340U
#define UI_BOOT_IDLE_MAX_MS 5U
#define UI_BOOT_TIMEOUT_MS 5000U

typedef struct {
    bool ready;
    uint32_t start_tick;
    uint32_t last_frame_tick;
} ui_boot_playback_t;

static bool s_shutdown_played;
static lv_obj_t *s_shutdown_overlay;
static ui_boot_playback_t s_shutdown;
static bool s_intro_played;

static void boot_ready_cb(lv_event_t *event)
{
    ui_boot_playback_t *boot = lv_event_get_user_data(event);
    boot->last_frame_tick = lv_tick_get();
    boot->ready = true;
}

/* 泵 LVGL 直到最后一帧停留够 UI_SHUTDOWN_HOLD_MS；超时强制返回，避免退出流程卡死 */
static void boot_spin(ui_boot_playback_t *boot)
{
    while(lv_tick_elaps(boot->start_tick) < UI_BOOT_TIMEOUT_MS) {
        uint32_t idle;
        struct timespec delay;

        if(boot->ready &&
           lv_tick_elaps(boot->last_frame_tick) >= UI_SHUTDOWN_HOLD_MS) {
            break;
        }
        idle = lv_timer_handler();
        if(idle < 1U) idle = 1U;
        if(idle > UI_BOOT_IDLE_MAX_MS) idle = UI_BOOT_IDLE_MAX_MS;
        delay.tv_sec = 0;
        delay.tv_nsec = (long)idle * 1000000L;
        (void)nanosleep(&delay, NULL);
    }
}

static lv_obj_t *start_shutdown(const char *gif_path)
{
    lv_obj_t *screen = lv_screen_active();
    s_shutdown = (ui_boot_playback_t){.start_tick = lv_tick_get()};
#ifdef CARMW_SHUTDOWN_FRAMES
    if(!gif_path) {
        lv_obj_t *image = ui_shutdown_create(screen);
        if(image) {
            lv_obj_add_event_cb(image, boot_ready_cb, LV_EVENT_READY, &s_shutdown);
            return image;
        }
    }
#endif
    if(!gif_path) gif_path = UI_IMG(UI_BOOT_SHUTDOWN_GIF);
    lv_obj_t *gif = lv_gif_create(screen);
    lv_obj_add_event_cb(gif, boot_ready_cb, LV_EVENT_READY, &s_shutdown);
    lv_gif_set_src(gif, gif_path);
    if(!lv_gif_is_loaded(gif)) {
        fprintf(stderr, "boot: could not load %s, skipping shutdown animation\n", gif_path);
        lv_obj_delete(gif);
        return NULL;
    }
    lv_gif_set_loop_count(gif, 1);
    lv_obj_center(gif);
    return gif;
}

void ui_boot_play_shutdown(const char *gif_path)
{
    if(s_shutdown_played) return;
    s_shutdown_played = true;
    /* SIGTERM may follow ACC OFF. Finish the running animation only once. */
    if(!s_shutdown_overlay) s_shutdown_overlay = start_shutdown(gif_path);
    if(!s_shutdown_overlay) return;
#if LV_USE_PERF_MONITOR
    lv_display_t *display = lv_obj_get_display(s_shutdown_overlay);
    lv_sysmon_hide_performance(display);
#endif
    boot_spin(&s_shutdown);
    lv_obj_delete(s_shutdown_overlay);
    s_shutdown_overlay = NULL;
#if LV_USE_PERF_MONITOR
    lv_sysmon_show_performance(display);
#endif
}

void ui_boot_set_acc(bool on)
{
    if(s_shutdown_played) return;
    if(on) {
        if(s_shutdown_overlay) {
#if LV_USE_PERF_MONITOR
            lv_sysmon_show_performance(lv_obj_get_display(s_shutdown_overlay));
#endif
            lv_obj_delete(s_shutdown_overlay);
        }
        return;
    }
    if(s_shutdown_overlay) return;
    s_shutdown_overlay = start_shutdown(NULL);
    if(s_shutdown_overlay) {
        lv_obj_null_on_delete(&s_shutdown_overlay);
#if LV_USE_PERF_MONITOR
        lv_sysmon_hide_performance(lv_obj_get_display(s_shutdown_overlay));
#endif
    }
}

void ui_boot_play_intro(lv_obj_t *root)
{
    if(root == NULL || s_intro_played) return;
    s_intro_played = true;

    lv_obj_t *cover = ui_blank_container(root);
    lv_obj_set_size(cover, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    lv_obj_t *gif = lv_gif_create(cover);
    ui_boot_playback_t boot = {0};
    lv_obj_add_event_cb(gif, boot_ready_cb, LV_EVENT_READY, &boot);
    uint64_t frame_end = car_now_ms();
    const uint64_t deadline = frame_end + UI_BOOT_TIMEOUT_MS;
    lv_gif_set_src(gif, UI_IMG(UI_BOOT_GIF));
    if(!lv_gif_is_loaded(gif)) {
        fprintf(stderr, "boot: could not load %s, continuing\n", UI_IMG(UI_BOOT_GIF));
        lv_obj_delete(cover);
        return;
    }

    lv_gif_pause(gif);
    lv_obj_center(gif);
    lv_display_t *display = lv_obj_get_display(root);
#if LV_USE_PERF_MONITOR
    lv_sysmon_hide_performance(display);
#endif
    /* 页面尚未建完，只刷新当前屏幕并推进 GIF，避免调度业务定时器。 */
    for(;;) {
        lv_display_refr_timer(lv_display_get_refr_timer(display));
        frame_end = LV_MIN(frame_end + lv_gif_get_frame_delay(gif), deadline);
        uint64_t now = car_now_ms();
        while(now < frame_end) {
            uint32_t ms = (uint32_t)(frame_end - now);
            struct timespec delay = {ms / 1000U, (long)(ms % 1000U) * 1000000L};
            (void)nanosleep(&delay, NULL);
            now = car_now_ms();
        }
        if(boot.ready || now >= deadline) break;
        lv_gif_next_frame(gif);
    }
    lv_obj_delete(cover);
#if LV_USE_PERF_MONITOR
    lv_sysmon_show_performance(display);
#endif
}
