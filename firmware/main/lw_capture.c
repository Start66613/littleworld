/*
 * On-board acceptance evidence: LVGL snapshots over the UART console.
 *
 *   shot [name]   render the active screen to a BMP, emit it base64-encoded
 *   tap X Y       synthesise one press/release at screen coordinates
 *   status        print heap, display size and the last captured frame
 *   sched         OS tick gaps: whether the LVGL task is being starved
 *
 * Protocol, one record per line, every line numbered so a lost line can be
 * recovered by re-running the command and merging by index:
 *   LCAP <index> <base64 chunk of 72 source bytes>
 *   LCAP END <line count>
 * The first chunk carries the 54-byte BMP header, the rest are pixel rows.
 *
 * The image is halved (for example 1024x600 -> 512x300) before encoding:
 * 460 800 bytes of BMP become 614 400 base64 characters, about 7 s at
 * 921600 baud. Halving keeps evidence readable and a capture inside one
 * UART session.
 *
 * SPDX-License-Identifier: MIT
 */
#include "lw_capture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdkconfig.h"

#include "bsp/esp-bsp.h"
#include "esp_console.h"
#include "sdmmc_cmd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "lw_net_esp.h"
#include "lw_v51_courtyard.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lw_diag_board.h"
#include "lw_content.h"
#include "lw_content_boot.h"
#include "lw_time_boot.h"
#include "lw_os.h"
#include "lw_bgm.h"
#include "lw_os_design.h"
#include "lw_visual_assets.h"
#include "lw_skin.h"
#include "esp_lv_adapter.h"
#if CONFIG_LW_FAULT_INJECT
#include "lw_fault.h"
#endif

static const char *TAG = "lw_capture";

#define CAP_SCALE 2          /* downscale factor of the emitted BMP */
#define CAP_B64_PER_LINE 96  /* must be a multiple of 4 */

static lv_display_t *s_snap_display;
static int s_last_w;
static int s_last_h;
static volatile int s_tap_x = -1;
static volatile int s_tap_y = -1;
static volatile int s_tap_step;   /* 0 idle, 1 pressed, 2 released */

static const char B64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* ---------------------------------------------------------------- input --- */

static void sim_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    const int step = s_tap_step;
    if (step == 0) {
        data->state = LV_INDEV_STATE_RELEASED;
        data->continue_reading = false;
        return;
    }
    data->point.x = (int32_t)s_tap_x;
    data->point.y = (int32_t)s_tap_y;
    if (step == 1) {
        data->state = LV_INDEV_STATE_PRESSED;
        s_tap_step = 2;
        data->continue_reading = true;   /* deliver the release in this poll */
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
        s_tap_step = 0;
        data->continue_reading = false;
    }
}

void lw_capture_attach_input(void)
{
    if (s_snap_display != NULL) {
        return;
    }
    lv_display_t *disp = lv_display_get_default();
    if (disp == NULL) {
        ESP_LOGW(TAG, "no default display yet, taps disabled");
        return;
    }
    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL) {
        ESP_LOGE(TAG, "cannot allocate a synthetic pointer device");
        return;
    }
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, sim_read_cb);
    lv_indev_set_display(indev, disp);
    s_snap_display = disp;
    ESP_LOGI(TAG, "synthetic pointer ready (%dx%d)",
             (int)lv_display_get_horizontal_resolution(disp),
             (int)lv_display_get_vertical_resolution(disp));
}

/* --------------------------------------------------------------- base64 --- */

static unsigned s_line;   /* index of the next LCAP line of the current shot */

/* The host reader drops a line now and then when the whole frame arrives as
 * fast as the UART can push it; the losses are deterministic (always the same
 * indices) which is the signature of a full receive queue rather than a noisy
 * cable. A tick of pacing every 64 lines costs about 100 ms for a frame and
 * makes the capture reliable. Dropped lines are still recoverable by index, so
 * this is only about not needing a dozen passes. */
#define CAP_PACE_LINES 64u

static void pace_capture(void)
{
    if ((s_line % CAP_PACE_LINES) == 0u) {
        fflush(stdout);
        vTaskDelay(1);
    }
}

static void emit_base64(const uint8_t *src, size_t len)
{
    char line[CAP_B64_PER_LINE + 4];
    size_t col = 0;
    size_t i = 0;
    while (i + 2 < len) {
        uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | src[i + 2];
        line[col++] = B64[(v >> 18) & 0x3F];
        line[col++] = B64[(v >> 12) & 0x3F];
        line[col++] = B64[(v >> 6) & 0x3F];
        line[col++] = B64[v & 0x3F];
        i += 3;
        if (col >= CAP_B64_PER_LINE) {
            line[col] = '\0';
            printf("LCAP %u %s\n", s_line++, line);
            pace_capture();
            col = 0;
        }
    }
    if (i < len) {
        uint32_t v = (uint32_t)src[i] << 16;
        if (i + 1 < len) {
            v |= (uint32_t)src[i + 1] << 8;
        }
        line[col++] = B64[(v >> 18) & 0x3F];
        line[col++] = B64[(v >> 12) & 0x3F];
        line[col++] = (i + 1 < len) ? B64[(v >> 6) & 0x3F] : '=';
        line[col++] = '=';
        line[col] = '\0';
        printf("LCAP %u %s\n", s_line++, line);
        pace_capture();
    } else if (col > 0) {
        /* Flush the tail of a block whose length is a multiple of 3: without
           this the last 24 bytes of every 1536-byte row silently vanished and
           the emitted BMP was 7 KB shorter than the header claimed. */
        line[col] = '\0';
        printf("LCAP %u %s\n", s_line++, line);
        pace_capture();
    }
    fflush(stdout);
}

static void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

