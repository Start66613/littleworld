/* Bounded SD photo loading. SPDX-License-Identifier: MIT */
#include "lw_v5_photo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#include "lw_content.h"
#include "lw_path.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#define PHOTO_WIDTH_MAX 1024u
#define PHOTO_HEIGHT_MAX 600u
#define PHOTO_HEADER_SIZE 12u

static char photo_root[384];
static lv_image_dsc_t current_photo;
static unsigned selected;

static void *photo_alloc(size_t bytes)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(bytes);
#endif
}

void lw_v5_photo_dispose(lv_image_dsc_t *image)
{
    if (image != NULL && image->data != NULL) {
        lv_image_cache_drop(image);
        free((void *)image->data);
        memset(image, 0, sizeof(*image));
    }
}

void lw_v5_photos_release(void)
{
    lw_v5_photo_dispose(&current_photo);
}

void lw_v5_photos_reset(const char *root)
{
    lw_v5_photos_release();
    selected = 0;
    photo_root[0] = '\0';
    if (root != NULL && strlen(root) < sizeof(photo_root)) {
        strcpy(photo_root, root);
    }
}

unsigned lw_v5_photos_count(void)
{
    return lw_content_get()->photo_count;
}

unsigned lw_v5_photos_index(void)
{
    return selected;
}

const char *lw_v5_photos_title(unsigned index)
{
    return index < lw_v5_photos_count() ? lw_content_get()->photos[index].title : NULL;
}

const lv_image_dsc_t *lw_v5_photos_image(void)
{
    return current_photo.data != NULL ? &current_photo : NULL;
}

bool lw_v5_photo_decode(const char *relative, lv_image_dsc_t *output)
{
    char path[sizeof(photo_root) + LW_CONTENT_PATH_MAX];
    if (output == NULL || output->data != NULL || relative == NULL ||
        !lw_path_join(path, sizeof(path), photo_root, relative)) {
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;

    unsigned char header[PHOTO_HEADER_SIZE];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "LWPH0001", 8) != 0) {
        fclose(file);
        return false;
    }
    const unsigned width = header[8] | ((unsigned)header[9] << 8);
    const unsigned height = header[10] | ((unsigned)header[11] << 8);
    if (width == 0 || height == 0 || width > PHOTO_WIDTH_MAX || height > PHOTO_HEIGHT_MAX) {
        fclose(file);
        return false;
    }
    const size_t bytes = (size_t)width * height * 2;
    if (fseek(file, 0, SEEK_END) != 0 || ftell(file) != (long)(PHOTO_HEADER_SIZE + bytes) ||
        fseek(file, PHOTO_HEADER_SIZE, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    void *pixels = photo_alloc(bytes);
    const bool complete = pixels != NULL && fread(pixels, 1, bytes, file) == bytes &&
                          fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!complete) {
        free(pixels);
        return false;
    }
    *output = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                   .w = width, .h = height, .stride = width * 2},
        .data_size = (uint32_t)bytes, .data = pixels,
    };
    return true;
}

bool lw_v5_photos_select(unsigned index)
{
    if (index >= lw_v5_photos_count()) return false;
    if (selected == index && current_photo.data != NULL) return true;
    lw_v5_photos_release();
    selected = index;
    return lw_v5_photo_decode(lw_content_get()->photos[selected].path, &current_photo);
}

bool lw_v5_photos_step(int direction)
{
    const unsigned count = lw_v5_photos_count();
    if (count == 0) return false;
    /* Try one cycle at most, always freeing a previous allocation first. */
    for (unsigned i = 0; i < count; ++i) {
        const unsigned next = (selected + (direction < 0 ? count - 1 : 1)) % count;
        if (lw_v5_photos_select(next)) return true;
    }
    return false;
}

bool lw_v5_photos_load(void)
{
    return lw_v5_photos_select(selected) || lw_v5_photos_step(1);
}
