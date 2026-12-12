/* Little World V6 bounded optional inference transport. SPDX-License-Identifier: MIT */
#if !defined(_WIN32) && !defined(ESP_PLATFORM) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#else
#include <arpa/inet.h>
#include <pthread.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#endif
#endif

#include "lw_v6_provider.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BRIDGE_PATH "/v1/life/decision"

enum {
    REQUEST_BYTES = 136, REPLY_BYTES = 284, HTTP_HEADER_BYTES = 768,
    AUTH_MAX = 64, CONFIG_MAX = 256
};

_Static_assert(LW_V6_PROVIDER_QUOTE_BYTES + LW_V6_PROVIDER_REFLECTION_BYTES + 44 == REPLY_BYTES,
               "provider response frame size");

typedef struct {
    uint32_t address;  /* IPv4 in host order */
    uint16_t port;
} endpoint_t;

typedef struct {
    lw_v6_provider_request_t request;
    uint32_t accepted_at;
} job_t;

typedef struct {
    char header[384];
    unsigned char request[REQUEST_BYTES];
    unsigned char response[HTTP_HEADER_BYTES + REPLY_BYTES];
#ifdef ESP_PLATFORM
    TaskHandle_t thread;
    QueueHandle_t ask, answer;
#elif defined(_WIN32)
    HANDLE thread;
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE ready;
#else
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t ready;
#endif
#ifndef ESP_PLATFORM
    job_t job;
    lw_v6_provider_reply_t reply;
    bool waiting, answered, stop;
#endif
} worker_t;

static struct {
    endpoint_t endpoint;
    char bearer[AUTH_MAX + 1];
    uint32_t session;
    worker_t *worker[LW_V6_PROVIDER_ACTORS];
    bool occupied[LW_V6_PROVIDER_ACTORS];
    lw_v6_provider_actor_stats_t stats[LW_V6_PROVIDER_ACTORS];
    unsigned poll_turn;
    bool enabled;
} provider;

static void wipe(void *p, size_t n)
{
    volatile unsigned char *cursor = p;
    while (n--) *cursor++ = 0;
}

static uint32_t get32(const unsigned char *src)
{
    return (uint32_t)src[0] | (uint32_t)src[1] << 8u |
           (uint32_t)src[2] << 16u | (uint32_t)src[3] << 24u;
}

static void put32(unsigned char *dst, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) dst[i] = (unsigned char)(value >> (8u * i));
}

static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool lower(char c) { return c >= 'a' && c <= 'z'; }

static bool valid_bearer(const char *s)
{
    if (!s) return false;
    unsigned count = 0;
    for (; *s; ++s) {
        const char c = *s;
        if (++count > AUTH_MAX ||
            !(digit(c) || lower(c) || (c >= 'A' && c <= 'Z') || c == '_' || c == '-'))
            return false;
    }
    return count >= 32;
}

/* Parsing decimal IPv4 ourselves keeps DNS and proxy resolution out of the
 * on-device transport and prevents ambiguous inet_aton spellings. */
static bool decimal(const char **p, unsigned max, unsigned *out)
{
    const char *s = *p;
    if (!digit(*s) || (*s == '0' && digit(s[1]))) return false;
    unsigned value = 0;
    do {
        value = value * 10u + (unsigned)(*s++ - '0');
        if (value > max) return false;
    } while (digit(*s));
    *p = s;
    *out = value;
    return true;
}

static bool parse_endpoint(const char *s, endpoint_t *out)
{
    if (!s || strncmp(s, "http://", 7) != 0) return false;
    s += 7;
    unsigned octet[4], port;
    for (unsigned i = 0; i < 4; ++i) {
        if (!decimal(&s, 255, &octet[i]) || *s++ != (i == 3 ? ':' : '.')) return false;
    }
    if (!decimal(&s, 65535, &port) || !port || strcmp(s, BRIDGE_PATH)) return false;
    const bool lan = octet[0] == 10 ||
                     (octet[0] == 172 && octet[1] >= 16 && octet[1] <= 31) ||
                     (octet[0] == 192 && octet[1] == 168);
#ifdef ESP_PLATFORM
    if (!lan) return false;
#else
    if (!lan && octet[0] != 127) return false;
#endif
    out->port = (uint16_t)port;
    out->address = ((uint32_t)octet[0] << 24u) | ((uint32_t)octet[1] << 16u) |
                   ((uint32_t)octet[2] << 8u) | (uint32_t)octet[3];
    return true;
}