/* Emits a 24-bit BMP of the snapshot, rows bottom-up, halved by `scale`. */
static void emit_bmp_rgb565(const uint8_t *data, uint32_t stride, int w, int h, int scale)
{
    const int out_w = w / scale;
    const int out_h = h / scale;
    const int row = (out_w * 3 + 3) & ~3;
    const uint32_t bytes = (uint32_t)row * (uint32_t)out_h;

    uint8_t head[54];
    memset(head, 0, sizeof(head));
    head[0] = 'B';
    head[1] = 'M';
    put_le32(&head[2], 54u + bytes);
    put_le32(&head[10], 54u);
    put_le32(&head[14], 40u);
    put_le32(&head[18], (uint32_t)out_w);
    put_le32(&head[22], (uint32_t)out_h);
    put_le16(&head[26], 1);
    put_le16(&head[28], 24);
    put_le32(&head[34], bytes);

    emit_base64(head, sizeof(head));

    uint8_t *line = NULL;
    line = (uint8_t *)calloc(1, (size_t)row);   /* zero padding keeps -Wmaybe-uninitialized happy */
    if (line == NULL) {
        ESP_LOGE(TAG, "no memory for a BMP row");
        fputs("LCAP FAIL rows\n", stdout);
        fflush(stdout);
        return;
    }
    for (int y = out_h - 1; y >= 0; y--) {
        const uint8_t *src = data + (size_t)(y * scale) * stride;
        uint8_t *dst = line;
        for (int x = 0; x < out_w; x++) {
            const int sx = x * scale;
            const uint16_t px = (uint16_t)(src[sx * 2] | (src[sx * 2 + 1] << 8));
            const uint8_t r = (uint8_t)((((px >> 11) & 0x1F) * 255) / 31);
            const uint8_t g = (uint8_t)((((px >> 5) & 0x3F) * 255) / 63);
            const uint8_t b = (uint8_t)(((px & 0x1F) * 255) / 31);
            dst[0] = b;   /* BMP stores BGR */
            dst[1] = g;
            dst[2] = r;
            dst += 3;
        }
        emit_base64(line, (size_t)row);
    }
    free(line);
    printf("LCAP END %u\n", s_line);
    fflush(stdout);
}

/* -------------------------------------------------------------- commands --- */

static int cmd_shot(int argc, char **argv)
{
    int scale = CAP_SCALE;
    if (argc > 1) {
        int requested = atoi(argv[1]);
        if (requested >= 1 && requested <= 4) {
            scale = requested;
        }
    }
    if (!bsp_display_lock(5000)) {
        ESP_LOGE(TAG, "LVGL lock timeout, screenshot skipped");
        fputs("LCAP FAIL lock\n", stdout);
        fflush(stdout);
        return 1;
    }
    lv_display_t *disp = lv_display_get_default();
    if (disp == NULL) {
        bsp_display_unlock();
        fputs("LCAP FAIL nodisp\n", stdout);
        fflush(stdout);
        return 1;
    }
    lv_draw_buf_t *buf = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    bsp_display_unlock();
    s_line = 0;
    if (buf == NULL) {
        ESP_LOGE(TAG, "snapshot failed");
        fputs("LCAP FAIL snapshot\n", stdout);
        fflush(stdout);
        return 1;
    }
    s_last_w = (int)buf->header.w;
    s_last_h = (int)buf->header.h;
    ESP_LOGI(TAG, "snapshot %dx%d stride %u", s_last_w, s_last_h,
             (unsigned)buf->header.stride);
    emit_bmp_rgb565(buf->data, buf->header.stride, s_last_w, s_last_h, scale);
    lv_draw_buf_destroy(buf);
    return 0;
}

static int cmd_tap(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: tap <x> <y>\n");
        return 1;
    }
    s_tap_x = atoi(argv[1]);
    s_tap_y = atoi(argv[2]);
    s_tap_step = 1;
    printf("tap %d %d queued\n", (int)s_tap_x, (int)s_tap_y);
    return 0;
}

static int cmd_status(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("heap free %u B, min %u B, psram %u B\n",
           (unsigned)esp_get_free_heap_size(),
           (unsigned)esp_get_minimum_free_heap_size(),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    lv_display_t *disp = lv_display_get_default();
    if (disp != NULL) {
        printf("display %dx%d, last shot %dx%d\n",
               (int)lv_display_get_horizontal_resolution(disp),
               (int)lv_display_get_vertical_resolution(disp),
               s_last_w, s_last_h);
    }
    /* The page/overlay pair is what a board test needs to prove a tap actually
     * navigated. Screenshots are 40 s over the console, and the dock retracts
     * after 4.5 s, so both states are unobservable by picture alone. */
    printf("page %d, overlay %d, dock %s\n",
           (int)lw_os_page(), (int)lw_os_overlay(),
           lw_os_dock_expanded() ? "open" : "closed");
    {
        lw_os_gate_t g;
        lw_os_gates(&g);
        printf("gates: frozen=%d boot=%d visible=%u invalidation=%d\n",
               g.frozen, g.boot_alive, (unsigned)g.boot_visible_ms, g.invalidation_enabled);
    }
    return 0;
}

#if CONFIG_LW_DIAG_CONSOLE
/* Read-only diagnostics. These commands never write anything: not flash, not
 * NVS, not the card, not the radio. They exist so a board test can ask for the
 * numbers instead of guessing from a boot log. */
static int cmd_diag(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!lw_diag_board_ready()) {
        printf("diag: board wiring not initialised yet\n");
        return 1;
    }
    lw_diag_report_t report;
    lw_diag_board_report(&report);
    static char text[CONFIG_LW_DIAG_MAX_TEXT];
    lw_diag_text(&report, text, sizeof(text));
    fputs(text, stdout);
    fflush(stdout);
    return 0;
}

static int cmd_diagjson(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!lw_diag_board_ready()) {
        printf("diagjson: board wiring not initialised yet\n");
        return 1;
    }
    lw_diag_report_t report;
    lw_diag_board_report(&report);
    static char json[2048];
    if (lw_diag_json(&report, json, sizeof(json)) == 0u) {
        printf("diagjson: report does not fit the buffer\n");
        return 1;
    }
    /* One line, prefixed so the PC collector can pick it out of the console
     * echo without parsing anything else. */
    printf("LWDJ %s\n", json);
    fflush(stdout);
    return 0;
}

static int cmd_diagerr(int argc, char **argv)
{
    /* Records a marker in the report so a later diag read shows what the
     * operator was doing. Writes RAM only. */
    char text[96];
    int used = snprintf(text, sizeof(text), "operator mark");
    if (argc >= 2) {
        used = snprintf(text, sizeof(text), "operator mark: %s", argv[1]);
    }
    (void)used;
    lw_diag_note_error(text, (uint32_t)(esp_timer_get_time() / 1000));
    printf("diag: %s\n", text);
    return 0;
}

