/*
 * ui_dial.c - 表盘控件实现
 *
 * 角度约定与 LVGL 一致：0.1° 为单位，正值顺时针。
 * 各表的 Qt 角度公式（如 -195° + speed×0.75）留在样式层换算。
 */
#include "ui/widgets/ui_dial.h"

#include "src/misc/lv_area_private.h"
#include "ui/ui_assets.h"
#include "ui/ui_theme.h"

#define NEEDLE_ANIM_MS 100U

enum { SWEEP_STEPS = 1000, SWEEP_LEG_MS = 800 };

int32_t ui_dial_sweep_value(int32_t progress, int32_t maximum, int32_t live)
{
    if(progress <= SWEEP_STEPS) return maximum * progress / SWEEP_STEPS;
    return maximum - (maximum - live) * (progress - SWEEP_STEPS) / SWEEP_STEPS;
}

static void sweep_step(void *data, int32_t progress)
{
    ui_dial_sweep_t *sweep = data;
    sweep->update(sweep->page, progress);
    if(progress == 2 * SWEEP_STEPS) sweep->active = false;
}

static void sweep_return(lv_anim_t *outward)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, outward->var);
    lv_anim_set_exec_cb(&anim, sweep_step);
    lv_anim_set_values(&anim, SWEEP_STEPS, 2 * SWEEP_STEPS);
    lv_anim_set_duration(&anim, SWEEP_LEG_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in);
    lv_anim_start(&anim);
}

static void sweep_after_flush(lv_event_t *event)
{
    lv_display_t *display = lv_event_get_target(event);
    if(!lv_display_flush_is_last(display)) return;
    ui_dial_sweep_t *sweep = lv_event_get_user_data(event);
    lv_display_remove_event_cb_with_user_data(display, sweep_after_flush, sweep);

    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, sweep);
    lv_anim_set_exec_cb(&anim, sweep_step);
    lv_anim_set_values(&anim, 0, SWEEP_STEPS);
    lv_anim_set_duration(&anim, SWEEP_LEG_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&anim, sweep_return);
    lv_anim_set_early_apply(&anim, false);
    lv_anim_start(&anim);
}

/// 仅在表盘扫动动画中调用，避免在非动画中重复创建动画
void ui_dial_sweep_arm(ui_dial_sweep_t *sweep, lv_display_t *display, void *page, lv_anim_exec_xcb_t update)
{
    sweep->page = page;
    sweep->update = update;
    sweep->active = true;
    lv_display_add_event_cb(display, sweep_after_flush, LV_EVENT_FLUSH_FINISH, sweep);
}

void ui_dial_sweep_cancel(ui_dial_sweep_t *sweep, lv_display_t *display)
{
    lv_display_remove_event_cb_with_user_data(display, sweep_after_flush, sweep);
    lv_anim_delete(sweep, sweep_step);
    sweep->active = false;
}

/* Convert needle travel to clockwise arc angles measured from three o'clock. */
static void band_angles(const ui_dial_band_t *band, int from, int to, int *start, int *end)
{
    int zero = (band->zero_rotation + 270) % 360;
    bool clockwise = band->end_rotation > band->zero_rotation;
    *start = zero + (clockwise ? from : -to);
    *end = zero + (clockwise ? to : -from);
    if(*start < 0) {
        *start += 360;
        *end += 360;
    }
}

static lv_point_t band_center(const ui_dial_band_t *band)
{
    lv_area_t bounds;
    lv_obj_get_coords(band->surface, &bounds);
    return (lv_point_t){bounds.x1 + lv_area_get_width(&bounds) / 2,
                        bounds.y1 + lv_area_get_height(&bounds) / 2};
}

static void draw_band(lv_event_t *event)
{
    ui_dial_band_t *band = lv_event_get_user_data(event);
    int degrees = band->lit_degrees;
    if(!degrees) return;
    int start, end;
    band_angles(band, 0, degrees, &start, &end);
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    lv_point_t center = band_center(band);
    arc.center.x = center.x;
    arc.center.y = center.y;
    arc.radius = band->radius;
    arc.width = band->width;
    arc.color = band->color;
    arc.opa = LV_OPA_60;
    arc.start_angle = start % 360;
    arc.end_angle = end % 360;
    lv_draw_arc(lv_event_get_layer(event), &arc);
}

void ui_dial_band_init(ui_dial_band_t *band, lv_obj_t *surface, int radius, int width,
                       int zero_rotation, int end_rotation, lv_color_t color)
{
    *band = (ui_dial_band_t){.surface = surface, .radius = radius, .width = width,
                             .zero_rotation = zero_rotation, .end_rotation = end_rotation, .color = color};
    lv_obj_add_event_cb(surface, draw_band, LV_EVENT_DRAW_MAIN_END, band);
}