static bool read_slug(const lw_v6_provider_evidence_t *e, size_t *n)
{
    *n = 0;
    if (!e->event)
        return !e->revision && !e->page && !e->page_crc32 && !e->slug[0];
    if (!lower(e->slug[0]) && !digit(e->slug[0])) return false;
    while (*n < sizeof(e->slug)) {
        const char c = e->slug[*n];
        if (!c) return true;
        if (!(lower(c) || digit(c) || c == '_' || c == '-')) return false;
        ++*n;
    }
    return false;
}

static bool request_valid(const lw_v6_provider_request_t *q, size_t *slug_size)
{
    if (!q || !q->id || q->actor >= LW_V6_PROVIDER_ACTORS || q->room > 4 ||
        q->weather > 6 || q->hour > 23 || q->energy > 100 || q->hunger > 100 ||
        q->comfort > 100 || q->mood > 100 || q->affinity > 100 || q->plant > 100 ||
        q->literary > 100 || !q->count || q->count > LW_V6_PROVIDER_MAX_OPTIONS ||
        q->memory_count > LW_V6_PROVIDER_MAX_MEMORIES || !read_slug(&q->reading, slug_size))
        return false;
    for (unsigned i = 0; i < q->count; ++i) {
        const lw_v6_provider_choice_t option = q->choices[i];
        if (option.action >= LW_V6_ADVICE_ACTION_COUNT ||
            (option.action == LW_V6_ADVICE_MOVE && option.target > 4)) return false;
        for (unsigned j = 0; j < i; ++j) {
            if (q->choices[j].action == option.action && q->choices[j].target == option.target)
                return false;
        }
    }
    for (unsigned i = 0; i < q->memory_count; ++i) {
        if (q->memories[i].action >= LW_V6_ADVICE_ACTION_COUNT ||
            q->memories[i].room > 4 || q->memories[i].age_hours > 168) return false;
    }
    return true;
}

static bool encode_request(unsigned char out[REQUEST_BYTES],
                           const lw_v6_provider_request_t *q, uint32_t session)
{
    size_t slug_size;
    if (!request_valid(q, &slug_size) || !session) return false;
    memset(out, 0, REQUEST_BYTES);
    memcpy(out, "L6Q1", 4);
    put32(out + 4, q->id);
    put32(out + 8, q->generation);
    put32(out + 12, q->day);
    put32(out + 16, session);
    put32(out + 20, q->reading.event);
    put32(out + 24, q->reading.revision);
    put32(out + 28, q->reading.page);
    put32(out + 32, q->reading.page_crc32);
    const unsigned char state[] = {
        q->actor, q->room, q->weather, q->hour, q->energy, q->hunger, q->comfort, q->mood,
        q->affinity, q->plant, q->literary, q->count, q->memory_count
    };
    memcpy(out + 36, state, sizeof(state));
    for (unsigned i = 0; i < q->count; ++i) {
        out[52 + i * 2] = q->choices[i].action;
        out[53 + i * 2] = q->choices[i].target;
    }
    for (unsigned i = 0; i < q->memory_count; ++i) {
        out[76 + i * 3] = q->memories[i].action;
        out[77 + i * 3] = q->memories[i].room;
        out[78 + i * 3] = q->memories[i].age_hours;
    }
    memcpy(out + 88, q->reading.slug, slug_size);
    return true;
}

