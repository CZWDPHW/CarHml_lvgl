/*
 * ui_common.h - UI 公共基础：设计尺寸、资源路径、页面根容器
 */
#ifndef CARMW_UI_COMMON_H
#define CARMW_UI_COMMON_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/*  主窗口设计尺寸 */
#define UI_DESIGN_W 1920
#define UI_DESIGN_H 720

/* Qt 的 Page 统一 scale: 0.975，LVGL 用 250/256 ≈ 0.9766 近似 */
#define UI_PAGE_SCALE 250

/* PC 的 A: 指向 ./assets，BOARD 的 A: 指向程序内的只读资源。 */
#define UI_ASSET_ROOT "A:/src/"
#define UI_IMG(path) UI_ASSET_ROOT path

/* 初始化 LVGL 和当前平台的图片文件系统。 */
void ui_lv_init(void);

/*
 * 创建铺满屏幕、按 Qt 设计坐标摆放的页面容器。
 * 之后的控件都直接使用 Qt 里的原始 x/y/width/height。
 */
lv_obj_t *ui_page_create(lv_obj_t *parent);

#ifdef __cplusplus
}
#endif

#endif /* CARMW_UI_COMMON_H */