void ui_dial_band_set_rotation(ui_dial_band_t *band, int32_t angle_tenths)
{
    if(!band->surface) return;
    int range = band->end_rotation - band->zero_rotation;
    int delta = angle_tenths - band->zero_rotation * 10;
    int degrees = LV_CLAMP(0, ((range < 0 ? -delta : delta) + 5) / 10, LV_ABS(range));
    int first_dirty = LV_MIN(band->lit_degrees, degrees);
    int dirty_degrees = LV_MAX(band->lit_degrees, degrees);
    if(band->alpha_mask) {
        int tenths = LV_CLAMP(0, range < 0 ? -delta : delta, LV_ABS(range) * 10);
        if(tenths == band->mask_tenths) return;
        ui_forester_band_update_mask(band, tenths);
        /* Round outwards, including sub-degree strokes at zero. */
        first_dirty = 0;
        dirty_degrees++;
    }
    band->lit_degrees = degrees;
    lv_point_t center = band_center(band);
    /* Only the Forester gradient changes behind the moving endpoint. */
    for(int from = first_dirty; from < dirty_degrees; from += 30) {
        int start, end;
        band_angles(band, from, LV_MIN(from + 30, dirty_degrees), &start, &end);
        lv_area_t dirty;
        lv_draw_arc_get_area(center.x, center.y, band->radius, start, end, band->width, false, &dirty);
        /* Forester Canvas endpoints differ from the needle by up to one degree. */
        int pad = band->alpha_mask ? 8 : 2;
        lv_area_increase(&dirty, pad, pad);
        lv_obj_invalidate_area(band->surface, &dirty);
    }
}

static void needle_angle_cb(void *needle, int32_t angle)
{
    ui_dial_t *dial = lv_obj_get_user_data(needle);
    lv_image_set_rotation(needle, angle);
    ui_dial_band_set_rotation(&dial->band, angle);
}

void ui_dial_create(ui_dial_t *dial, lv_obj_t *parent, int32_t x, int32_t y,
                    int32_t size, const char *bg, const lv_image_dsc_t *needle,
                    int32_t needle_x, int32_t needle_y,
                    int32_t pivot_x, int32_t pivot_y, int32_t angle)
{
    lv_obj_t *img;

    if(dial == NULL) {
        return;
    }

    dial->band = (ui_dial_band_t){0};
    dial->sweep = NULL;
    dial->size = size;
    dial->target_angle = angle;
    dial->root = ui_blank_container(parent);
    lv_obj_set_size(dial->root, size, size);
    lv_obj_set_pos(dial->root, x, y);

    /* 底图：普通流式绘制，不需要整图驻留 */
    img = lv_image_create(dial->root);
    lv_image_set_src(img, ui_assets_path(bg));
    lv_obj_set_pos(img, 0, 0);

    /* 指针：轴心设在表盘中心，绕中心旋转。
     * 指针图已按笔尖真实范围裁剪，因此摆放坐标和轴心由调用方按裁剪偏移给出。 */
    dial->needle = lv_image_create(dial->root);
    lv_obj_set_user_data(dial->needle, dial);
    lv_image_set_src(dial->needle, needle);
    lv_obj_set_pos(dial->needle, needle_x, needle_y);
    lv_image_set_pivot(dial->needle, pivot_x, pivot_y);
    lv_image_set_rotation(dial->needle, angle);
}

void ui_dial_set_angle(ui_dial_t *dial, int32_t angle)
{
    lv_anim_t anim;
    lv_anim_t *running;
    int32_t current;

    if(dial == NULL || dial->needle == NULL || dial->target_angle == angle) {
        return;
    }

    if(dial->sweep && dial->sweep->active) {
        dial->target_angle = angle;
        needle_angle_cb(dial->needle, angle);
        return;
    }

    running = lv_anim_get(dial->needle, needle_angle_cb);
    /* 保留有符号角度，不能用 image 的 0..3599 回读值跨零点插值。 */
    current = running != NULL ? running->current_value : dial->target_angle;
    dial->target_angle = angle;
    if(current == angle) {
        lv_anim_delete(dial->needle, needle_angle_cb);
        return;
    }

    if(running != NULL) {
        /* Redirect the existing tween from its last displayed sample. */
        running->start_value = current;
        running->end_value = angle;
        running->act_time = 0;
        running->last_timer_run = lv_tick_get();
        return;
    }

    lv_anim_init(&anim);
    /* 绑定图片而非调用方结构；LVGL 对象析构会自动删除该动画。 */
    lv_anim_set_var(&anim, dial->needle);
    lv_anim_set_exec_cb(&anim, needle_angle_cb);
    lv_anim_set_values(&anim, current, angle);
    lv_anim_set_duration(&anim, NEEDLE_ANIM_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_linear);
    lv_anim_start(&anim);
}

void ui_dial_add_labels(ui_dial_t *dial, const ui_dial_label_t *items,
                        size_t count, const lv_font_t *font,
                        lv_obj_t **out, size_t out_count)
{
    if(dial == NULL || items == NULL) {
        return;
    }

    for(size_t i = 0; i < count; i++) {
        lv_obj_t *label = ui_dial_add_text(dial, items[i].text, items[i].x,
                                           items[i].y, font);

        /* 需要句柄的调用方按顺序取走，超出容量的部分忽略 */
        if(out != NULL && i < out_count) {
            out[i] = label;
        }
    }
}

lv_obj_t *ui_dial_add_text(ui_dial_t *dial, const char *text, int32_t x,
                           int32_t y, const lv_font_t *font)
{
    lv_obj_t *label;

    if(dial == NULL || dial->root == NULL) {
        return NULL;
    }

    label = lv_label_create(dial->root);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_pos(label, x, y);

    return label;
}