static int cmd_content(int argc, char **argv)
{
    /* Read-only view of the boot-time content load. The file itself is on the
     * card; this only reports what the last parse accepted, so an operator can
     * tell "no card" from "card present but the file is wrong". */
    (void)argc;
    (void)argv;
    printf("%s\n", lw_content_boot_report());
    const lw_content_report_t *report = lw_content_report();
    printf("  status=%s version=%u memories=%u photos=%u letters=%u dialogues=%u lines=%u bytes=%u\n",
           lw_content_status_text(report->status), report->content_version, report->memories,
           report->photos, report->letters, report->dialogues, report->lines, report->bytes);
    if (report->status != LW_CONTENT_OK) {
        printf("  rejected at line %u\n", report->rejected);
    }
    if (report->source[0]) {
        printf("  source=%s\n", report->source);
    }
    fflush(stdout);
    return 0;
}

static int cmd_clock(int argc, char **argv)
{
    /* The effective clock, not the raw service state: source, whether it may be
     * presented as the real time, phase and the next boundary. A console that
     * only printed the SNTP state would leave "what does the screen show"
     * unanswered, which is the question an operator actually has. */
    (void)argc;
    (void)argv;
    printf("%s\n", lw_time_boot_report());
    fflush(stdout);
    return 0;
}

/* Speaker test: the board has shipped three audio chips' worth of silence. This
 * command is the shortest path from "a BGM file landed in the repo" to "I can
 * hear it", so it reports the codec state and the track geometry as well as
 * starting and stopping the loop. */
static int cmd_bgm(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "status";
    if (strcmp(what, "start") == 0) {
        bool ok = lw_bgm_start();
        printf("bgm: start %s\n", ok ? "requested" : "failed (no speaker path)");
    } else if (strcmp(what, "stop") == 0) {
        lw_bgm_stop();
        printf("bgm: stop requested\n");
    } else if (strcmp(what, "vol") == 0 && argc > 2) {
        unsigned percent = (unsigned)atoi(argv[2]);
        bool ok = lw_bgm_volume(percent);
        printf("bgm: volume %u%% %s\n", percent, ok ? "set" : "rejected");
    } else if (strcmp(what, "status") == 0) {
        printf("bgm: running=%d bytes=%u rate=%u\n", lw_bgm_running() ? 1 : 0, lw_bgm_bytes(),
               lw_bgm_rate());
    } else {
        printf("usage: bgm start|stop|status|vol N\n");
    }
    fflush(stdout);
    return 0;
}

/* The first-boot story only opens by itself once per power-up, so without a
 * command the only way to look at it twice is to flash twice. "story" prints
 * the stored progress, "story replay" plays it again from the opening (without
 * lowering the stored progress on a device that already finished it). */
/* Tapping is unreliable for these pages: the status icons sit on top of the
 * control-centre button, so a tap lands on an icon and the overlay never opens.
 * These two verbs just queue the same control id a tap would, which the OS tick
 * applies on its own thread. */
static int cmd_overlay(int argc, char **argv)
{
    if (argc < 2) {
        printf("overlay control|wifi\n");
        return 0;
    }
    if (strcmp(argv[1], "control") == 0) {
        lw_os_activate(OC_CONTROL);
    } else if (strcmp(argv[1], "wifi") == 0) {
        lw_os_activate(OC_WIFI);
    } else {
        printf("overlay: unknown page '%s'\n", argv[1]);
        return 1;
    }
    printf("overlay: %s queued\n", argv[1]);
    return 0;
}

static int cmd_wifi(int argc, char **argv)
{
    if (argc < 2) {
        printf("wifi scan|on\n");
        return 0;
    }
    if (strcmp(argv[1], "scan") == 0) {
        lw_os_activate(OC_SCAN);
    } else if (strcmp(argv[1], "on") == 0) {
        lw_os_activate(OC_WIFI_TOGGLE);
    } else if (strcmp(argv[1], "recover") == 0) {
        /* The C6 keeps running across a host reset, so after a run of hard
         * resets the link can stay mute. This toggles its reset line. */
        lw_net_esp_wifi_recover();
        printf("wifi recover: coprocessor reset, handshake restarted\n");
        fflush(stdout);
        return 0;
    } else {
        printf("wifi: unknown verb '%s'\n", argv[1]);
        return 1;
    }
    printf("wifi %s: queued\n", argv[1]);
    return 0;
}

/* The screenshot transfer takes about forty seconds at 115200 baud, which is
 * longer than the thirty-second idle timeout - so a capture of any page that
 * is not the standby screen kept being replaced by the standby screen halfway
 * through. Turning autolock off for the capture makes board screenshots
 * reproducible. */
static int cmd_autolock(int argc, char **argv)
{
    const bool on = argc <= 1 || strcmp(argv[1], "off") != 0;
    lw_os_ambient_autolock(on);
    printf("autolock: %s\n", on ? "on" : "off");
    fflush(stdout);
    return 0;
}

static int cmd_almanac(int argc, char **argv)
{    (void)argc;
    (void)argv;
    lw_os_open_almanac();
    printf("almanac: opening the lakeside journal (%u entries)\n", lw_os_almanac_count());
    fflush(stdout);
    return 0;
}

static int cmd_story(int argc, char **argv)
{    const char *what = argc > 1 ? argv[1] : "status";
    if (strcmp(what, "replay") == 0) {
        lw_os_story_replay();
        printf("story: replaying from the opening\n");
    } else if (strcmp(what, "done") == 0) {
        lw_story_progress_set(LW_STORY_DONE);
        printf("story: marked finished\n");
    } else {
        printf("story: progress=%u (0 not started, 1..%u fragments, %u finished)\n",
               lw_story_progress(), LW_STORY_FRAGMENTS, LW_STORY_DONE);
    }
    fflush(stdout);
    return 0;
}