static bool text_valid(const unsigned char *text, size_t len)
{
    for (size_t i = 0; i < len;) {
        const unsigned c = text[i++];
        unsigned rest, scalar, minimum;
        if (c < 0x80u) {
            if (c < 0x20u || c == 0x7fu || c == '<' || c == '>' || c == 0x60u) return false;
            continue;
        }
        if (c >= 0xc2u && c <= 0xdfu) {
            rest = 1; scalar = c & 0x1fu; minimum = 0x80u;
        } else if (c >= 0xe0u && c <= 0xefu) {
            rest = 2; scalar = c & 15u; minimum = 0x800u;
        } else if (c >= 0xf0u && c <= 0xf4u) {
            rest = 3; scalar = c & 7u; minimum = 0x10000u;
        } else {
            return false;
        }
        if (len - i < rest) return false;
        while (rest--) {
            const unsigned byte = text[i++];
            if ((byte & 0xc0u) != 0x80u) return false;
            scalar = (scalar << 6u) | (byte & 0x3fu);
        }
        if (scalar < minimum || scalar <= 0x9fu || scalar > 0x10ffffu ||
            (scalar >= 0xd800u && scalar <= 0xdfffu) || scalar == 0x00adu ||
            scalar == 0x061cu || scalar == 0xfeffu || (scalar & 0xffffu) >= 0xfffeu ||
            (scalar >= 0x200bu && scalar <= 0x200fu) ||
            (scalar >= 0x2028u && scalar <= 0x202eu) ||
            (scalar >= 0x2060u && scalar <= 0x206fu)) return false;
    }
    return true;
}

static bool empty(const unsigned char *p, size_t n)
{
    while (n--) if (*p++) return false;
    return true;
}

static void default_reply(const lw_v6_provider_request_t *q, lw_v6_provider_reply_t *out,
                          lw_v6_provider_status_t status)
{
    memset(out, 0, sizeof(*out));
    out->id = q->id;
    out->generation = q->generation;
    out->actor = q->actor;
    out->slot = LW_V6_PROVIDER_NO_SLOT;
    out->status = (uint8_t)status;
}

static bool model_success(unsigned status)
{
    return status == LW_V6_PROVIDER_MODEL_LOCAL || status == LW_V6_PROVIDER_MODEL_DEEPSEEK;
}

bool lw_v6_provider_reply_matches(const lw_v6_provider_reply_t *a,
                                  const lw_v6_provider_request_t *q)
{
    return a && q && model_success(a->status) && a->id == q->id &&
           a->generation == q->generation && a->actor == q->actor &&
           a->slot < q->count && q->count <= LW_V6_PROVIDER_MAX_OPTIONS &&
           a->reason < LW_V6_ADVICE_REASON_COUNT &&
           (!a->evidence || a->evidence == q->reading.event);
}

static bool decode_reply(const unsigned char s[REPLY_BYTES], const lw_v6_provider_request_t *q,
                         uint32_t session, lw_v6_provider_reply_t *out)
{
    const unsigned status = s[36], slot = s[38], reason = s[39], flags = s[40];
    const uint32_t evidence = get32(s + 16), prompt = get32(s + 20),
                   completion = get32(s + 24), cached = get32(s + 28);
    const unsigned quote_size = s[41], reflection_size = s[42];
    const unsigned char *quote = s + 44;
    const unsigned char *reflection = quote + LW_V6_PROVIDER_QUOTE_BYTES;
    if (memcmp(s, "L6R1", 4) || get32(s + 4) != q->id || get32(s + 8) != q->generation ||
        get32(s + 12) != session || s[37] != q->actor || s[43] ||
        status >= LW_V6_PROVIDER_TRANSPORT ||
        reason >= LW_V6_ADVICE_REASON_COUNT || flags > 7 || cached > prompt ||
        (!(flags & LW_V6_PROVIDER_USAGE_REPORTED) && (prompt || completion || cached)) ||
        (!(flags & LW_V6_PROVIDER_CACHE_REPORTED) && cached) ||
        ((flags & LW_V6_PROVIDER_CACHE_REPORTED) && !(flags & LW_V6_PROVIDER_USAGE_REPORTED)) ||
        ((flags & LW_V6_PROVIDER_USAGE_REPORTED) && !(flags & LW_V6_PROVIDER_ATTEMPTED)) ||
        quote_size > LW_V6_PROVIDER_QUOTE_BYTES || reflection_size > LW_V6_PROVIDER_REFLECTION_BYTES)
        return false;
    if (model_success(status)) {
        if (slot >= q->count || !(flags & LW_V6_PROVIDER_ATTEMPTED)) return false;
    } else if (slot != LW_V6_PROVIDER_NO_SLOT || reason || evidence) {
        return false;
    }
    if (evidence) {
        if (evidence != q->reading.event || !quote_size || !reflection_size ||
            !text_valid(quote, quote_size) || !text_valid(reflection, reflection_size)) return false;
    } else if (quote_size || reflection_size) {
        return false;
    }
    if (!empty(quote + quote_size, LW_V6_PROVIDER_QUOTE_BYTES - quote_size) ||
        !empty(reflection + reflection_size, LW_V6_PROVIDER_REFLECTION_BYTES - reflection_size))
        return false;

    default_reply(q, out, (lw_v6_provider_status_t)status);
    out->slot = (uint8_t)slot;
    out->reason = (uint8_t)reason;
    out->usage_flags = (uint8_t)flags;
    out->evidence = evidence;
    out->prompt_tokens = prompt;
    out->completion_tokens = completion;
    out->cached_tokens = cached;
    memcpy(out->quote, quote, quote_size);
    memcpy(out->reflection, reflection, reflection_size);
    return true;
}

