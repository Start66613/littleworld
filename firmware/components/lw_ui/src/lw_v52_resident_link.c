/* Optional Little World resident request bridge. SPDX-License-Identifier: MIT */
#include "lw_v52_resident_link.h"

#if defined(ESP_PLATFORM) || defined(LW_RESIDENT_LINK_TEST)
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { RESPONSE_CAP = 1200, PAYLOAD_CAP = 768, REQUEST_CAP = 336, CONFIG_CAP = 120 };
typedef struct { uint8_t ip[4]; uint16_t port; } endpoint_t;
static const char *const kinds[] = {"move", "outfit", "dialogue"};
static const char *const scenes[] = {"room", "yard"};
static const char *const skies[] = {"clear", "cloudy", "rain", "storm", "snow", "unknown"};
static const char *const events[] = {"none", "read_and_return"};

static bool token_valid(const char *s)
{
    if (!s) return false;
    size_t i = 0;
    for (; s[i]; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (i >= 64 || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return i >= 32;
}

static bool parse_endpoint(const char *s, endpoint_t *out)
{
    endpoint_t ep = {0};
    if (!s || !out || strncmp(s, "http://", 7) != 0) return false;
    s += 7;
    for (unsigned i = 0; i < 5; ++i) {
        unsigned v = 0, n = 0;
        const bool zero = *s == '0';
        while (*s >= '0' && *s <= '9') {
            if ((zero && n) || n >= (i == 4 ? 5u : 3u)) return false;
            v = v * 10u + (unsigned)(*s++ - '0');
            ++n;
        }
        if (!n) return false;
        if (i != 4) {
            if (v > 255 || *s++ != (i == 3 ? ':' : '.')) return false;
            ep.ip[i] = (uint8_t)v;
        } else {
            if (v < 1024 || v > 65535 || *s) return false;
            ep.port = (uint16_t)v;
        }
    }
    const unsigned a = ep.ip[0], b = ep.ip[1];
    if (!(a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168)) ||
        ep.ip[3] == 0 || ep.ip[3] == 255) return false;
    *out = ep;
    return true;
}

/* Split config in place; no trailing data, key/value aliases or arbitrary URLs. */
static bool config_lines(char *s, char **url, char **bearer)
{
    if (strncmp(s, "LWAI1", 5) != 0 || (s[5] != '\n' && s[5] != '\r')) return false;
    char *p = s + 5;
    if (*p == '\r') ++p;
    if (*p++ != '\n') return false;
    *url = p;
    char *tail = strchr(p, '\n');
    if (!tail) return false;
    *tail++ = 0;
    if (tail - p > 1 && tail[-2] == '\r') tail[-2] = 0;
    *bearer = tail;
    char *end = strchr(tail, '\n');
    if (end) {
        if (end[1]) return false;
        *end = 0;
        if (end > tail && end[-1] == '\r') end[-1] = 0;
    }
    return **url && **bearer;
}

static bool request_valid(const lw_resident_link_request_t *q)
{
    return q && q->id != 0 && q->role < 2 && q->kind <= LW_RESIDENT_LINK_DIALOGUE &&
           q->scene < 2 && q->weather <= LW_RESIDENT_LINK_UNKNOWN &&
           q->event <= LW_RESIDENT_LINK_EVENT_READ_AND_RETURN &&
           (!q->scene || !q->event) &&
           (q->kind == LW_RESIDENT_LINK_DIALOGUE ? q->options == 0 :
                q->options != 0 && (q->options & ~UINT32_C(15)) == 0);
}

static size_t encode_request(char out[REQUEST_CAP], const lw_resident_link_request_t *q)
{
    if (!request_valid(q)) return 0;
    char choices[8];
    size_t n = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (!(q->options & (UINT32_C(1) << i))) continue;
        if (n) choices[n++] = ',';
        choices[n++] = (char)('0' + i);
    }
    choices[n] = 0;
    const int count = snprintf(out, REQUEST_CAP,
        "{\"v\":1,\"id\":%lu,\"actor\":%u,\"kind\":\"%s\",\"scene\":\"%s\","
        "\"weather\":\"%s\",\"choices\":[%s],\"event\":\"%s\"}",
        (unsigned long)q->id, (unsigned)q->role, kinds[q->kind], scenes[q->scene],
        skies[q->weather], choices, events[q->event]);
    return count > 0 && count < REQUEST_CAP ? (size_t)count : 0;
}