static int cmd_anim(int argc, char **argv)
{
    /* Actor animation truth: which clip is playing, which frame index is
     * displayed, and how far the model clock has advanced. "sprites=2 running=2"
     * in diag only says the sprite objects are enabled; it cannot tell a frozen
     * animation (frame index stuck) from one whose frames happen to look alike. */
    if (argc > 1) {
        /* Repair path: the saved settings can carry animations=0, which freezes
         * every actor at frame 0 and makes all page transitions snap instead of
         * animating. That state survives reflashing because NVS is not erased,
         * so a console switch is the only way to undo it without a full reset. */
        if (strcmp(argv[1], "on") == 0 || strcmp(argv[1], "off") == 0) {
            bool on = strcmp(argv[1], "on") == 0;
            lw_os_animations_set(on);
            printf("anim: animations %s (saved)\n", on ? "on" : "off");
        } else {
            printf("usage: anim [on|off]\n");
        }
        fflush(stdout);
        return 0;
    }
    const lw_duo_t *duo = lw_os_duo_state();
    /* Motion mode 2 (OFF) makes update_actors() feed seek() a constant time of 0
     * for an idle actor, so the frame index never leaves 0 even though the model
     * clock keeps advancing. Printing it here separates "the animation is frozen"
     * from "the animation was deliberately switched off in settings". */
    printf("anim: motion_mode=%u animations_enabled=%u raw_mode=%u\n", (unsigned)lw_os_motion_get(),
           lw_os_animations_enabled(), lw_os_motion_mode_raw());
    for (unsigned i = 0; i < 2; i++) {
        const char *clip = lw_os_actor_clip(i);
        uint16_t frame = lw_os_actor_frame(i);
        printf("anim %u: clip=%s frame=%u motion=%u animation_ms=%u phase=%u\n", (unsigned)i,
               clip ? clip : "(none)", (unsigned)frame,
               duo ? (unsigned)duo->actors[i].motion : 0u,
               duo ? (unsigned)duo->actors[i].animation_ms : 0u,
               duo ? (unsigned)duo->phase : 0u);
    }
    fflush(stdout);
    return 0;
}

static int cmd_rpg(int argc, char **argv)
{
    /* The acceptance question for RPG motion is not "did the tile counter move"
     * but "did the pixel position on the glass move continuously". So print all
     * three layers at once: the logical tile, the interpolated tile point, and
     * the x/y the LVGL object actually carries. A teleporting actor shows a
     * screen jump equal to a whole tile (56 px horizontally, 22 px vertically);
     * a smooth one never moves more than a fraction of that per frame. */
    (void)argc;
    (void)argv;
    const lw_rpg_state_t *state = lw_os_rpg_state();
    if (!state) {
        printf("rpg: page not open\n");
        fflush(stdout);
        return 0;
    }
    for (int i = 0; i < LW_RPG_MAX_ACTORS; i++) {
        float fx = 0.0f, fy = 0.0f;
        lw_rpg_actor_point(state, i, &fx, &fy);
        lv_obj_t *o = lw_os_rpg_actor((unsigned)i);
        printf("rpg %d: tile=%d,%d point=%.2f,%.2f screen=%d,%d moving=%d\n",
               i, (int)state->actors[i].pos.x, (int)state->actors[i].pos.y,
               (double)fx, (double)fy,
               o ? (int)lv_obj_get_x(o) : -1, o ? (int)lv_obj_get_y(o) : -1,
               (int)state->actors[i].moving);
    }
    if (argc >= 2 && strcmp(argv[1], "reset") == 0) {
        lw_os_rpg_perf_reset();
        lw_assets_refill_perf_reset();
        printf("rpg: perf counters reset\n");
        fflush(stdout);
        return 0;
    }
    lw_rpg_perf_t perf;
    lw_os_rpg_perf(&perf);
    if (perf.frames) {
        printf("rpg perf: frames=%u refresh=%u ms avg=%u max=%u slow>=25ms=%u\n",
               perf.frames, perf.refresh_ms,
               perf.refresh_ms / perf.frames, perf.refresh_max_ms, perf.slow_frames);
        printf("rpg perf: taps=%u tap=%u ms max=%u core=%u label=%u orders=%u order=%u ms\n",
               perf.taps, perf.tap_ms, perf.tap_max_ms, perf.core_ms, perf.label_ms,
               perf.orders, perf.order_ms);
        printf("rpg perf: refresh split state=%u anchor=%u seek=%u ms\n",
               perf.state_ms, perf.anchor_ms, perf.seek_ms);
        {
            uint32_t calls = 0, borrowed = 0;
            lw_assets_refill_perf(&calls, &borrowed);
            printf("rpg perf: refill calls=%u borrowed=%u\n",
                   (unsigned)calls, (unsigned)borrowed);
        }
    }
    fflush(stdout);
    return 0;
}

static int cmd_sched(int argc, char **argv)
{
    /* How often the OS tick really ran. The OS timer is registered for 20 ms;
     * if the average gap is 120 ms the LVGL task is starved and every animation
     * is being sampled that much slower - which is what "frames are missing"
     * actually looks like on the panel. "sched reset" starts a fresh window. */
    if (argc >= 2 && strcmp(argv[1], "reset") == 0) {
        lw_os_tick_stats_reset();
        printf("sched: reset ok\n");
        fflush(stdout);
        return 0;
    }
    uint32_t calls = 0, worst = 0, avg = 0;
    lw_os_tick_stats(&calls, &worst, &avg);
    printf("sched: ticks=%u avg_gap=%u ms max_gap=%u ms (timer period 20 ms)\n",
           (unsigned)calls, (unsigned)avg, (unsigned)worst);
    fflush(stdout);
    return 0;
}

static int cmd_boot(int argc, char **argv)
{
    /* Boot animation evidence. The overlay is designed for ~2000 ms in FULL
     * motion mode (1740 ms hold + 260 ms fade); what the panel actually showed
     * is this. frames/elapsed is the rate the overlay was really animated at:
     * 100 frames over 2000 ms means it ran at the intended 20 ms cadence, and
     * 20 frames means the scheduler stretched a 2 s intro into 2 s of stutter.
     * Numbers freeze when the overlay is deleted, so this can be read at any
     * time after boot. "boot" while it is still up reports live values. */
    (void)argc;
    (void)argv;
    lw_os_boot_stats_t st = {0};
    lw_os_boot_stats(&st);
    unsigned rate = st.elapsed_ms ? (unsigned)((uint64_t)st.frames * 1000u / st.elapsed_ms) : 0u;
    printf("boot: frames=%u elapsed=%u ms visible=%u ms fps=%u active=%d skipped=%d\n",
           (unsigned)st.frames, (unsigned)st.elapsed_ms, (unsigned)st.visible_ms,
           rate, st.active ? 1 : 0, st.skipped ? 1 : 0);
    fflush(stdout);
    return 0;
}