static unsigned char ascii_lower(unsigned char c)
{
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static bool header_name(const unsigned char *s, size_t size, const char *name)
{
    if (size != strlen(name)) return false;
    for (size_t i = 0; i < size; ++i)
        if (ascii_lower(s[i]) != (unsigned char)name[i]) return false;
    return true;
}

static const unsigned char *line_end(const unsigned char *p, const unsigned char *end)
{
    for (; end - p > 1; ++p)
        if (*p == '\r' && p[1] == '\n') return p;
    return NULL;
}

/* Returns zero while incomplete, negative for a malformed envelope. */
static int http_body(const unsigned char *p, size_t used, const unsigned char **body)
{
    if (used < 16) return 0;
    if ((memcmp(p, "HTTP/1.1 200 ", 13) && memcmp(p, "HTTP/1.0 200 ", 13))) return -1;
    const unsigned char *end = p + used, *header_end = NULL;
    for (const unsigned char *i = p; end - i >= 4; ++i) {
        if (!memcmp(i, "\r\n\r\n", 4)) {
            header_end = i + 2;
            break;
        }
    }
    if (!header_end) return used < HTTP_HEADER_BYTES ? 0 : -1;
    if (header_end + 2 - p > HTTP_HEADER_BYTES) return -1;
    const unsigned char *line = line_end(p, header_end);
    if (!line) return -1;
    bool length = false, type = false;
    for (p = line + 2; p < header_end; p = line + 2) {
        line = line_end(p, header_end);
        if (!line || p == line || *p == ' ' || *p == '\t') return -1;
        const unsigned char *colon = memchr(p, ':', (size_t)(line - p));
        if (!colon || colon == p) return -1;
        const unsigned char *value = colon + 1, *value_end = line;
        while (value < value_end && (*value == ' ' || *value == '\t')) ++value;
        while (value_end > value && (value_end[-1] == ' ' || value_end[-1] == '\t')) --value_end;
        const size_t name_size = (size_t)(colon - p), value_size = (size_t)(value_end - value);
        if (header_name(p, name_size, "content-length")) {
            if (length || value_size != 3 || memcmp(value, "284", 3)) return -1;
            length = true;
        } else if (header_name(p, name_size, "content-type")) {
            if (type || !header_name(value, value_size, "application/octet-stream")) return -1;
            type = true;
        } else if (header_name(p, name_size, "transfer-encoding") ||
                   header_name(p, name_size, "content-encoding")) {
            return -1;
        }
    }
    if (!length || !type) return -1;
    *body = header_end + 2;
    const size_t available = (size_t)(end - *body);
    return available == REPLY_BYTES ? 1 : available > REPLY_BYTES ? -1 : 0;
}

#ifdef _WIN32
typedef SOCKET socket_t;
#define SOCKET_BAD INVALID_SOCKET
static void socket_close(socket_t fd) { closesocket(fd); }
static bool socket_pending(void)
{
    const int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS || error == WSAEINTR;
}
static bool socket_interrupted(void) { return WSAGetLastError() == WSAEINTR; }
static bool socket_nonblocking(socket_t fd)
{
    u_long on = 1;
    return ioctlsocket(fd, FIONBIO, &on) == 0;
}
static uint32_t now_ms(void) { return (uint32_t)GetTickCount64(); }
static uint32_t session_id(void)
{
    const uint32_t n = (uint32_t)GetTickCount64() ^ (GetCurrentProcessId() * 0x9e3779b9u);
    return n ? n : 1;
}
#else
typedef int socket_t;
#define SOCKET_BAD (-1)
static void socket_close(socket_t fd) { close(fd); }
static bool socket_pending(void)
{
    return errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR || errno == EAGAIN;
}
static bool socket_interrupted(void) { return errno == EINTR; }
static bool socket_nonblocking(socket_t fd)
{
    return fd < FD_SETSIZE && fcntl(fd, F_SETFL, O_NONBLOCK) == 0;
}
#ifdef ESP_PLATFORM
static uint32_t now_ms(void) { return (uint32_t)xTaskGetTickCount() * portTICK_PERIOD_MS; }
static uint32_t session_id(void)
{
    const uint32_t n = esp_random();
    return n ? n : 1;
}
#else
static uint32_t now_ms(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint32_t)t.tv_nsec / 1000000u);
}
static uint32_t session_id(void)
{
    const uint32_t n = now_ms() ^ ((uint32_t)getpid() * 0x9e3779b9u);
    return n ? n : 1;
}
#endif
#endif