typedef struct { const unsigned char *p, *end; } json_t;

static void ws(json_t *j)
{
    while (j->p < j->end) {
        unsigned c = *j->p;
        if (c != ' ' && c != '\r' && c != '\n' && c != '\t') break;
        ++j->p;
    }
}

static bool character(json_t *j, unsigned c)
{
    ws(j);
    if (j->p == j->end || *j->p != c) return false;
    ++j->p;
    return true;
}

static bool literal(json_t *j, const char *s)
{
    ws(j);
    const size_t n = strlen(s);
    if ((size_t)(j->end - j->p) < n || memcmp(j->p, s, n) != 0) return false;
    j->p += n;
    return true;
}

static bool number(json_t *j, uint32_t *out)
{
    ws(j);
    if (j->p == j->end || *j->p < '0' || *j->p > '9') return false;
    const bool zero = *j->p == '0';
    uint32_t n = 0;
    unsigned digits = 0;
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
        if (zero && digits) return false;
        const uint32_t x = (uint32_t)(*j->p++ - '0');
        if (n > (UINT32_MAX - x) / 10u) return false;
        n = n * 10u + x;
        ++digits;
    }
    *out = n;
    return true;
}

static bool hex4(json_t *j, uint32_t *out)
{
    if (j->end - j->p < 4) return false;
    uint32_t n = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned c = *j->p++;
        unsigned m;
        if (c >= '0' && c <= '9') m = c - '0';
        else if (c >= 'a' && c <= 'f') m = c - 'a' + 10u;
        else if (c >= 'A' && c <= 'F') m = c - 'A' + 10u;
        else return false;
        n = n * 16u + m;
    }
    *out = n;
    return true;
}

static bool unicode(json_t *j, unsigned c, uint32_t *out)
{
    uint32_t n = c;
    if (c == '\\') {
        if (j->p == j->end) return false;
        c = *j->p++;
        if (c == 'u') {
            if (!hex4(j, &n)) return false;
            if (n >= 0xd800 && n <= 0xdbff) {
                uint32_t low;
                if (j->end - j->p < 2 || j->p[0] != '\\' || j->p[1] != 'u') return false;
                j->p += 2;
                if (!hex4(j, &low) || low < 0xdc00 || low > 0xdfff) return false;
                n = 0x10000u + ((n - 0xd800u) << 10u) + low - 0xdc00u;
            }
        } else if (c == '"' || c == '\\' || c == '/') n = c;
        else return false; /* newlines, tabs, and other controls are never game lines */
    } else if (c >= 128) {
        unsigned len, minimum;
        if (c >= 0xc2 && c <= 0xdf) { len = 1; minimum = 0x80; n = c & 0x1fu; }
        else if (c >= 0xe0 && c <= 0xef) { len = 2; minimum = 0x800; n = c & 0x0fu; }
        else if (c >= 0xf0 && c <= 0xf4) { len = 3; minimum = 0x10000; n = c & 7u; }
        else return false;
        if ((size_t)(j->end - j->p) < len) return false;
        for (unsigned i = 0; i < len; ++i) {
            const unsigned k = *j->p++;
            if ((k & 0xc0u) != 0x80) return false;
            n = (n << 6u) | (k & 0x3fu);
        }
        if (n < minimum) return false;
    }
    if (n < 32 || (n >= 0x7f && n <= 0x9f) || (n >= 0xd800 && n <= 0xdfff) ||
        n > 0x10ffff || (n >= 0x2028 && n <= 0x202e) || (n >= 0x2066 && n <= 0x2069))
        return false;
    *out = n;
    return true;
}

static unsigned utf8(char *dest, uint32_t n)
{
    const unsigned len = n < 0x80 ? 1u : n < 0x800 ? 2u : n < 0x10000 ? 3u : 4u;
    if (len == 1) dest[0] = (char)n;
    else {
        for (unsigned i = len; i > 1; --i) {
            dest[i - 1] = (char)(0x80u | (n & 0x3fu));
            n >>= 6;
        }
        dest[0] = (char)((len == 2 ? 0xc0u : len == 3 ? 0xe0u : 0xf0u) | n);
    }
    return len;
}