/* Print what a full repaint costs, then hide one direct child of the active
 * screen at a time and print the same number again.  Whichever child makes the
 * repaint cheap is the expensive one. */
/* Bisect a full repaint over the screen's direct children, but run the
 * repaint in the LVGL thread: calling lv_refr_now() from the console task blew
 * the 12 KB console stack and reset the board. */

typedef struct { lv_obj_t *parent; } hideall_ctx_t;

static void hideall_tick(lv_timer_t *timer)
{
    hideall_ctx_t *ctx = (hideall_ctx_t *)lv_timer_get_user_data(timer);
    if (!ctx || !ctx->parent) { lv_timer_delete(timer); return; }
    const uint32_t count = lv_obj_get_child_count(ctx->parent);

    uint32_t t = lv_tick_get();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    const uint32_t shown = lv_tick_get() - t;

    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *c = lv_obj_get_child(ctx->parent, (int32_t)i);
        if (c) lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
    }
    t = lv_tick_get();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    const uint32_t hidden = lv_tick_get() - t;

    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *c = lv_obj_get_child(ctx->parent, (int32_t)i);
        if (c) lv_obj_remove_flag(c, LV_OBJ_FLAG_HIDDEN);
    }
    printf("hideall: %u children, shown %u ms, hidden %u ms\n", (unsigned)count,
           (unsigned)shown, (unsigned)hidden);
    lv_free(ctx);
    lv_timer_delete(timer);
}

static int cmd_hideall(int argc, char **argv)
{
    lv_obj_t *parent = lv_screen_active();
    if (!parent) { printf("hideall: no screen\n"); return 0; }
    for (int arg = 1; arg < argc; arg++) {
        const int32_t which = (int32_t)atoi(argv[arg]);
        lv_obj_t *child = lv_obj_get_child(parent, which);
        if (!child) { printf("hideall: no child %ld\n", (long)which); return 0; }
        parent = child;
    }
    hideall_ctx_t *ctx = (hideall_ctx_t *)lv_malloc(sizeof(*ctx));
    if (!ctx) { printf("hideall: no memory\n"); return 0; }
    ctx->parent = parent;
    lv_timer_create(hideall_tick, 150, ctx);
    printf("hideall: armed\n");
    return 0;
}

typedef struct { lv_obj_t *parent; uint32_t index, count; uint32_t base_ms; } bisect_ctx_t;

static void bisect_tick(lv_timer_t *timer)
{
    bisect_ctx_t *ctx = (bisect_ctx_t *)lv_timer_get_user_data(timer);
    lv_obj_t *screen = ctx ? ctx->parent : NULL;
    if (!ctx || !screen) { lv_timer_delete(timer); return; }

    if (ctx->index == 0 && ctx->count == 0) {
        uint32_t t = lv_tick_get();
        lv_obj_invalidate(screen);
        lv_refr_now(NULL);
        ctx->base_ms = lv_tick_get() - t;
        ctx->count = lv_obj_get_child_count(screen);
        printf("bisect: %u children, full repaint %u ms\n", (unsigned)ctx->count,
               (unsigned)ctx->base_ms);
        ctx->index = 1;
        return;
    }
    if (ctx->index > ctx->count) { lv_timer_delete(timer); return; }

    lv_obj_t *child = lv_obj_get_child(screen, (int32_t)(ctx->index - 1));
    if (child) {
        lv_area_t co;
        lv_obj_get_coords(child, &co);
        lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
        uint32_t t = lv_tick_get();
        lv_obj_invalidate(screen);
        lv_refr_now(NULL);
        uint32_t ms = lv_tick_get() - t;
        lv_obj_remove_flag(child, LV_OBJ_FLAG_HIDDEN);
        printf("bisect: hide %u -> %u ms  [%d,%d %dx%d]\n", (unsigned)(ctx->index - 1),
               (unsigned)ms, (int)co.x1, (int)co.y1,
               (int)lv_area_get_width(&co), (int)lv_area_get_height(&co));
    }
    ctx->index++;
}

static int cmd_bisect(int argc, char **argv)
{
    lv_obj_t *screen = lv_screen_active();
    if (!screen) { printf("bisect: no screen\n"); return 0; }
    lv_obj_t *parent = screen;
    for (int arg = 1; arg < argc; arg++) {
        const int32_t which = (int32_t)atoi(argv[arg]);
        lv_obj_t *child = lv_obj_get_child(parent, which);
        if (!child) { printf("bisect: no child %ld at depth %d\n", (long)which, arg - 1); return 0; }
        parent = child;
    }
    bisect_ctx_t *ctx = (bisect_ctx_t *)lv_malloc(sizeof(*ctx));
    if (!ctx) { printf("bisect: no memory\n"); return 0; }
    ctx->parent = parent; ctx->index = 0; ctx->count = 0; ctx->base_ms = 0;
    lv_timer_t *timer = lv_timer_create(bisect_tick, 120, ctx);
    lv_timer_set_repeat_count(timer, 40);
    printf("bisect: armed\n");
    return 0;
}

static int cmd_osperf(int argc, char **argv)
{
    /* Where the first frame goes (V4.6). lw_os_start() builds the whole first
     * screen synchronously inside the LVGL lock, and the panel shows nothing
     * until that returns, so these numbers are literally how long the user
     * stares at a black screen. The five parts add up to total; the interesting
     * comparison is against "first", which is measured at the first flush, not
     * at the end of the build - the gap between them is the flush itself. */
    (void)argc;
    (void)argv;
    lw_os_frame_stats_t st = {0};
    lw_os_frame_stats(&st);
    printf("osperf: renders=%u total=%u ms (wall=%u page=%u status=%u dock=%u tail=%u)\n",
           (unsigned)st.renders, (unsigned)st.last_total_ms, (unsigned)st.wall_ms,
           (unsigned)st.page_ms, (unsigned)st.status_ms, (unsigned)st.dock_ms,
           (unsigned)st.tail_ms);
    printf("osperf: title card on panel=%u ms, build done=%u ms, flush event=%u ms\n",
           (unsigned)st.splash_ms, (unsigned)st.build_ms, (unsigned)st.first_frame_ms);
    /* Card pool evidence. A page switch costs one card read when the pool misses,
     * so "reads" climbing by exactly the number of cards a page needs is the
     * signature of a cold pool, and reads standing still is a warm one. */
    lw_visual_stats_t vis=lw_visual_assets_stats();
    printf("osperf: cards reads=%u hits=%u refs=%u live=%u peak=%u\n",
           (unsigned)vis.reads, (unsigned)vis.hits, (unsigned)vis.refs,
           (unsigned)vis.live_bytes, (unsigned)vis.peak_bytes);
    /* Nine-slice pieces used to be one box plus one image each; the skin now
     * draws them from a single object, so the setter counters are gone and the
     * remaining cost shows up in the overlay total above. */
    printf("osperf: overlays=%u last overlay=%u ms\n",
           (unsigned)st.overlays,(unsigned)st.overlay_ms);
    fflush(stdout);
    return 0;
}

