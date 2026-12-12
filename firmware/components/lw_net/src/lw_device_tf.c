/* SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include "lw_device_tf.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "lw/lw_state.h"

enum { PATH_MAXIMUM = 256, PAYLOAD_MAXIMUM = 128, HEADER_BYTES = 12 };
static char directory[PATH_MAXIMUM];
static const char opt_in[] = "LWTF2";

static void wipe(void *data, size_t size)
{
    volatile unsigned char *p = data;
    while (size--) *p++ = 0;
}

void lw_device_tf_mount(const char *root)
{
    directory[0] = '\0';
    if (root != NULL && root[0] != '\0' &&
        snprintf(directory, sizeof(directory), "%s/device", root) >= (int)(sizeof(directory) - 12)) {
        directory[0] = '\0';
    }
}

bool lw_device_tf_mounted(void) { return directory[0] != '\0'; }

static bool path_for(char path[PATH_MAXIMUM], const char *name)
{
    if (!lw_device_tf_mounted() || !name || name[0] == '\0' || strlen(name) > 12) return false;
    for (const char *p = name; *p; ++p) {
        if ((*p < '0' || *p > '9') && (*p < 'A' || *p > 'Z') && *p != '.' && *p != '-')
            return false;
    }
    if (name[0] == '.') return false;
    return snprintf(path, PATH_MAXIMUM, "%s/%s", directory, name) < PATH_MAXIMUM;
}

static bool remove_file(const char *name)
{
    char path[PATH_MAXIMUM];
    return path_for(path, name) && (unlink(path) == 0 || errno == ENOENT);
}

/* A FILE allocates a newlib stream lock even for tiny marker reads. On
 * ESP32-P4 the card and hosted radio compete for internal RAM, and newlib
 * aborts rather than returning an error if it cannot make that lock. The
 * filesystem's descriptor operations already use its own synchronization. */
static bool read_exact(const char *name, void *data, size_t size)
{
    char path[PATH_MAXIMUM];
    if (!path_for(path, name)) return false;
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < size) {
        const ssize_t got = read(fd, (uint8_t *)data + done, size - done);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        done += (size_t)got;
    }
    uint8_t extra;
    ssize_t tail = -1;
    if (done == size) {
        do { tail = read(fd, &extra, 1); } while (tail < 0 && errno == EINTR);
    }
    return close(fd) == 0 && done == size && tail == 0;
}

static bool write_exact(const char *name, const void *data, size_t size)
{
    char path[PATH_MAXIMUM];
    if (!path_for(path, name)) return false;
    if (mkdir(directory, 0700) != 0 && errno != EEXIST) {
        /* FAT VFS versions may report EACCES for an already existing dir. */
        struct stat info;
        if (stat(directory, &info) != 0 || !S_ISDIR(info.st_mode)) return false;
    }
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < size) {
        const ssize_t sent = write(fd, (const uint8_t *)data + done, size - done);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) break;
        done += (size_t)sent;
    }
    int flushed = -1;
    if (done == size) {
        do { flushed = fsync(fd); } while (flushed != 0 && errno == EINTR);
    }
    return close(fd) == 0 && done == size && flushed == 0;
}

static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool slot_name(char name[13], const char *stem, unsigned slot)
{
    if (!stem || strlen(stem) > 7) return false;
    return snprintf(name, 13, "%s%u.LW", stem, slot) > 0;
}

static bool read_slot(const char *stem, unsigned slot, uint8_t *data, size_t size, uint32_t *seq)
{
    char name[13];
    if (!slot_name(name, stem, slot) || !read_exact(name, data, HEADER_BYTES + size) ||
        memcmp(data, "LWT1", 4) != 0) return false;
    /* CRC covers magic, sequence and payload. CRC itself is the trailer. */
    if (lw_crc32(data, size + 8) != get32(data + size + 8)) return false;
    *seq = get32(data + 4);
    return true;
}

static bool is_newer(uint32_t a, uint32_t b)
{
    return a != b && (uint32_t)(a - b) < UINT32_C(0x80000000);
}

