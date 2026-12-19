/* BOARD: read-only LVGL drive backed by the image bytes in .rodata. */
#include "lvgl.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *path;
    uint32_t offset;
    uint32_t size;
} asset_entry_t;

extern const uint8_t ui_asset_data[];
static const asset_entry_t entries[] = {
#include "ui_asset_index.inc"
};

typedef struct {
    const asset_entry_t *entry;
    uint32_t pos;
} asset_file_t;

static int compare_path(const void *path, const void *entry)
{
    return strcmp(path, ((const asset_entry_t *)entry)->path);
}

static void *asset_open(lv_fs_drv_t *drv, const char *path, lv_fs_mode_t mode)
{
    (void)drv;
    if(mode != LV_FS_MODE_RD) return NULL;
    const asset_entry_t *entry = bsearch(path, entries, sizeof(entries) / sizeof(entries[0]),
                                         sizeof(entries[0]), compare_path);
    if(!entry) return NULL;
    asset_file_t *file = lv_malloc(sizeof(*file));
    if(file) *file = (asset_file_t){entry, 0};
    return file;
}

static lv_fs_res_t asset_close(lv_fs_drv_t *drv, void *handle)
{
    (void)drv;
    lv_free(handle);
    return LV_FS_RES_OK;
}

static lv_fs_res_t asset_read(lv_fs_drv_t *drv, void *handle, void *buf, uint32_t count, uint32_t *read)
{
    (void)drv;
    asset_file_t *file = handle;
    uint32_t remaining = file->entry->size - file->pos;
    if(count > remaining) count = remaining;
    if(count) memcpy(buf, ui_asset_data + file->entry->offset + file->pos, count);
    file->pos += count;
    *read = count;
    return LV_FS_RES_OK;
}

static lv_fs_res_t asset_seek(lv_fs_drv_t *drv, void *handle, uint32_t pos, lv_fs_whence_t whence)
{
    (void)drv;
    asset_file_t *file = handle;
    int64_t next;
    switch(whence) {
        case LV_FS_SEEK_SET: next = pos; break;
        case LV_FS_SEEK_CUR: next = (int64_t)file->pos + (int32_t)pos; break;
        case LV_FS_SEEK_END: next = (int64_t)file->entry->size + (int32_t)pos; break;
        default: return LV_FS_RES_INV_PARAM;
    }
    if(next < 0 || next > file->entry->size) return LV_FS_RES_INV_PARAM;
    file->pos = (uint32_t)next;
    return LV_FS_RES_OK;
}

static lv_fs_res_t asset_tell(lv_fs_drv_t *drv, void *handle, uint32_t *pos)
{
    (void)drv;
    *pos = ((asset_file_t *)handle)->pos;
    return LV_FS_RES_OK;
}

/*
初始化 LVGL 文件系统驱动，注册只读驱动 'A'，用于访问嵌入的资源数据。
*/
void ui_asset_fs_init(void)
{
    static lv_fs_drv_t drv;
    if(lv_fs_get_drv('A') == &drv) return;
    lv_fs_drv_init(&drv);
    drv.letter = 'A';
    drv.open_cb = asset_open;
    drv.close_cb = asset_close;
    drv.read_cb = asset_read;
    drv.seek_cb = asset_seek;
    drv.tell_cb = asset_tell;
    lv_fs_drv_register(&drv);
}