static int cmd_fps(int argc, char **argv)
{
    /* Real frame rate, measured by the LVGL adapter once a second. Without this
     * a performance claim is only an impression: the same screen can feel
     * "slow" because of one 300 ms repaint while the average is fine, or the
     * other way round. Reset with "fps reset" to measure a window. */
    lv_display_t *disp = s_snap_display ? s_snap_display : lv_display_get_default();
    if (disp == NULL) {
        printf("fps: no display\n");
        return 1;
    }
#if CONFIG_ESP_LVGL_ADAPTER_ENABLE_FPS_STATS
    if (argc >= 2 && strcmp(argv[1], "reset") == 0) {
        esp_err_t reset = esp_lv_adapter_fps_stats_reset(disp);
        printf("fps: reset %s\n", reset == ESP_OK ? "ok" : "failed");
        return reset == ESP_OK ? 0 : 1;
    }
    uint32_t fps = 0;
    esp_err_t err = esp_lv_adapter_get_fps(disp, &fps);
    if (err != ESP_OK) {
        printf("fps: unavailable (%s)\n", esp_err_to_name(err));
        return 1;
    }
    printf("fps: %u\n", (unsigned)fps);
#else
    (void)argc;
    (void)argv;
    printf("fps: statistics not compiled in (CONFIG_ESP_LVGL_ADAPTER_ENABLE_FPS_STATS)\n");
    return 1;
#endif
    fflush(stdout);
    return 0;
}
#endif /* CONFIG_LW_DIAG_CONSOLE */

#if CONFIG_LW_FAULT_INJECT
/* Fault injection console, only in a build that compiled the points in. The
 * command is intentionally awkward to type by accident and prints what it did,
 * because the whole point is that nobody mistakes an injected failure for a
 * real one in a log. */
static int cmd_fault(int argc, char **argv)
{
    if (argc < 2) {
        printf("fault: points are");
        for (int i = 0; i < (int)LW_FAULT_COUNT; i++) {
            printf(" %s", lw_fault_point_name((lw_fault_point_t)i));
        }
        printf("\nfault: <point> <times> | clear | status\n");
        return 1;
    }
    if (!strcmp(argv[1], "clear")) {
        lw_fault_clear();
        printf("fault: all points cleared\n");
        return 0;
    }
    if (!strcmp(argv[1], "status")) {
        printf("fault: %u injected since clear\n", lw_fault_total());
        for (int i = 0; i < (int)LW_FAULT_COUNT; i++) {
            printf("fault: %-16s remaining=%u\n", lw_fault_point_name((lw_fault_point_t)i),
                   lw_fault_remaining((lw_fault_point_t)i));
        }
        return 0;
    }
    int point = -1;
    for (int i = 0; i < (int)LW_FAULT_COUNT; i++) {
        if (!strcmp(argv[1], lw_fault_point_name((lw_fault_point_t)i))) {
            point = i;
        }
    }
    if (point < 0) {
        printf("fault: unknown point '%s'\n", argv[1]);
        return 1;
    }
    unsigned times = 1;
    if (argc >= 3) {
        times = (unsigned)strtoul(argv[2], NULL, 10);
    }
    lw_fault_arm((lw_fault_point_t)point, times);
    printf("fault: %s armed (%s)\n", argv[1], times == 0 ? "every call until cleared" : "limited shots");
    return 0;
}
#endif /* CONFIG_LW_FAULT_INJECT */

/* One 256x256 RGB565A8 frame at 1.125x: the unit the sprite cache reads. */
#define SDS_FRAME_BYTES 97512u
#define SDS_FRAMES 8u
#define SDS_MAX_CHUNK (96u * 1024u)

/* How fast can this card actually deliver a frame?
 *
 * Everything about the walking animation depends on the answer: at 50 ms per
 * frame a 97 KiB frame needs 1950 KB/s, so if the card delivers less, no amount
 * of caching in the engine can keep up and the honest fix is to cut bytes per
 * second rather than add buffers.
 *
 * The readings separate what could be slow:
 *   chunk=<n>   one open, sequential reads of <n> bytes. If throughput rises
 *               with the chunk size, transfer setup dominates and the fix is
 *               bigger reads; if it is flat, the bus is simply that slow.
 *   reopen      one open/seek/read/close per frame, the cache's shape.
 * The destination is PSRAM, like the frame cache: a 32 KiB internal DMA buffer
 * could not even be allocated once the UI was up (largest internal block was
 * 6144 B), so internal staging is not an option the engine can use.
 */
static size_t sd_read_chunks(const char *path, unsigned char *buf, size_t chunk, size_t total)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = 0;
    while (got < total) {
        size_t want = (total - got) < chunk ? (total - got) : chunk;
        size_t n = fread(buf, 1, want, f);
        if (!n) break;
        got += n;
    }
    fclose(f);
    return got;
}