static bool string(json_t *j, char *out, size_t max, unsigned scalars)
{
    if (!character(j, '"')) return false;
    size_t n = 0;
    while (j->p < j->end) {
        const unsigned c = *j->p++;
        if (c == '"') { out[n] = 0; return true; }
        uint32_t cp;
        char encoded[4];
        if (!scalars || !unicode(j, c, &cp)) return false;
        --scalars;
        const unsigned bytes = utf8(encoded, cp);
        if (n + bytes >= max) return false;
        memcpy(out + n, encoded, bytes);
        n += bytes;
    }
    return false;
}

static bool decode_reply(const char *src, size_t n, const lw_resident_link_request_t *q,
                         lw_resident_link_reply_t *out)
{
    if (!src || !n || n > PAYLOAD_CAP || !request_valid(q) || !out) return false;
    json_t j = {(const unsigned char *)src, (const unsigned char *)src + n};
    lw_resident_link_reply_t r = {0};
    uint32_t version = 0, role = UINT32_MAX, choice = UINT32_MAX;
    unsigned seen = 0;
    char key[12], arg[12];
    if (!character(&j, '{')) return false;
    while (true) {
        if (!string(&j, key, sizeof(key), 11) || !character(&j, ':')) return false;
        unsigned field;
        if (strcmp(key, "v") == 0) {
            field = 1; if (!number(&j, &version)) return false;
        } else if (strcmp(key, "id") == 0) {
            field = 2; if (!number(&j, &r.id)) return false;
        } else if (strcmp(key, "actor") == 0) {
            field = 4; if (!number(&j, &role)) return false;
        } else if (strcmp(key, "kind") == 0) {
            field = 8;
            if (!string(&j, arg, sizeof(arg), 11) || strcmp(arg, kinds[q->kind]) != 0) return false;
        } else if (strcmp(key, "choice") == 0) {
            field = 16;
            if (q->kind == LW_RESIDENT_LINK_DIALOGUE) {
                if (!literal(&j, "null")) return false;
            } else if (!number(&j, &choice) || choice >= 4 ||
                       !(q->options & (UINT32_C(1) << choice))) return false;
        } else if (strcmp(key, "line") == 0) {
            field = 32;
            if (!string(&j, r.line, sizeof(r.line), LW_RESIDENT_LINK_LINE_SCALARS)) return false;
        } else if (strcmp(key, "source") == 0) {
            field = 64;
            if (!string(&j, arg, sizeof(arg), 11)) return false;
            if (strcmp(arg, "model") == 0) r.source = LW_RESIDENT_LINK_MODEL;
            else if (strcmp(arg, "offline") == 0) r.source = LW_RESIDENT_LINK_OFFLINE;
            else return false;
        } else return false;
        if (seen & field) return false;
        seen |= field;
        if (character(&j, '}')) break;
        if (!character(&j, ',')) return false;
    }
    ws(&j);
    if (j.p != j.end || seen != 127u || version != 1 || r.id != q->id || role != q->role ||
        (q->kind == LW_RESIDENT_LINK_DIALOGUE ? !r.line[0] : r.line[0])) return false;
    if (q->kind == LW_RESIDENT_LINK_DIALOGUE && r.line[strspn(r.line, " ")] == 0) return false;
    r.kind = q->kind;
    r.role = q->role;
    r.choice = q->kind == LW_RESIDENT_LINK_DIALOGUE ? UINT8_MAX : (uint8_t)choice;
    *out = r;
    return true;
}

static const char *seek_crlf(const char *p, const char *end)
{
    for (; end - p >= 2; ++p) if (p[0] == '\r' && p[1] == '\n') return p;
    return NULL;
}

static bool header_eq(const char *p, size_t len, const char *name)
{
    if (len != strlen(name)) return false;
    for (size_t i = 0; i < len; ++i) {
        unsigned c = (unsigned char)p[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != (unsigned char)name[i]) return false;
    }
    return true;
}

/* -1 malformed, 0 incomplete, 1 complete. This intentionally doesn't support
 * redirects, chunked streams, duplicate lengths, compression, or trailing data. */
