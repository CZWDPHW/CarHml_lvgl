// 用于绘制一个半透明线性渐变效果，该渐变被裁剪为环形扇区，渐变轴沿弦方向。
#include "ui/widgets/ui_dial.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/lv_area_private.h"
#include <math.h>

enum { CENTER_RADIUS = 262, STROKE_WIDTH = 36, OUTER = 280, INNER = 244, SIDE = 560 };

/* 两个表盘共用一个象限镜像绘制。仅内外边缘像素需要做半透明覆盖处理，每一段区域的中间部分为实色填充。 */
typedef struct {
    int16_t inner, outer;
    int16_t solid_begin, solid_end;
} ring_row_t;

static ring_row_t ring_rows[OUTER];

static float radial_coverage(float x, float y)
{
    float yy = y * y;
    float xx = x * x;
    return LV_MIN(((OUTER + 0.5f) * (OUTER + 0.5f) - yy - xx) / (2 * OUTER),
                  (xx + yy - (INNER - 0.5f) * (INNER - 0.5f)) / (2 * INNER));
}

static void init_ring_rows(void)
{
    if(ring_rows[0].outer) return;
    for(int row = 0; row < OUTER; ++row) {
        float y = row + 0.5f;
        float outer_edge = (OUTER + 0.5f) * (OUTER + 0.5f) - y * y;
        float inner_edge = (INNER - 0.5f) * (INNER - 0.5f) - y * y;
        int outer = LV_MIN(OUTER, (int)sqrtf(outer_edge) + 1);
        int inner = inner_edge > 0 ? (int)sqrtf(inner_edge) : 0;
        int begin = inner, end = outer;
        while(begin < end && radial_coverage(begin + 0.5f, y) < 1) ++begin;
        while(end > begin && radial_coverage(end - 0.5f, y) < 1) --end;
        ring_rows[row] = (ring_row_t){inner, outer, begin, end};
    }
}

static void draw_forester_band(lv_event_t *event)
{
    ui_dial_band_t *band = lv_event_get_user_data(event);
    if(!band->mask_tenths) return;
    lv_area_t bounds;
    lv_obj_get_coords(band->surface, &bounds);
    int x = bounds.x1 + (lv_area_get_width(&bounds) - SIDE) / 2;
    int y = bounds.y1 + (lv_area_get_height(&bounds) - SIDE) / 2;
    lv_area_t area = {x, y, x + SIDE - 1, y + SIDE - 1};
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t saved_clip = layer->_clip_area;
    lv_area_t clip;
    if(!lv_area_intersect(&clip, &area, &saved_clip)) return;

/* 仅在本次重绘涉及的环段区域执行混合计算。特别地，指针在中心轮毂内移动时，无需执行渐变绘制任务。 */
    int top = clip.y1 - y - OUTER, bottom = clip.y2 - y - OUTER;
    int nearest = LV_MAX(0, LV_MAX(top, -1 - bottom));
    int farthest = LV_MAX(bottom, -1 - top);
    int outer = ring_rows[nearest].outer, inner = ring_rows[farthest].inner;
    int center = x + OUTER;
    clip.x1 = LV_MAX(clip.x1, center - outer);
    clip.x2 = LV_MIN(clip.x2, center + outer - 1);
    if(clip.x1 >= center - inner) clip.x1 = LV_MAX(clip.x1, center + inner);
    if(clip.x2 < center + inner) clip.x2 = LV_MIN(clip.x2, center - inner - 1);
    if(clip.x1 > clip.x2) return;
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = band->alpha_mask;
    image.recolor = band->color;
    image.opa = 153; /* Canvas.opacity = 0.6 */
    layer->_clip_area = clip;
    lv_draw_image(layer, &image, &area);
    layer->_clip_area = saved_clip;
}

static void delete_forester_band(lv_event_t *event)
{
    ui_dial_band_t *band = lv_event_get_user_data(event);
    lv_image_cache_drop(band->alpha_mask);
    lv_draw_buf_destroy(band->alpha_mask);
    band->alpha_mask = NULL;
}

