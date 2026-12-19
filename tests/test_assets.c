#include <stdio.h>
#include <string.h>
#include "ui/ui_common.h"
#include "ui/ui_assets.h"
#include "ui/ui_boot.h"

#define CHECK(expr) do { if(!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while(0)

int main(void)
{
    ui_lv_init();
    lv_fs_file_t a, b;
    unsigned char buf[8];
    uint32_t size, pos, n;
    CHECK(lv_fs_open(&a, UI_IMG("Boot/car_startup.gif"), LV_FS_MODE_RD) == LV_FS_RES_OK);
    CHECK(lv_fs_open(&b, UI_IMG("Boot/car_shutdown.gif"), LV_FS_MODE_RD) == LV_FS_RES_OK);
    CHECK(lv_fs_read(&a, buf, 3, &n) == LV_FS_RES_OK && n == 3 && !memcmp(buf, "GIF", 3));
    CHECK(lv_fs_tell(&b, &pos) == LV_FS_RES_OK && pos == 0);
    CHECK(lv_fs_seek(&b, 0, LV_FS_SEEK_END) == LV_FS_RES_OK);
    CHECK(lv_fs_tell(&b, &size) == LV_FS_RES_OK && size > 8);
    CHECK(lv_fs_seek(&b, size - 2, LV_FS_SEEK_SET) == LV_FS_RES_OK);
    CHECK(lv_fs_seek(&b, 1, LV_FS_SEEK_CUR) == LV_FS_RES_OK);
    CHECK(lv_fs_read(&b, buf, sizeof(buf), &n) == LV_FS_RES_OK && n == 1);
    CHECK(lv_fs_read(&b, buf, sizeof(buf), &n) == LV_FS_RES_OK && n == 0);
    CHECK(lv_fs_tell(&a, &pos) == LV_FS_RES_OK && pos == 3);
    CHECK(lv_fs_close(&a) == LV_FS_RES_OK && lv_fs_close(&b) == LV_FS_RES_OK);
#ifdef CARMW_EMBED_ASSETS
    CHECK(lv_fs_open(&a, UI_IMG("missing.png"), LV_FS_MODE_RD) != LV_FS_RES_OK);
    CHECK(lv_fs_open(&a, UI_IMG("Boot/car_startup.gif"), LV_FS_MODE_WR) != LV_FS_RES_OK);
#endif
    lv_image_dsc_t image = {0};
    CHECK(ui_assets_load_image(&image, "General13/speed.png"));
    CHECK(image.header.w && image.header.h && image.data_size);
    ui_assets_release_image(&image);

    /* The first ACC frame can already be OFF. Keep the last frame until ON. */
    lv_display_t *display = lv_display_create(UI_DESIGN_W, UI_DESIGN_H);
    lv_obj_t *screen = lv_display_get_screen_active(display);
    uint32_t children = lv_obj_get_child_count(screen);
    ui_boot_set_acc(false);
    CHECK(lv_obj_get_child_count(screen) == children + 1);
    lv_obj_t *gif = lv_obj_get_child(screen, -1);
#ifdef CARMW_SHUTDOWN_FRAMES
    const lv_draw_buf_t *overlay = lv_image_get_src(gif);
    CHECK(overlay && overlay->header.w == UI_DESIGN_W && overlay->header.h == UI_DESIGN_H);
    CHECK(overlay->data[3] == 255 && overlay->data[360 * overlay->header.stride + 3] == 0);
#else
    CHECK(lv_gif_is_loaded(gif) && lv_gif_get_loop_count(gif) == 1);
    lv_gif_pause(gif);
    lv_gif_next_frame(gif);
    int32_t frame = lv_gif_get_current_frame_index(gif);
#endif
    ui_boot_set_acc(false);
    CHECK(lv_obj_get_child_count(screen) == children + 1);
    CHECK(lv_obj_get_child(screen, -1) == gif);
#ifndef CARMW_SHUTDOWN_FRAMES
    CHECK(lv_gif_get_current_frame_index(gif) == frame);
#endif
    ui_boot_set_acc(true);
    CHECK(lv_obj_get_child_count(screen) == children);
    ui_boot_set_acc(false);
    CHECK(lv_obj_get_child_count(screen) == children + 1);
    ui_boot_set_acc(true);
    lv_display_delete(display);
    lv_deinit();
    return 0;
}