static int envelope(const char *p, size_t n, const char **body, size_t *size)
{
    const char *end = p + n;
    const char *mark = seek_crlf(p, end);
    if (!mark) return 0;
    if (mark - p < 12 || (memcmp(p, "HTTP/1.0 200", 12) && memcmp(p, "HTTP/1.1 200", 12)) ||
        (mark - p > 12 && p[12] != ' ')) return -1;
    p = mark + 2;
    bool length_seen = false;
    size_t length = 0;
    while ((mark = seek_crlf(p, end)) != NULL) {
        if (p == mark) {
            if (!length_seen || !length) return -1;
            *body = p + 2;
            *size = length;
            const size_t have = (size_t)(end - *body);
            return have < length ? 0 : have == length ? 1 : -1;
        }
        const char *colon = memchr(p, ':', (size_t)(mark - p));
        if (!colon) return -1;
        const size_t field_len = (size_t)(colon - p);
        if (header_eq(p, field_len, "transfer-encoding")) return -1;
        if (header_eq(p, field_len, "content-encoding")) {
            const char *val = colon + 1;
            while (val < mark && *val == ' ') ++val;
            if (!header_eq(val, (size_t)(mark - val), "identity")) return -1;
        }
        if (header_eq(p, field_len, "content-length")) {
            if (length_seen) return -1;
            length_seen = true;
            const char *val = colon + 1;
            while (val < mark && (*val == ' ' || *val == '\t')) ++val;
            if (val == mark) return -1;
            for (; val < mark; ++val) {
                if (*val < '0' || *val > '9') return -1;
                length = 10u * length + (unsigned)(*val - '0');
                if (length > PAYLOAD_CAP) return -1;
            }
        }
        p = mark + 2;
    }
    return 0;
}
#endif

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

enum { LEASE_MS = 1850, IO_CHUNK = 256 };
typedef struct { lw_resident_link_request_t value; TickType_t queued; } item_t;
static struct {
    endpoint_t ep;
    char token[65];
    QueueHandle_t ask, answer;
    bool valid;
} link_state;

static void wipe(char *p, size_t n)
{
    volatile char *cursor = p;
    while (n--) *cursor++ = 0;
}

static bool wait_fd(int fd, bool sending, TickType_t started)
{
    for (;;) {
        const TickType_t elapsed = xTaskGetTickCount() - started;
        const TickType_t budget = pdMS_TO_TICKS(LEASE_MS);
        if (elapsed >= budget) return false;
        const uint32_t ms = (uint32_t)((budget - elapsed) * portTICK_PERIOD_MS);
        struct timeval t = {.tv_sec = (long)(ms / 1000u), .tv_usec = (long)((ms % 1000u) * 1000u)};
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        const int rc = select(fd + 1, sending ? NULL : &fds, sending ? &fds : NULL, NULL, &t);
        if (rc > 0) return true;
        if (rc == 0 || errno != EINTR) return false;
    }
}

static bool pending_errno(void)
{
    return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS;
}

static bool exchange(const item_t *item, lw_resident_link_reply_t *out)
{
    const TickType_t started = item->queued;
    if ((TickType_t)(xTaskGetTickCount() - started) >= pdMS_TO_TICKS(LEASE_MS)) return false;
    char data[REQUEST_CAP], wire[704], answer[RESPONSE_CAP];
    const size_t data_len = encode_request(data, &item->value);
    if (!data_len) return false;
    const endpoint_t *ep = &link_state.ep;
    const int req = snprintf(wire, sizeof(wire),
        "POST /v1/resident HTTP/1.1\r\nHost: %u.%u.%u.%u:%u\r\n"
        "Authorization: Bearer %s\r\nContent-Type: application/json\r\n"
        "Accept: application/json\r\nAccept-Encoding: identity\r\n"
        "Content-Length: %u\r\nConnection: close\r\n\r\n%s",
        (unsigned)ep->ip[0], (unsigned)ep->ip[1], (unsigned)ep->ip[2], (unsigned)ep->ip[3],
        (unsigned)ep->port, link_state.token, (unsigned)data_len, data);
    bool ok = false;
    int fd = -1;
    if (req <= 0 || req >= (int)sizeof(wire)) goto done;
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0 || fd >= FD_SETSIZE || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) goto done;
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(ep->port);
    sa.sin_addr.s_addr = htonl(((uint32_t)ep->ip[0] << 24u) | ((uint32_t)ep->ip[1] << 16u) |
                              ((uint32_t)ep->ip[2] << 8u) | ep->ip[3]);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 && !pending_errno()) goto done;
    if (!wait_fd(fd, true, started)) goto done;
    int socket_error = 0;
    socklen_t error_len = sizeof(socket_error);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &error_len) < 0 || socket_error)
        goto done;
    for (size_t offset = 0; offset < (size_t)req;) {
        if (!wait_fd(fd, true, started)) goto done;
        const ssize_t n = send(fd, wire + offset, (size_t)req - offset, 0);
        if (n > 0) offset += (size_t)n;
        else if (n == 0 || !pending_errno()) goto done;
    }
    for (size_t used = 0; used < sizeof(answer);) {
        const char *body;
        size_t length, room = sizeof(answer) - used;
        if (!wait_fd(fd, false, started)) goto done;
        const ssize_t n = recv(fd, answer + used, room < IO_CHUNK ? room : IO_CHUNK, 0);
        if (n <= 0) { if (n < 0 && pending_errno()) continue; break; }
        used += (size_t)n;
        const int complete = envelope(answer, used, &body, &length);
        if (complete < 0) break;
        if (complete > 0) {
            ok = (TickType_t)(xTaskGetTickCount() - started) < pdMS_TO_TICKS(LEASE_MS) &&
                 decode_reply(body, length, &item->value, out);
            break;
        }
    }