static bool wait_socket(socket_t fd, bool writing, uint32_t started)
{
    for (;;) {
        const uint32_t elapsed = now_ms() - started;
        if (elapsed >= LW_V6_PROVIDER_LEASE_MS) return false;
        const uint32_t left = LW_V6_PROVIDER_LEASE_MS - elapsed;
        struct timeval time_left = {(long)(left / 1000), (long)((left % 1000) * 1000)};
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
#ifdef _WIN32
        fd_set errors;
        FD_ZERO(&errors);
        FD_SET(fd, &errors);
        const int result = select(0, writing ? NULL : &fds, writing ? &fds : NULL,
                                  &errors, &time_left);
        if (result > 0) return FD_ISSET(fd, &fds) && !FD_ISSET(fd, &errors);
#else
        const int result = select(fd + 1, writing ? NULL : &fds, writing ? &fds : NULL,
                                  NULL, &time_left);
        if (result > 0) return true;
#endif
        if (!result || !socket_interrupted()) return false;
    }
}

static int socket_send(socket_t fd, const void *p, int n)
{
#ifdef MSG_NOSIGNAL
    return (int)send(fd, p, n, MSG_NOSIGNAL);
#else
    return (int)send(fd, p, n, 0);
#endif
}

static bool send_all(socket_t fd, const void *bytes, size_t length, uint32_t start)
{
    const unsigned char *p = bytes;
    for (size_t offset = 0; offset < length;) {
        if (!wait_socket(fd, true, start)) return false;
        const int wrote = socket_send(fd, p + offset, (int)(length - offset));
        if (wrote > 0) offset += (size_t)wrote;
        else if (!wrote || !socket_pending()) return false;
    }
    return true;
}

static void exchange(worker_t *worker, const job_t *job, lw_v6_provider_reply_t *out)
{
    const uint32_t start = job->accepted_at, ip = provider.endpoint.address;
    default_reply(&job->request, out, LW_V6_PROVIDER_TRANSPORT);
    if (now_ms() - start >= LW_V6_PROVIDER_LEASE_MS) {
        out->status = LW_V6_PROVIDER_TIMEOUT;
        return;
    }
    if (!encode_request(worker->request, &job->request, provider.session)) return;
    const int header_size = snprintf(worker->header, sizeof(worker->header),
        "POST " BRIDGE_PATH " HTTP/1.1\r\nHost: %u.%u.%u.%u:%u\r\n"
        "Authorization: Bearer %s\r\nContent-Type: application/octet-stream\r\n"
        "Accept: application/octet-stream\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
        (unsigned)(ip >> 24u), (unsigned)(ip >> 16u & 255u), (unsigned)(ip >> 8u & 255u),
        (unsigned)(ip & 255u), (unsigned)provider.endpoint.port, provider.bearer,
        (unsigned)sizeof(worker->request));
    socket_t fd = SOCKET_BAD;
    if (header_size <= 0 || (size_t)header_size >= sizeof(worker->header)) goto done;
    fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd == SOCKET_BAD || !socket_nonblocking(fd)) goto done;
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
    int no_signals = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &no_signals, sizeof(no_signals))) goto done;
