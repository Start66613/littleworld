/* Little World private-LAN resident link codec. SPDX-License-Identifier: MIT */
#define LW_RESIDENT_LINK_TEST 1
#include "../../firmware/components/lw_ui/src/lw_v52_resident_link.c"
#include <assert.h>

#define MOVE "{\"v\":1,\"id\":11,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"model\"}"
#define DIALOGUE "{\"v\":1,\"id\":904,\"actor\":1,\"kind\":\"dialogue\",\"choice\":null,\"line\":\""
#define END "\",\"source\":\"offline\"}"
static const lw_resident_link_request_t move = {
    .id=11, .options=5, .kind=LW_RESIDENT_LINK_ACTION, .weather=LW_RESIDENT_LINK_CLEAR,
};
static const lw_resident_link_request_t dialogue = {
    .id=904, .role=1, .kind=LW_RESIDENT_LINK_DIALOGUE, .weather=LW_RESIDENT_LINK_SNOW,
    .event=LW_RESIDENT_LINK_EVENT_READ_AND_RETURN,
};
static bool dec(const char *s, const lw_resident_link_request_t *q, lw_resident_link_reply_t *r)
{
    return decode_reply(s, strlen(s), q, r);
}
int main(void)
{
    endpoint_t ep;
    assert(parse_endpoint("http://192.168.1.50:8783", &ep));
    assert(ep.ip[3] == 50 && ep.port == 8783);
    assert(parse_endpoint("http://10.0.0.1:65535", &ep));
    assert(parse_endpoint("http://172.31.4.6:1024", &ep));
    const char *bad_endpoint[] = {
        "", "https://10.0.0.1:8783", "http://localhost:8783", "http://192.168.1.10:8783/",
        "http://10.0.0.01:8783", "http://172.32.0.1:8783", "http://192.168.1.256:8783",
        "http://10.0.0.255:8783", "http://10.0.0.2:443", "http://1.1.1.1:8783",
        "http://127.0.0.1:8783", "http://169.254.169.254:8783", "http://", "http://10"};
    for (size_t i = 0; i < sizeof(bad_endpoint) / sizeof(*bad_endpoint); ++i)
        assert(!parse_endpoint(bad_endpoint[i], &ep));
    assert(token_valid("K_k-aBcdefgHijk12_34567890123456"));
    assert(!token_valid("too-short"));
    assert(!token_valid("aaaaaaaaaaaaaa-bbbbbbbbbbbbbbbbbbbbbbb\r\nx"));
    char file[CONFIG_CAP] = "LWAI1\r\nhttp://10.1.3.4:8783\r\nK_k-aBcdefgHijk12_34567890123456\r\n";
    char *url, *bearer;
    assert(config_lines(file, &url, &bearer) && parse_endpoint(url, &ep) && token_valid(bearer));
    char extra[] = "LWAI1\nhttp://10.1.3.4:8783\npass\nextra";
    assert(!config_lines(extra, &url, &bearer));

    char buf[REQUEST_CAP];
    assert(encode_request(buf, &move));
    assert(strcmp(buf, "{\"v\":1,\"id\":11,\"actor\":0,\"kind\":\"move\",\"scene\":\"room\","
                       "\"weather\":\"clear\",\"choices\":[0,2],\"event\":\"none\"}") == 0);
    assert(encode_request(buf, &dialogue));
    assert(strstr(buf, "\"weather\":\"snow\",\"choices\":[],\"event\":\"read_and_return\""));
    lw_resident_link_request_t invalid = dialogue;
    invalid.scene = 1;
    assert(!encode_request(buf, &invalid));
    invalid = move;
    invalid.options = 16;
    assert(!request_valid(&invalid));

    lw_resident_link_reply_t reply;
    assert(dec(MOVE, &move, &reply));
    assert(reply.id == 11 && reply.choice == 2 && reply.source == LW_RESIDENT_LINK_MODEL && !reply.line[0]);
    assert(dec(DIALOGUE "\\u4e66\\u770b\\u5b8c\\u4e86\\ud83d\\udcd6" END, &dialogue, &reply));
    assert(reply.id == 904 && reply.kind == LW_RESIDENT_LINK_DIALOGUE && reply.role == 1 &&
           reply.choice == UINT8_MAX && reply.source == LW_RESIDENT_LINK_OFFLINE &&
           strcmp(reply.line, "\xe4\xb9\xa6\xe7\x9c\x8b\xe5\xae\x8c\xe4\xba\x86\xf0\x9f\x93\x96") == 0);
    assert(dec(DIALOGUE "\xe4\xb9\xa6" END, &dialogue, &reply));
    const char *bad_dialogue[] = {
        DIALOGUE "" END, DIALOGUE " " END, DIALOGUE "\xc0\x80" END, DIALOGUE "\xe0\x80\x80" END,
        DIALOGUE "\xff" END, DIALOGUE "\\ud83d!" END, DIALOGUE "\\udc00" END,
        DIALOGUE "\\u0000" END, DIALOGUE "\\u202e" END, DIALOGUE "\\n" END,
        DIALOGUE "1234567890123456789012345678901234567890123456789" END};
    for (size_t i = 0; i < sizeof(bad_dialogue) / sizeof(*bad_dialogue); ++i)
        assert(!dec(bad_dialogue[i], &dialogue, &reply));
    const char *bad_move[] = {
        "{\"v\":1,\"id\":12,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"model\"}",
        "{\"v\":1,\"id\":11,\"actor\":1,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"model\"}",
        "{\"v\":1,\"id\":11,\"actor\":0,\"kind\":\"move\",\"choice\":1,\"line\":\"\",\"source\":\"model\"}",
        "{\"v\":1,\"id\":11,\"id\":11,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"model\"}",
        "{\"v\":1,\"id\":4294967307,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"model\"}",
        "{\"v\":1,\"id\":11,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"\",\"source\":\"maybe\"}",
        "{\"v\":1,\"id\":11,\"actor\":0,\"kind\":\"move\",\"choice\":2,\"line\":\"extra\",\"source\":\"model\"}",
        MOVE "{}", MOVE "\xf0"};
    for (size_t i = 0; i < sizeof(bad_move) / sizeof(*bad_move); ++i)
        assert(!dec(bad_move[i], &move, &reply));
    for (size_t i = 0; i < strlen(MOVE); ++i)
        assert(!decode_reply(MOVE, i, &move, &reply));

    const char *body;
    size_t size;
    char message[RESPONSE_CAP];
    const int n = snprintf(message, sizeof(message), "HTTP/1.0 200 OK\r\n"
        "Content-Type: application/json\r\nContent-Length: %u\r\n\r\n%s",
        (unsigned)strlen(MOVE), MOVE);
    assert(n > 0 && n < (int)sizeof(message));
    for (size_t i = 0; i < (size_t)n; ++i) assert(!envelope(message, i, &body, &size));
    assert(envelope(message, (size_t)n, &body, &size) == 1 && decode_reply(body, size, &move, &reply));
    assert(envelope(message, (size_t)n + 1, &body, &size) < 0);
    const char *bad_http[] = {
        "HTTP/1.1 302 Found\r\nContent-Length: 4\r\n\r\nbad!",
        "HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 4\r\n\r\nx",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nx",
        "HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 1\r\n\r\nx",
        "HTTP/1.1 200 OK\r\nContent-Length: 98888888888888888888\r\n\r\nx",
        "HTTP/1.1 200 OK\r\n\r\nx"};
    for (size_t i = 0; i < sizeof(bad_http) / sizeof(*bad_http); ++i)
        assert(envelope(bad_http[i], strlen(bad_http[i]), &body, &size) == -1);
    assert(!lw_resident_link_enabled() &&
           !lw_resident_link_start("http://10.1.1.5:8783","K_k-aBcdefgHijk12_34567890123456") &&
           !lw_resident_link_submit(&move) && !lw_resident_link_poll(&reply));
    puts("resident wire checks passed");
}