done:
    if (fd >= 0) close(fd);
    wipe(wire, sizeof(wire));
    return ok;
}

static void worker(void *unused)
{
    (void)unused;
    item_t item;
    for (;;) {
        lw_resident_link_reply_t reply;
        if (xQueueReceive(link_state.ask, &item, portMAX_DELAY) == pdTRUE &&
            exchange(&item, &reply)) (void)xQueueSend(link_state.answer, &reply, 0);
    }
}

bool lw_resident_link_start(const char *url, const char *bearer)
{
    if (link_state.valid) return true; /* can only undo by reboot without the file */
    endpoint_t ep;
    if (!parse_endpoint(url, &ep) || !token_valid(bearer)) return false;
    link_state.ask = xQueueCreate(1, sizeof(item_t));
    link_state.answer = xQueueCreate(3, sizeof(lw_resident_link_reply_t));
    if (link_state.ask && link_state.answer) {
        link_state.ep = ep;
        (void)memcpy(link_state.token, bearer, strlen(bearer) + 1);
        if (xTaskCreate(worker, "resident_link", 5632, NULL, tskIDLE_PRIORITY + 1, NULL) == pdPASS) {
            link_state.valid = true;
            return true;
        }
    }
    if (link_state.ask) vQueueDelete(link_state.ask);
    if (link_state.answer) vQueueDelete(link_state.answer);
    wipe((char *)&link_state, sizeof(link_state));
    return false;
}

bool lw_resident_link_start_configured(const char *root)
{
    if (link_state.valid) return true;
    if (!root || !*root) return false;
    char path[224], buf[CONFIG_CAP + 1];
    const int n = snprintf(path, sizeof(path), "%s/device/reslink.cfg", root);
    if (n < 1 || n >= (int)sizeof(path)) return false;
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    size_t len = 0;
    bool complete = false;
    while (len < sizeof(buf)) {
        const ssize_t got = read(fd, buf + len, sizeof(buf) - len);
        if (!got) { complete = true; break; }
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) break;
        len += (size_t)got;
    }
    (void)close(fd);
    char *url, *token;
    bool result = false;
    if (complete && len && !memchr(buf, 0, len)) {
        buf[len] = 0;
        result = config_lines(buf, &url, &token) && lw_resident_link_start(url, token);
    }
    wipe(buf, sizeof(buf));
    return result;
}

bool lw_resident_link_enabled(void) { return link_state.valid; }
bool lw_resident_link_submit(const lw_resident_link_request_t *q)
{
    if (!link_state.valid || !request_valid(q)) return false;
    const item_t item = {*q, xTaskGetTickCount()};
    return xQueueSend(link_state.ask, &item, 0) == pdTRUE;
}

bool lw_resident_link_poll(lw_resident_link_reply_t *out)
{
    return link_state.valid && out && xQueueReceive(link_state.answer, out, 0) == pdTRUE;
}
#else
bool lw_resident_link_start(const char *url, const char *bearer)
{ (void)url; (void)bearer; return false; }
bool lw_resident_link_start_configured(const char *root) { (void)root; return false; }
bool lw_resident_link_enabled(void) { return false; }
bool lw_resident_link_submit(const lw_resident_link_request_t *request)
{ (void)request; return false; }
bool lw_resident_link_poll(lw_resident_link_reply_t *reply)
{ (void)reply; return false; }
#endif