#endif
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(ip);
    address.sin_port = htons(provider.endpoint.port);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0 && !socket_pending())
        goto done;
    if (!wait_socket(fd, true, start)) goto done;
    int socket_error = 0;
#ifdef _WIN32
    int option_size = sizeof(socket_error);
#else
    socklen_t option_size = sizeof(socket_error);
#endif
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, (char *)&socket_error, &option_size) || socket_error)
        goto done;
    if (!send_all(fd, worker->header, (size_t)header_size, start) ||
        !send_all(fd, worker->request, sizeof(worker->request), start)) goto done;
    for (size_t used = 0; used < sizeof(worker->response);) {
        if (!wait_socket(fd, false, start)) break;
        const int n = (int)recv(fd, (char *)worker->response + used,
                                (int)(sizeof(worker->response) - used), 0);
        if (n < 0 && socket_pending()) continue;
        if (n <= 0) break;
        used += (size_t)n;
        const unsigned char *body = NULL;
        const int ready = http_body(worker->response, used, &body);
        if (ready < 0) { out->status = LW_V6_PROVIDER_INVALID; break; }
        if (ready > 0) {
            if (!decode_reply(body, &job->request, provider.session, out))
                out->status = LW_V6_PROVIDER_INVALID;
            break;
        }
    }
done:
    if (fd != SOCKET_BAD) socket_close(fd);
    wipe(worker->header, sizeof(worker->header));
    const uint32_t elapsed = now_ms() - start;
    if (elapsed >= LW_V6_PROVIDER_LEASE_MS) default_reply(&job->request, out, LW_V6_PROVIDER_TIMEOUT);
    out->elapsed_ms = elapsed;
}

#ifdef ESP_PLATFORM
static void run_worker(void *arg)
{
    worker_t *worker = arg;
    job_t job;
    for (;;) {
        if (xQueueReceive(worker->ask, &job, portMAX_DELAY) == pdTRUE) {
            lw_v6_provider_reply_t reply;
            exchange(worker, &job, &reply);
            (void)xQueueSend(worker->answer, &reply, 0);
        }
    }
}

static bool worker_init(worker_t *w)
{
    w->ask = xQueueCreate(1, sizeof(job_t));
    w->answer = xQueueCreate(1, sizeof(lw_v6_provider_reply_t));
    return w->ask && w->answer &&
           xTaskCreate(run_worker, "life_provider", 4096, w, tskIDLE_PRIORITY + 1, &w->thread) == pdPASS;
}

static void worker_release(worker_t *w)
{
    if (w->thread) vTaskDelete(w->thread);
    if (w->answer) vQueueDelete(w->answer);
    if (w->ask) vQueueDelete(w->ask);
}

static bool worker_offer(worker_t *w, const job_t *job)
{
    return xQueueSend(w->ask, job, 0) == pdTRUE;
}