static int cmd_sdspeed(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "/sdcard/littleworld/male.lwp";
    const size_t total = (size_t)SDS_FRAME_BYTES * SDS_FRAMES;
    /* Not static: a 95 KiB .bss buffer lives in internal DRAM and starved
     * bsp_display_lcd_init() on the real board (assert at
     * esp32_p4_wifi6_touch_lcd_7b.c:627), which rebooted the firmware. */
    unsigned char *buf = heap_caps_malloc(SDS_MAX_CHUNK, MALLOC_CAP_SPIRAM);
    if (bsp_sdcard) {
        printf("sdspeed: card name=%s freq=%u kHz width=%d\n", bsp_sdcard->cid.name,
               (unsigned)bsp_sdcard->real_freq_khz, (int)bsp_sdcard->log_bus_width);
    } else {
        printf("sdspeed: no card handle\n");
    }
    if (!buf) { printf("sdspeed: no PSRAM buffer\n"); return 1; }
    printf("sdspeed: %s  %u frames of %u B = %u B\n", path, (unsigned)SDS_FRAMES,
           (unsigned)SDS_FRAME_BYTES, (unsigned)total);

    static const size_t sizes[] = {4096u, 16384u, 32768u, 65536u, SDS_FRAME_BYTES};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        int64_t t0 = esp_timer_get_time();
        size_t got = sd_read_chunks(path, buf, sizes[i], total);
        int64_t t1 = esp_timer_get_time();
        unsigned ms = (unsigned)((t1 - t0) / 1000);
        printf("sdspeed: chunk=%-6u %u B in %u ms -> %u KB/s%s\n", (unsigned)sizes[i],
               (unsigned)got, ms, ms ? (unsigned)(got / ms) : 0,
               got == total ? "" : " (short)");
    }

    size_t c = 0;
    int64_t t2 = esp_timer_get_time();
    for (unsigned i = 0; i < SDS_FRAMES; i++) {
        FILE *f = fopen(path, "rb");
        if (!f) break;
        if (fseek(f, (long)(4096 + i * SDS_FRAME_BYTES), SEEK_SET) != 0) { fclose(f); break; }
        c += fread(buf, 1, SDS_FRAME_BYTES, f);
        fclose(f);
    }
    int64_t t3 = esp_timer_get_time();
    printf("sdspeed: reopen/frame %u B in %u ms -> %u us per 97 KiB frame\n",
           (unsigned)c, (unsigned)((t3 - t2) / 1000), (unsigned)((t3 - t2) / 1000 / 8));
    printf("sdspeed: a 50 ms/frame budget at 97 KiB needs 1950 KB/s\n");
    heap_caps_free(buf);
    return 0;
}
/* Raw block reads, straight to the driver, bypassing FATFS.
 *
 * If these are fast while sdspeed is slow, the file layer is the problem; if
 * they are also ~440 KB/s the bus itself is delivering that, and no file-system
 * tuning can help. A 2-bit slot at 40 MHz should reach megabytes per second.
 */
static int cmd_sdblk(int argc, char **argv)
{
    (void)argc; (void)argv;
    unsigned char *buf = heap_caps_malloc(SDS_MAX_CHUNK, MALLOC_CAP_SPIRAM);
    if (!buf) { printf("sdblk: no PSRAM buffer\n"); return 1; }
    if (!bsp_sdcard) { printf("sdblk: no card handle\n"); heap_caps_free(buf); return 1; }
    printf("sdblk: card freq=%u kHz width=%d\n", (unsigned)bsp_sdcard->real_freq_khz,
           (int)bsp_sdcard->log_bus_width);
    static const size_t blocks[] = {8u, 64u, 128u, 192u};
    for (unsigned i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++) {
        size_t n = blocks[i] * 512u;
        if (n > SDS_MAX_CHUNK) n = SDS_MAX_CHUNK;
        size_t count = n / 512u;
        int64_t t0 = esp_timer_get_time();
        esp_err_t err = sdmmc_read_sectors(bsp_sdcard, buf, 4096u / 512u, count);
        int64_t t1 = esp_timer_get_time();
        unsigned ms = (unsigned)((t1 - t0) / 1000);
        printf("sdblk: %u blocks (%u B) %s in %u ms -> %u KB/s\n", (unsigned)count, (unsigned)n,
               err == ESP_OK ? "ok" : "ERR", ms, ms ? (unsigned)(n / ms) : 0);
    }
    heap_caps_free(buf);
    return 0;
}
/* Restart the app. The reply is flushed first: the console task owns stdout, and
 * a restart that cuts the line off looks like a crash in the capture log. */
static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("reboot: restarting now\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(60));
    esp_restart();
    return 0;
}
/* Drive the courtyard weather from the PC: the same switch the on-screen
 * developer strip exposes, reachable over USB so the art can be checked
 * without tapping and waiting for a 40 s screenshot transfer. */
static int cmd_weather(int argc, char **argv)
{
    if (argc < 2) {
        printf("weather: clear=%d rain=%d night=%d ready=%d\n",
               (int)!lw_v51_courtyard_is_rain(), (int)lw_v51_courtyard_is_rain(),
               (int)lw_v51_courtyard_is_night(), (int)lw_v51_courtyard_ready());
        return 0;
    }
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "clear") == 0) lw_v51_courtyard_debug_weather(false);
        else if (strcmp(argv[i], "rain") == 0) lw_v51_courtyard_debug_weather(true);
        else if (strcmp(argv[i], "day") == 0) lw_v51_courtyard_debug_night(false);
        else if (strcmp(argv[i], "night") == 0) lw_v51_courtyard_debug_night(true);
        else {
            printf("weather: unknown \"%s\"; use clear rain day night\n", argv[i]);
            return 1;
        }
    }
    printf("weather: rain=%d night=%d ready=%d\n", (int)lw_v51_courtyard_is_rain(),
           (int)lw_v51_courtyard_is_night(), (int)lw_v51_courtyard_ready());
    return 0;
}

bool lw_capture_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_cfg.prompt = "lw>";
    repl_cfg.max_cmdline_length = 64;
    /* lv_snapshot_take renders a whole screen through the software renderer and
       overflowed the default 4 KiB console stack on the real board (stack
       protection fault in task "console_repl"), so give the REPL real room. */
    repl_cfg.task_stack_size = 16384;
    esp_console_dev_uart_config_t uart_cfg = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    if (esp_console_new_repl_uart(&uart_cfg, &repl_cfg, &repl) != ESP_OK) {
        ESP_LOGW(TAG, "console REPL unavailable");
        return false;
    }
    const esp_console_cmd_t c_shot = { .command = "shot", .help = "capture the screen as a base64 BMP",
                                       .func = &cmd_shot };
    const esp_console_cmd_t c_tap = { .command = "tap", .help = "tap <x> <y>", .func = &cmd_tap };
    const esp_console_cmd_t c_weather = { .command = "w", .help = "w [clear|rain|day|night]", .func = &cmd_weather };
    ESP_ERROR_CHECK(esp_console_cmd_register(&c_weather));
    const esp_console_cmd_t c_stat = { .command = "status", .help = "heap and display state",
                                       .func = &cmd_status };
    esp_console_cmd_register(&c_shot);
    esp_console_cmd_register(&c_tap);
    esp_console_cmd_register(&c_stat);