static int latest(const char *stem, uint8_t data[2][HEADER_BYTES + PAYLOAD_MAXIMUM],
                  size_t size, uint32_t *seq)
{
    uint32_t seqs[2] = {0};
    const bool a = read_slot(stem, 0, data[0], size, &seqs[0]);
    const bool b = read_slot(stem, 1, data[1], size, &seqs[1]);
    if (!a && !b) return -1;
    const int slot = b && (!a || is_newer(seqs[1], seqs[0])) ? 1 : 0;
    *seq = seqs[slot];
    return slot;
}

bool lw_device_tf_load(const char *stem, void *payload, size_t size)
{
    if (!payload || !size || size > PAYLOAD_MAXIMUM || !lw_device_tf_mounted()) return false;
    uint8_t data[2][HEADER_BYTES + PAYLOAD_MAXIMUM];
    uint32_t seq;
    const int slot = latest(stem, data, size, &seq);
    if (slot >= 0) memcpy(payload, data[slot] + 8, size);
    wipe(data, sizeof(data));
    return slot >= 0;
}

bool lw_device_tf_save(const char *stem, const void *payload, size_t size)
{
    if (!payload || !size || size > PAYLOAD_MAXIMUM || !lw_device_tf_mounted()) return false;
    uint8_t data[2][HEADER_BYTES + PAYLOAD_MAXIMUM];
    uint32_t seq = 0;
    const int previous = latest(stem, data, size, &seq);
    bool success = previous >= 0 && memcmp(payload, data[previous] + 8, size) == 0;
    if (!success) {
        const unsigned next = previous == 0 ? 1 : 0;
        char name[13];
        memcpy(data[next], "LWT1", 4);
        put32(data[next] + 4, seq + 1);
        memcpy(data[next] + 8, payload, size);
        put32(data[next] + size + 8, lw_crc32(data[next], size + 8));
        success = slot_name(name, stem, next) && write_exact(name, data[next], HEADER_BYTES + size);
    }
    wipe(data, sizeof(data));
    return success;
}

bool lw_device_tf_prune_older(const char *stem, size_t size)
{
    if (!size || size > PAYLOAD_MAXIMUM || !lw_device_tf_mounted()) return false;
    uint8_t data[2][HEADER_BYTES + PAYLOAD_MAXIMUM];
    uint32_t seq;
    const int slot = latest(stem, data, size, &seq);
    wipe(data, sizeof(data));
    char name[13];
    return slot >= 0 && slot_name(name, stem, slot == 0 ? 1 : 0) && remove_file(name);
}

bool lw_device_tf_remove(const char *stem)
{
    char a[13], b[13];
    if (!slot_name(a, stem, 0) || !slot_name(b, stem, 1)) return false;
    const bool first = remove_file(a);
    const bool second = remove_file(b);
    return first && second;
}

bool lw_device_tf_wifi_get_id(uint8_t id[LW_TF_CARD_ID_BYTES])
{
    uint8_t marker[sizeof(opt_in) - 1 + LW_TF_CARD_ID_BYTES];
    if (!id || !read_exact("WIFI-YES.TXT", marker, sizeof(marker)) ||
        memcmp(marker, opt_in, sizeof(opt_in) - 1) != 0) return false;
    const uint8_t zero[LW_TF_CARD_ID_BYTES] = {0};
    if (!memcmp(marker + sizeof(opt_in) - 1, zero, sizeof(zero))) return false;
    memcpy(id, marker + sizeof(opt_in) - 1, LW_TF_CARD_ID_BYTES);
    return true;
}

bool lw_device_tf_wifi_set_id(const uint8_t id[LW_TF_CARD_ID_BYTES])
{
    if (!id) return remove_file("WIFI-YES.TXT");
    uint8_t marker[sizeof(opt_in) - 1 + LW_TF_CARD_ID_BYTES];
    memcpy(marker, opt_in, sizeof(opt_in) - 1);
    memcpy(marker + sizeof(opt_in) - 1, id, LW_TF_CARD_ID_BYTES);
    return write_exact("WIFI-YES.TXT", marker, sizeof(marker));
}