static bool worker_take(worker_t *w, lw_v6_provider_reply_t *reply)
{
    return xQueueReceive(w->answer, reply, 0) == pdTRUE;
}
#else
#ifdef _WIN32
static void lock(worker_t *w) { EnterCriticalSection(&w->lock); }
static bool trylock(worker_t *w) { return TryEnterCriticalSection(&w->lock) != FALSE; }
static void unlock(worker_t *w) { LeaveCriticalSection(&w->lock); }
static void wait_ready(worker_t *w) { (void)SleepConditionVariableCS(&w->ready, &w->lock, INFINITE); }
static void signal_ready(worker_t *w) { WakeConditionVariable(&w->ready); }
#define WORKER_RETURN DWORD WINAPI
#define WORKER_DONE 0
#else
static void lock(worker_t *w) { (void)pthread_mutex_lock(&w->lock); }
static bool trylock(worker_t *w) { return pthread_mutex_trylock(&w->lock) == 0; }
static void unlock(worker_t *w) { (void)pthread_mutex_unlock(&w->lock); }
static void wait_ready(worker_t *w) { (void)pthread_cond_wait(&w->ready, &w->lock); }
static void signal_ready(worker_t *w) { (void)pthread_cond_signal(&w->ready); }
#define WORKER_RETURN void *
#define WORKER_DONE NULL
#endif

static WORKER_RETURN run_worker(void *arg)
{
    worker_t *w = arg;
    lock(w);
    for (;;) {
        while (!w->waiting && !w->stop) wait_ready(w);
        if (w->stop) break;
        const job_t job = w->job;
        w->waiting = false;
        unlock(w);
        lw_v6_provider_reply_t reply;
        exchange(w, &job, &reply);
        lock(w);
        w->reply = reply;
        w->answered = true;
    }
    unlock(w);
    return WORKER_DONE;
}

static bool worker_init(worker_t *w)
{
#ifdef _WIN32
    InitializeCriticalSection(&w->lock);
    InitializeConditionVariable(&w->ready);
    w->thread = CreateThread(NULL, 0, run_worker, w, 0, NULL);
    if (w->thread) return true;
    DeleteCriticalSection(&w->lock);
#else
    if (pthread_mutex_init(&w->lock, NULL)) return false;
    if (!pthread_cond_init(&w->ready, NULL)) {
        if (!pthread_create(&w->thread, NULL, run_worker, w)) return true;
        (void)pthread_cond_destroy(&w->ready);
    }
    (void)pthread_mutex_destroy(&w->lock);
#endif
    return false;
}

static void worker_release(worker_t *w)
{
    lock(w);
    w->stop = true;
    signal_ready(w);
    unlock(w);
#ifdef _WIN32
    (void)WaitForSingleObject(w->thread, INFINITE);
    CloseHandle(w->thread);
    DeleteCriticalSection(&w->lock);
#else
    (void)pthread_join(w->thread, NULL);
    (void)pthread_cond_destroy(&w->ready);
    (void)pthread_mutex_destroy(&w->lock);
#endif
}

static bool worker_offer(worker_t *w, const job_t *job)
{
    if (!trylock(w)) return false;
    w->job = *job;
    w->waiting = true;
    signal_ready(w);
    unlock(w);
    return true;
}

static bool worker_take(worker_t *w, lw_v6_provider_reply_t *reply)
{
    if (!trylock(w)) return false;
    const bool ready = w->answered;
    if (ready) {
        *reply = w->reply;
        w->answered = false;
    }
    unlock(w);
    return ready;
}
#endif

bool lw_v6_provider_start(const char *url, const char *bearer)
{
    if (provider.enabled) return true;
    if (!parse_endpoint(url, &provider.endpoint) || !valid_bearer(bearer)) return false;
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data)) return false;
#endif
    memcpy(provider.bearer, bearer, strlen(bearer) + 1);
    provider.session = session_id();
    for (unsigned i = 0; i < LW_V6_PROVIDER_ACTORS; ++i) {
        worker_t *w = calloc(1, sizeof(*w));
        if (w && worker_init(w)) {
            provider.worker[i] = w;
            continue;
        }
#ifdef ESP_PLATFORM
        if (w) worker_release(w);
#endif
        free(w);
        for (unsigned j = 0; j < i; ++j) {
            worker_release(provider.worker[j]);
            free(provider.worker[j]);
            provider.worker[j] = NULL;
        }
#ifdef _WIN32
        WSACleanup();
#endif
        wipe(provider.bearer, sizeof(provider.bearer));
        return false;
    }
    provider.enabled = true;
    return true;
}