#if CONFIG_LW_DIAG_CONSOLE
    const esp_console_cmd_t c_diag = { .command = "diag", .help = "full read-only diagnostics block",
                                       .func = &cmd_diag };
    const esp_console_cmd_t c_diagjson = { .command = "diagjson", .help = "same report as one JSON line",
                                           .func = &cmd_diagjson };
    const esp_console_cmd_t c_diagerr = { .command = "diagerr", .help = "diagerr <text>: mark an operator note",
                                          .func = &cmd_diagerr };
    const esp_console_cmd_t c_content = { .command = "content",
                                          .help = "what the boot-time content file contained",
                                          .func = &cmd_content };
    const esp_console_cmd_t c_clock = { .command = "clock",
                                        .help = "effective clock: source, phase, next boundary",
                                        .func = &cmd_clock };
    const esp_console_cmd_t c_fps = { .command = "fps",
                                      .help = "measured frame rate (fps reset to start a window)",
                                      .func = &cmd_fps };
    const esp_console_cmd_t c_sched = { .command = "sched",
                                        .help = "OS tick gaps: is the LVGL task starved?",
                                        .func = &cmd_sched };
    const esp_console_cmd_t c_rpg = { .command = "rpg",
                                      .help = "rpg: tile, interpolated point and real screen position",
                                      .func = &cmd_rpg };
    const esp_console_cmd_t c_boot = { .command = "boot",
                                       .help = "boot: overlay frames, wall clock and real rate",
                                       .func = &cmd_boot };
    const esp_console_cmd_t c_osperf = { .command = "osperf",
                                         .help = "osperf: first-screen build split and first frame",
                                         .func = &cmd_osperf };
    const esp_console_cmd_t c_anim = { .command = "anim",
                                       .help = "actor clip, frame index and model clock",
                                       .func = &cmd_anim };
    const esp_console_cmd_t c_sdspeed = { .command = "sdspeed",
                                          .help = "sdspeed [file]: card read rate, reopen vs streaming",
                                          .func = &cmd_sdspeed };
    const esp_console_cmd_t c_sdblk = { .command = "sdblk", .help = "sdblk: raw block read rate, no FATFS", .func = &cmd_sdblk };
    esp_console_cmd_register(&c_sdblk);
    esp_console_cmd_register(&c_sdspeed);
    esp_console_cmd_register(&c_diag);
    esp_console_cmd_register(&c_diagjson);
    esp_console_cmd_register(&c_diagerr);
    esp_console_cmd_register(&c_content);
    esp_console_cmd_register(&c_clock);
    esp_console_cmd_register(&c_fps);
    esp_console_cmd_register(&c_sched);
    esp_console_cmd_register(&c_rpg);
    esp_console_cmd_register(&c_boot);
    esp_console_cmd_register(&c_osperf);
    const esp_console_cmd_t c_bisect = {
        .command = "bisect",
        .help = "bisect: full repaint cost, then with each screen child hidden",
        .func = &cmd_bisect
    };
    esp_console_cmd_register(&c_bisect);
    const esp_console_cmd_t c_hideall = {
        .command = "hideall",
        .help = "hideall [path]: hide all children of a node, repaint, restore",
        .func = &cmd_hideall
    };
    esp_console_cmd_register(&c_hideall);
    esp_console_cmd_register(&c_anim);

    const esp_console_cmd_t c_bgm = { .command = "bgm",
                                      .help = "bgm: start|stop|status|vol N - speaker test",
                                      .func = &cmd_bgm };
    esp_console_cmd_register(&c_bgm);

    const esp_console_cmd_t c_overlay = { .command = "overlay",
                                         .help = "overlay: control|wifi|lock - open a page without tapping",
                                         .func = &cmd_overlay };
    esp_console_cmd_register(&c_overlay);

    const esp_console_cmd_t c_wifi = { .command = "wifi",
                                       .help = "wifi: scan|enable|disable - drive the radio",
                                       .func = &cmd_wifi };
    esp_console_cmd_register(&c_wifi);

    const esp_console_cmd_t c_story = { .command = "story",
                                        .help = "story: status|replay|done - first-boot story",
                                        .func = &cmd_story };
    esp_console_cmd_register(&c_story);

    /* The almanac is reachable from the launcher and the memories page, but not
     * from the console, which made it awkward to check on the board: every look
     * meant walking the UI by touch. */
    const esp_console_cmd_t c_almanac = { .command = "almanac",
                                          .help = "almanac: open the lakeside journal",
                                          .func = &cmd_almanac };
    esp_console_cmd_register(&c_almanac);

    const esp_console_cmd_t c_autolock = { .command = "autolock",
                                           .help = "autolock: on|off - standby screen while capturing",
                                           .func = &cmd_autolock };
    esp_console_cmd_register(&c_autolock);
#endif
    /* A real restart, so "how long since boot" can be reproduced without
     * reflashing. esptool's --after hard_reset does not take on this CH343 link
     * (uptime kept climbing), and a board that has been up for two minutes is
     * not a board measured in its first ten seconds. */
    const esp_console_cmd_t c_reboot = { .command = "reboot",
                                         .help = "reboot: restart the app for a clean timing run",
                                         .func = &cmd_reboot };
    esp_console_cmd_register(&c_reboot);
#if CONFIG_LW_FAULT_INJECT
    const esp_console_cmd_t c_fault = { .command = "fault",
                                        .help = "fault <point> <times> | clear | status",
                                        .func = &cmd_fault };
    esp_console_cmd_register(&c_fault);
#endif
    if (esp_console_start_repl(repl) != ESP_OK) {
        ESP_LOGW(TAG, "console REPL failed to start");
        return false;
    }
    ESP_LOGI(TAG, "console ready on UART0 (shot / tap / status / diag / diagjson / content / clock / fps / sched)");
    return true;
}
