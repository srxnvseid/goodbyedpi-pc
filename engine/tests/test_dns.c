#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "dns.h"
#include "loop.h"
#include "plat.h"
#include "relay.h"

static size_t make_query(uint8_t *q, const char *host, int type) {
    size_t n = 12;
    memset(q, 0, 12);
    q[0] = 0x12;
    q[1] = 0x34;
    q[2] = 1;
    q[5] = 1;
    while (*host) {
        size_t l = strcspn(host, ".");
        q[n++] = (uint8_t)l;
        memcpy(q + n, host, l);
        n += l;
        host += l + (host[l] ? 1 : 0);
    }
    q[n++] = 0;
    q[n++] = 0;
    q[n++] = (uint8_t)type;
    q[n++] = 0;
    q[n++] = 1;
    return n;
}

static void questions(void) {
    uint8_t q[512];
    char name[256];
    size_t end = 0;
    size_t n = make_query(q, "WWW.Example.com", 28);
    assert(dns_question(q, n, name, sizeof(name), &end) == 28);
    assert(strcmp(name, "www.example.com") == 0 && end == n);
    for (size_t k = 0; k < n; k++) {
        assert(dns_question(q, k, name, sizeof(name), &end) == -1);
    }
    q[12] = 0xc0; /* a compressed name is not valid in a question */
    assert(dns_question(q, n, name, sizeof(name), &end) == -1);
}

static void local_names(void) {
    dns_set_local("box,Office.Example.com");
    assert(dns_is_local_name("printer"));
    assert(dns_is_local_name("nas.local"));
    assert(dns_is_local_name("pc.box"));
    assert(dns_is_local_name("files.office.example.com"));
    assert(dns_is_local_name("1.1.168.192.in-addr.arpa"));
    assert(!dns_is_local_name("example.com"));
    assert(!dns_is_local_name("dropbox.com"));
    assert(!dns_is_local_name("www.youtube.com"));
    assert(!dns_is_local_name("notlocal.org"));
    dns_set_local("");
    assert(!dns_is_local_name("files.office.example.com"));
}

static volatile LONG g_answers = 0;
static uint8_t g_last[512];

static void on_answer(const struct dns_client *to, const uint8_t *msg, size_t len) {
    (void)to;
    assert(len <= sizeof(g_last));
    memcpy(g_last, msg, len);
    InterlockedIncrement(&g_answers);
}

static void wait_answers(LONG n, int ms) {
    for (int i = 0; i < ms / 10 && g_answers < n; i++) {
        Sleep(10);
    }
}

/* A stand-in for the app's encrypted DNS proxy. */
static void lookups(void) {
    assert(plat_sockets_init());
    int fd = sock_open(AF_INET, SOCK_DGRAM);
    union addr a;
    memset(&a, 0, sizeof(a));
    a.in.sin_family = AF_INET;
    a.in.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int alen = sizeof(a);
    assert(bind((SOCKET)fd, &a.sa, sizeof(a.in)) == 0);
    getsockname((SOCKET)fd, &a.sa, &alen);
    u_long off = 0;
    ioctlsocket((SOCKET)fd, FIONBIO, &off);
    DWORD wait = 3000;
    setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&wait, sizeof(wait));

    struct engine_dns d = {.ipv6 = false, .enc_port = addr_port(&a)};
    dns_set_upstream(&d);
    dns_set_reply(on_answer);
    assert(loop_start());

    struct dns_client who;
    memset(&who, 0, sizeof(who));
    inet_pton(AF_INET, "192.0.2.10", &who.from.in.sin_addr);
    who.from.in.sin_family = AF_INET;
    who.from.in.sin_port = htons(50000);
    who.to = who.from;
    who.to.in.sin_port = htons(53);

    uint8_t q[512];
    size_t n = make_query(q, "www.example.com", 1);
    dns_submit(&who, q, n);
    dns_submit(&who, q, n); /* the same question again is asked once */
    uint8_t buf[512];
    union addr from;
    int got = sock_recvfrom(fd, buf, sizeof(buf), &from);
    assert(got == (int)n && memcmp(buf, q, n) == 0);
    assert(addr_port(&from) >= OWN_PORT_FIRST && addr_port(&from) <= OWN_PORT_LAST);

    buf[1] ^= 1; /* a stranger's answer with the wrong id */
    buf[2] |= 0x80;
    sock_sendto(fd, buf, n, &from);
    Sleep(100);
    assert(g_answers == 0);
    buf[1] ^= 1;
    sock_sendto(fd, buf, n, &from);
    wait_answers(1, 2000);
    assert(g_answers == 1 && g_last[1] == 0x34);

    /* IPv6 is off: "no such address" at once, nobody is asked. */
    n = make_query(q, "www.example.com", 28);
    dns_submit(&who, q, n);
    wait_answers(2, 2000);
    assert(g_answers == 2 && (g_last[2] & 0x80) && g_last[7] == 0 && (g_last[3] & 0x0f) == 0);

    int st[RS_COUNT];
    relay_stats(st);
    assert(st[RS_DNS] == 1);
    loop_stop();
    sock_close(fd);
}

int main(void) {
    questions();
    local_names();
    lookups();
    puts("dns ok");
    return 0;
}
