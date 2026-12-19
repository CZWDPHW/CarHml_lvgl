/*
 * page_eco.h - 中心卡片：ECO 评价
 *
 * 布局：标题 "ECO SCORE" + Audi/blue2.png（200×200）+ 320×18 蓝色渐变进度条。
 * gray 为预留的图片切换变量：true 时使用 Audi/gray2.png，当前恒为 false 且不赋值。
 * 进度条由 0x11 瞬时油耗驱动，单位随 0x39 的 fuel_unit：
 *   0 = L/100km、1 = km/L 量程 30；2 = mpg 量程 60。
 * ECO 评价：L/100km 取 30 - 油耗，km/L 与 mpg 直接映射，均为油耗越低条形越长。
 */
#ifndef CARMW_UI_PAGE_ECO_H
#define CARMW_UI_PAGE_ECO_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#include "carmw/car_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    lv_obj_t *root;
    lv_obj_t *image;      /* Audi/blue2.png，gray 为 true 时换 gray2.png */
    lv_obj_t *bar;        /* 进度条填充，父对象是轨道 */
    bool gray;            /* 预留开关：当前恒为 false，不赋值 */
    uint32_t last_value;  /* 上次显示的油耗 x10，用于去重 */
    uint8_t last_unit;    /* 上次的单位，0xFF 表示未初始化 */
} eco_card_t;

bool eco_card_create(eco_card_t *card, lv_obj_t *parent);
void eco_card_apply(eco_card_t *card, const car_state_t *state);
void eco_card_destroy(eco_card_t *card);

#ifdef __cplusplus
}
#endif

#endif /* CARMW_UI_PAGE_ECO_H */
