/* T113: composite only the changing strips of the shutdown GIF over the live UI. */
#include "ui/ui_boot.h"
#include "ui/ui_common.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>

typedef struct {
    uint16_t x, y, w, h;
} shutdown_rect_t;

typedef struct {
    uint32_t at_ms, offset, size;
    shutdown_rect_t rects[2];
} shutdown_frame_t;

#include "../../assets/compiled/shutdown.inc"
#define FRAME_COUNT (sizeof(frames) / sizeof(frames[0]))
extern const uint8_t ui_shutdown_data[];

typedef struct {
    lv_obj_t *image;
    lv_draw_buf_t *buf;
    lv_timer_t *timer;
    uint32_t start, next, updates;
} shutdown_player_t;

static void release_player(lv_event_t *event)
{
    shutdown_player_t *player = lv_event_get_user_data(event);
    if(player->timer) lv_timer_delete(player->timer);
    lv_image_cache_drop(player->buf);
    lv_draw_buf_destroy(player->buf);
    lv_free(player);
}

static bool apply_frame(shutdown_player_t *player, const shutdown_frame_t *frame)
{
    size_t expected = 0;
    for(unsigned i = 0; i < 2; ++i) {
        const shutdown_rect_t *r = &frame->rects[i];
        expected += (size_t)r->w * r->h;
    }
    if(!expected) return true;
    unsigned char *indices = NULL;
    size_t size = 0;
    LodePNGDecompressSettings settings = lodepng_default_decompress_settings;
    settings.max_output_size = expected;
    unsigned error = lodepng_zlib_decompress(&indices, &size, ui_shutdown_data + frame->offset,
                                             frame->size, &settings);
    if(error || size != expected) {
        lv_free(indices);
        return false;
    }

    const uint8_t *src = indices;
    lv_area_t bounds;
    lv_obj_get_coords(player->image, &bounds);
    for(unsigned i = 0; i < 2; ++i) {
        const shutdown_rect_t *r = &frame->rects[i];
        if(!r->w) continue;
        for(unsigned y = r->y; y < r->y + r->h; ++y) {
            uint32_t *row = (uint32_t *)(player->buf->data + y * player->buf->header.stride);
            for(unsigned x = r->x; x < r->x + r->w; ++x) row[x] = colors[*src++];
        }
        lv_area_t area = {r->x, r->y, r->x + r->w - 1, r->y + r->h - 1};
        lv_draw_buf_flush_cache(player->buf, &area);
        lv_area_move(&area, bounds.x1, bounds.y1);
        lv_obj_invalidate_area(player->image, &area);
    }
    lv_free(indices);
    return true;
}

static void advance(lv_timer_t *timer)
{
    shutdown_player_t *player = lv_timer_get_user_data(timer);
    uint32_t elapsed = lv_tick_elaps(player->start);
    /* Apply overdue deltas together before the next display refresh. */
    while(player->next < FRAME_COUNT && frames[player->next].at_ms <= elapsed) {
        if(!apply_frame(player, &frames[player->next])) {
            fprintf(stderr, "[shutdown] failed to decode frame %u\n", (unsigned)player->next);
            lv_timer_pause(timer);
            return;
        }
        ++player->next;
    }
    ++player->updates;
    if(player->next == FRAME_COUNT) {
        lv_timer_pause(timer);
        fprintf(stderr, "[shutdown] last_frame_ms=%u updates=%u frames=%u\n",
                (unsigned)lv_tick_elaps(player->start), (unsigned)player->updates,
                (unsigned)player->next);
        lv_obj_send_event(player->image, LV_EVENT_READY, NULL);
        return;
    }
    lv_timer_set_period(timer, frames[player->next].at_ms - elapsed);
}

lv_obj_t *ui_shutdown_create(lv_obj_t *screen)
{
    shutdown_player_t *player = lv_malloc_zeroed(sizeof(*player));
    if(!player) return NULL;
    player->start = lv_tick_get();
    player->buf = lv_draw_buf_create(UI_DESIGN_W, UI_DESIGN_H, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO);
    if(!player->buf) {
        lv_free(player);
        return NULL;
    }
    lv_draw_buf_clear(player->buf, NULL);
    /* The empty layer is transparent. Only the first two patches need a refresh. */
    lv_display_t *display = lv_obj_get_display(screen);
    lv_obj_update_layout(screen);
    lv_display_enable_invalidation(display, false);
    player->image = lv_image_create(screen);
    lv_obj_add_event_cb(player->image, release_player, LV_EVENT_DELETE, player);
    lv_image_set_src(player->image, player->buf);
    lv_obj_center(player->image);
    lv_obj_update_layout(player->image);
    lv_display_enable_invalidation(display, true);
    player->timer = lv_timer_create(advance, 1, player);
    if(!player->timer) {
        lv_obj_delete(player->image);
        return NULL;
    }
    fprintf(stderr, "[shutdown] partial redraw, %u frames\n", (unsigned)FRAME_COUNT);
    advance(player->timer);
    return player->image;
}