void ui_forester_band_init(ui_dial_band_t *band, lv_obj_t *surface, bool speed)
{
    lv_draw_buf_t *mask = lv_draw_buf_create(SIDE, SIDE, LV_COLOR_FORMAT_A8, LV_STRIDE_AUTO);
    if(!mask) return;
    init_ring_rows();
    lv_draw_buf_clear(mask, NULL);
    *band = (ui_dial_band_t){.surface = surface, .alpha_mask = mask, .radius = OUTER,
                            .width = STROKE_WIDTH, .zero_rotation = speed ? -195 : 180,
                            .end_rotation = speed ? 15 : -12, .color = lv_color_hex(0x004a6b)};
    lv_obj_add_event_cb(surface, draw_forester_band, LV_EVENT_DRAW_MAIN_END, band);
    lv_obj_add_event_cb(surface, delete_forester_band, LV_EVENT_DELETE, band);
}

void ui_forester_band_set_color(ui_dial_band_t *band, lv_color_t color)
{
    if(!band->surface || lv_color_eq(band->color, color)) return;
    band->color = color;
    if(band->mask_tenths) lv_obj_invalidate(band->surface);
}

void ui_forester_band_update_mask(ui_dial_band_t *band, int tenths)
{
    band->mask_tenths = tenths;
    if(!tenths) return; /* Hidden until the next nonzero sample rebuilds the mask. */

    bool speed = band->zero_rotation < band->end_rotation;
    float start = speed ? 1.30f : 1.5819f;
    float sweep = speed ? tenths * (3.682566f / 2100)
                        : -tenths * (8000 * 0.0004208619782375f / 1920);
    float sx = cosf(start), sy = sinf(start);
    float ex = cosf(start + sweep), ey = sinf(start + sweep);
    float dx = CENTER_RADIUS * (ex - sx), dy = CENTER_RADIUS * (ey - sy);
    float inv_length_sq = 1.0f / (dx * dx + dy * dy);
    float gx = dx * inv_length_sq, gy = dy * inv_length_sq;
    float direction = speed ? 1.0f : -1.0f;
    bool major_arc = fabsf(sweep) > 3.14159265f;

    /* Both cap tests are linear along a scanline. Most ring spans lie
     * completely inside or outside the sector, so only the spans crossing
     * a cap need both tests per pixel. */
    for(int row = 0; row < SIDE; ++row) {
        float y = row + 0.5f - OUTER;
        const ring_row_t *span = &ring_rows[row < OUTER ? OUTER - 1 - row : row - OUTER];
        uint8_t *alpha = band->alpha_mask->data + row * band->alpha_mask->header.stride + OUTER;
        for(int side = 0; side < 2; ++side) {
            int left = side ? span->inner : -span->outer;
            int right = side ? span->outer : -span->inner;
            float x1 = left + 0.5f, x2 = right - 0.5f;
            float a1 = direction * (sx * y - sy * x1), a2 = direction * (sx * y - sy * x2);
            float b1 = direction * (ey * x1 - ex * y), b2 = direction * (ey * x2 - ex * y);
            bool outside_a = LV_MAX(a1, a2) <= -0.5f, outside_b = LV_MAX(b1, b2) <= -0.5f;
            if(major_arc ? outside_a && outside_b : outside_a || outside_b) {
                lv_memzero(alpha + left, right - left);
                continue;
            }
            bool inside_a = LV_MIN(a1, a2) >= 0.5f, inside_b = LV_MIN(b1, b2) >= 0.5f;
            bool inside = major_arc ? inside_a || inside_b : inside_a && inside_b;
            for(int col = left; col < right; ++col) {
                float x = col + 0.5f;
                int distance = side ? col : -1 - col;
                float coverage = (distance >= span->solid_begin && distance < span->solid_end)
                                     ? 1.0f : LV_CLAMP(0.0f, radial_coverage(x, y), 1.0f);
                if(!inside) {
                    float a = direction * (sx * y - sy * x);
                    float b = direction * (ey * x - ex * y);
                    float cap = (major_arc ? LV_MAX(a, b) : LV_MIN(a, b)) + 0.5f;
                    coverage = LV_CLAMP(0.0f, cap, coverage);
                }
                float t = (x - CENTER_RADIUS * sx) * gx + (y - CENTER_RADIUS * sy) * gy;
                alpha[col] = (uint8_t)(255 * coverage * LV_CLAMP(0.0f, t, 1.0f) + 0.5f);
            }
        }
    }
    lv_draw_buf_flush_cache(band->alpha_mask, NULL);
}