static char *line_split(char **cursor)
{
    char *first = *cursor;
    if (!first || !*first) return NULL;
    char *end = strchr(first, '\n');
    if (end) {
        *cursor = end + 1;
        if (end > first && end[-1] == '\r') --end;
        *end = 0;
    } else {
        *cursor = NULL;
    }
    return first;
}

bool lw_v6_provider_start_configured(const char *root)
{
    if (provider.enabled) return true;
#ifndef ESP_PLATFORM
    const char *url = getenv("LW_V6_PROVIDER_URL");
    const char *bearer = getenv("LW_V6_BRIDGE_TOKEN");
    if (url && *url) return lw_v6_provider_start(url, bearer);
#endif
    if (!root || !*root) return false;
    char path[256];
    const int path_size = snprintf(path, sizeof(path), "%s/device/life-provider.cfg", root);
    if (path_size <= 0 || (size_t)path_size >= sizeof(path)) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    char buf[CONFIG_MAX + 1];
    const size_t size = fread(buf, 1, sizeof(buf), file);
    const bool complete = !ferror(file) && feof(file);
    (void)fclose(file);
    bool ok = false;
    if (complete && size && size < sizeof(buf) && !memchr(buf, 0, size)) {
        buf[size] = 0;
        char *cursor = buf;
        char *version = line_split(&cursor);
        char *endpoint = line_split(&cursor);
        char *token = line_split(&cursor);
        if (version && !strcmp(version, "LW6P1") && endpoint && token && (!cursor || !*cursor))
            ok = lw_v6_provider_start(endpoint, token);
    }
    wipe(buf, sizeof(buf));
    return ok;
}

bool lw_v6_provider_enabled(void) { return provider.enabled; }

static void count_up(uint32_t *n)
{
    if (*n != UINT32_MAX) ++*n;
}

bool lw_v6_provider_submit(const lw_v6_provider_request_t *q)
{
    size_t slug_size;
    if (!provider.enabled || !request_valid(q, &slug_size)) return false;
    const job_t job = {*q, now_ms()};
    if (provider.occupied[q->actor] || !worker_offer(provider.worker[q->actor], &job)) {
        count_up(&provider.stats[q->actor].busy);
        return false;
    }
    provider.occupied[q->actor] = true;
    count_up(&provider.stats[q->actor].submitted);
    return true;
}

bool lw_v6_provider_poll(lw_v6_provider_reply_t *out)
{
    if (!provider.enabled || !out) return false;
    for (unsigned i = 0; i < LW_V6_PROVIDER_ACTORS; ++i) {
        const unsigned actor = (provider.poll_turn + i) % LW_V6_PROVIDER_ACTORS;
        if (!provider.occupied[actor] || !worker_take(provider.worker[actor], out)) continue;
        provider.poll_turn = (actor + 1) % LW_V6_PROVIDER_ACTORS;
        provider.occupied[actor] = false;
        lw_v6_provider_actor_stats_t *stats = &provider.stats[actor];
        count_up(&stats->status[out->status]);
        if (out->usage_flags & LW_V6_PROVIDER_ATTEMPTED) {
            count_up(&stats->upstream_attempts);
            if (!(out->usage_flags & LW_V6_PROVIDER_USAGE_REPORTED))
                count_up(&stats->attempts_without_usage);
        }
        stats->prompt_tokens += out->prompt_tokens;
        stats->completion_tokens += out->completion_tokens;
        stats->cached_tokens += out->cached_tokens;
        return true;
    }
    return false;
}

void lw_v6_provider_stats(unsigned actor, lw_v6_provider_actor_stats_t *out)
{
    if (!out) return;
    if (actor < LW_V6_PROVIDER_ACTORS) *out = provider.stats[actor];
    else memset(out, 0, sizeof(*out));
}

const char *lw_v6_provider_status_name(unsigned status)
{
    static const char *const names[] = {
        "offline", "local", "deepseek", "throttled", "budget", "busy", "upstream",
        "invalid", "timeout", "transport"
    };
    _Static_assert(sizeof(names) / sizeof(names[0]) == LW_V6_PROVIDER_STATUS_COUNT, "status table");
    return status < LW_V6_PROVIDER_STATUS_COUNT ? names[status] : "unknown";
}
