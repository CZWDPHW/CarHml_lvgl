/*
 * page_eco.c - 中心卡片：ECO 评价
 *
 * 布局：
 *   卡片 586×503 → (114,3)；标题区 150 高
 *   内容区 546×353：Audi/blue2.png 200×200 + 间距 20 + 320×18 进度条，贴近标题
 *   gray 为预留开关：true 时图片换成 Audi/gray2.png；当前恒为 false，不做赋值
 *
 * 进度条数值来自 0x11 瞬时油耗，换算方式与瞬时油耗卡片一致：
 *   0 = L/100km：value_x10，量程 30.0
 *   1 = km/L   ：(10000 + v/2) / v，量程 30.0
 *   2 = mpg    ：(28248 + v/2) / v，量程 60.0
 * ECO 评价规则：油耗越低分数越高
 *   L/100km 是消耗量 → 分数 = 30.0 - 瞬时油耗
 *   km/L、mpg 是经济性 → 分数 = 瞬时油耗（本身越大越省）
 */
#include "ui/PageModel/page_eco.h"

#include "ui/PageModel/page_itinerary.h"   /* ui_card_template_create */
#include "ui/ui_common.h"
#include "ui/ui_theme.h"

#define CARD_X   114
#define CARD_Y   3
#define CARD_W   586
#define CARD_H   503
#define TITLE_H  150

#define BODY_X   20
#define BODY_W   546
#define BODY_H   (CARD_H - TITLE_H)

#define IMG_W    200
#define IMG_H    200
#define IMG_X    ((BODY_W - IMG_W) / 2)
#define BAR_W    320
#define BAR_H    18
#define BAR_X    ((BODY_W - BAR_W) / 2)
#define BAR_INSET 2
#define BAR_GAP  20
#define BODY_PAD_TOP 10

#define COLOR_BAR_TOP     0x74B2E0U
#define COLOR_BAR_BOTTOM  0x337AB7U

#define TRACK_OPA        34   /* #22FFFFFF */
#define TRACK_BORDER_OPA 68   /* #44FFFFFF */

/* 纯色矩形：ui_blank_container 去掉了所有样式，这里按需补回 */
static lv_obj_t *rect_create(lv_obj_t *parent, int32_t x, int32_t y,
                             int32_t w, int32_t h, uint32_t color,
                             lv_opa_t opa)
{
    lv_obj_t *obj = ui_blank_container(parent);

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, opa, 0);
    return obj;
}

bool eco_card_create(eco_card_t *card, lv_obj_t *parent)
{
    lv_obj_t *content;
    lv_obj_t *body;
    lv_obj_t *track;

    if(card == NULL) {
        return false;
    }

    card->gray = false;   /* 唯一一次初始化，其他地方不赋值 */
    card->last_value = 0xFFFFFFFFU;
    card->last_unit = 0xFFU;

    card->root = ui_blank_container(parent);
    lv_obj_add_flag(card->root, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(card->root, CARD_W, CARD_H);
    lv_obj_set_pos(card->root, CARD_X, CARD_Y);

    content = ui_card_template_create(card->root, 0, 0, CARD_W, CARD_H,
                                      TITLE_H, "ECO SCORE",
                                      UI_TEXT_BOLD(36));

    /* 图片在上、进度条在下，整体贴近标题 */
    body = ui_blank_container(content);
    lv_obj_set_size(body, BODY_W, BODY_H);
    lv_obj_set_pos(body, BODY_X, 0);

    /* 200×200 原生尺寸，避免板端运行时缩放 */
    card->image = lv_image_create(body);
    lv_image_set_src(card->image, card->gray ? UI_IMG("Audi/gray2.png")
                                             : UI_IMG("Audi/blue2.png"));
    lv_obj_set_pos(card->image, IMG_X, BODY_PAD_TOP);

    track = rect_create(body, BAR_X, BODY_PAD_TOP + IMG_H + BAR_GAP,
                        BAR_W, BAR_H, 0xFFFFFFU, TRACK_OPA);
    lv_obj_set_style_radius(track, BAR_H / 2, 0);
    lv_obj_set_style_border_width(track, 1, 0);
    lv_obj_set_style_border_color(track, lv_color_white(), 0);
    lv_obj_set_style_border_opa(track, TRACK_BORDER_OPA, 0);

    /* 填充条：高度内缩 2，竖直蓝色渐变 */
    card->bar = ui_blank_container(track);
    lv_obj_set_pos(card->bar, BAR_INSET, BAR_INSET);
    lv_obj_set_size(card->bar, 0, BAR_H - 2 * BAR_INSET);
    lv_obj_set_style_radius(card->bar, (BAR_H - 2 * BAR_INSET) / 2, 0);
    lv_obj_set_style_bg_color(card->bar, lv_color_hex(COLOR_BAR_TOP), 0);
    lv_obj_set_style_bg_grad_color(card->bar, lv_color_hex(COLOR_BAR_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(card->bar, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(card->bar, LV_OPA_COVER, 0);

    return true;
}

void eco_card_apply(eco_card_t *card, const car_state_t *state)
{
    const car_instant_fuel_t *fuel;
    uint32_t raw;
    uint32_t value;
    uint32_t max;
    uint32_t inner;
    uint32_t width;

    if(card == NULL || state == NULL) {
        return;
    }

    fuel = &state->instant_fuel;

    /* 无效、隐藏、怠速 L/h 或 "---.-"：保持上次进度 */
    if(!fuel->valid || !fuel->visible || fuel->per_hour ||
       fuel->value_x10 == 0x7FFFU) {
        return;
    }

    max = (state->units.fuel_unit == 2U) ? 600U : 300U;
    if(fuel->value_x10 == 0U) {
        raw = 0U;
    }
    else {
        switch(state->units.fuel_unit) {
        case 1U:  /* km/L = 1000 / (x10/10) */
            raw = (10000U + fuel->value_x10 / 2U) / fuel->value_x10;
            break;
        case 2U:  /* mpg = 2824.81 / (x10/10) */
            raw = (28248U + fuel->value_x10 / 2U) / fuel->value_x10;
            break;
        default:  /* L/100km：x10 本身就是 x10 */
            raw = fuel->value_x10;
            break;
        }
    }

    /*
     * ECO 评价：油耗越低分数越高。
     *   L/100km 是“消耗量”，越小越好 → 用 max - 消耗量（低于量程时取分配余量）
     *   km/L、mpg 是“经济性”，越大越好 → 直接映射，无需取反
     */
    if(state->units.fuel_unit == 0U) {
        value = (raw < max) ? (max - raw) : 0U;
    }
    else {
        value = (raw < max) ? raw : max;
    }

    if(value == card->last_value && state->units.fuel_unit == card->last_unit) {
        return;
    }
    card->last_value = value;
    card->last_unit = state->units.fuel_unit;

    if(value > max) {
        value = max;
    }
    inner = BAR_W - 2U * BAR_INSET;
    width = value * inner / max;
    lv_obj_set_width(card->bar, (int32_t)width);
}

void eco_card_destroy(eco_card_t *card)
{
    if(card != NULL && card->root != NULL) {
        lv_obj_delete(card->root);
        card->root = NULL;
    }
}
