/* Shared LVGL framebuffer, pointer input and screenshots. SPDX-License-Identifier: MIT */
#include "host_display.h"
#include "host_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t s_frame[LW_HOST_WIDTH * LW_HOST_HEIGHT];
static lw_host_pointer_t s_pointer;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
#ifdef _WIN32
    (void)px_map;
    lw_host_window_present(area, s_frame);
#else
    (void)area;
    (void)px_map;
#endif
    lv_display_flush_ready(disp);
}

static uint32_t tick_cb(void)
{
    return (uint32_t)(uint64_t)host_wall_ms();
}

static void indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point.x = s_pointer.x;
    data->point.y = s_pointer.y;
    data->state = s_pointer.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

lv_display_t *lw_host_display_init(void)
{
    lv_init();
    lv_tick_set_cb(tick_cb);

    lv_display_t *disp = lv_display_create(LW_HOST_WIDTH, LW_HOST_HEIGHT);
    lv_display_set_flush_cb(disp, flush_cb);
    /* DIRECT keeps the same full framebuffer for BMPs and Win32, but redraws
     * only the dirty area. FULL is useful for reproducing the previous baseline. */
    const char *full = getenv("LW_HOST_FULL_REFR");
    lv_display_set_buffers(disp, s_frame, NULL, sizeof(s_frame),
                           full && strcmp(full, "1") == 0 ? LV_DISPLAY_RENDER_MODE_FULL :
                                                          LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_default(disp);

    lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_PINK), lv_palette_main(LV_PALETTE_PURPLE), false,
                          LV_FONT_DEFAULT);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, indev_read_cb);

    s_pointer.x = LW_HOST_WIDTH / 2;
    s_pointer.y = LW_HOST_HEIGHT / 2;
    return disp;
}

lw_host_pointer_t *lw_host_pointer(void)
{
    return &s_pointer;
}

/* ------------------------------------------------------------- screenshot */

int lw_host_screenshot_bmp(const char *path)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }
    const int width = LW_HOST_WIDTH;
    const int height = LW_HOST_HEIGHT;
    const int row_bytes = (width * 3 + 3) & ~3;
    const int data_size = row_bytes * height;

    uint8_t header[54];
    memset(header, 0, sizeof(header));
    header[0] = 'B';
    header[1] = 'M';
    uint32_t file_size = 54u + (uint32_t)data_size;
    uint32_t offset = 54;
    uint32_t dib = 40;
    int32_t w = width;
    int32_t h = height;
    uint16_t planes = 1;
    uint16_t bpp = 24;
    uint32_t image_size = (uint32_t)data_size;
    memcpy(header + 2, &file_size, 4);
    memcpy(header + 10, &offset, 4);
    memcpy(header + 14, &dib, 4);
    memcpy(header + 18, &w, 4);
    memcpy(header + 22, &h, 4);
    memcpy(header + 26, &planes, 2);
    memcpy(header + 28, &bpp, 2);
    memcpy(header + 34, &image_size, 4);
    bool ok = fwrite(header, 1, sizeof(header), file) == sizeof(header);

    uint8_t row[(LW_HOST_WIDTH * 3 + 3) & ~3];
    for (int y = height - 1; y >= 0 && ok; y--) {
        memset(row, 0, (size_t)row_bytes);
        for (int x = 0; x < width; x++) {
            uint16_t pixel = s_frame[y * width + x];
            row[x * 3 + 0] = (uint8_t)((pixel & 0x1F) * 255 / 31);
            row[x * 3 + 1] = (uint8_t)(((pixel >> 5) & 0x3F) * 255 / 63);
            row[x * 3 + 2] = (uint8_t)(((pixel >> 11) & 0x1F) * 255 / 31);
        }
        ok = fwrite(row, 1, (size_t)row_bytes, file) == (size_t)row_bytes;
    }
    if (fclose(file) != 0) ok = false;
    return ok ? 0 : -1;
}

#ifndef _WIN32
int lw_host_run_window(void)
{
    fputs("This simulator provides a headless display. Use --os-v2-test - DIR or --auto DIR.\n", stderr);
    return 2;
}
#endif
