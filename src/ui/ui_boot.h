/*
 * ui_boot.h - 开机/关机动画（各表盘与 main 共用）
 */
#ifndef CARMW_UI_BOOT_H
#define CARMW_UI_BOOT_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 在已创建的根页面上播放开机 GIF，播放完毕才返回；进程内重复调用直接返回。 */
void ui_boot_play_intro(lv_obj_t *root);

/* 播放关机动画；进程内只播一次，重复调用立即返回。
 * gif_path 为 NULL 时使用 Boot/car_shutdown.gif。
 * 必须在 lv_deinit / ui_app_deinit 之前、LVGL 仍可刷新时调用。 */
void ui_boot_play_shutdown(const char *gif_path);

/* 有效 ACC 关闭帧触发一次关机动画，重复帧不重播，开启时恢复仪表。 */
void ui_boot_set_acc(bool on);

#ifdef CARMW_SHUTDOWN_FRAMES
lv_obj_t *ui_shutdown_create(lv_obj_t *screen);
#endif

#ifdef __cplusplus
}
#endif

#endif /* CARMW_UI_BOOT_H */
