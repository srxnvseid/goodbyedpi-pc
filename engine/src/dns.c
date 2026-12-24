#include "dns.h"
#include "dnsfb.h"
#include "loop.h"
#include "plat.h"
#include "relay.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wepoll.h"

#define LOOKUPS_MAX   256
#define QUERY_MAX     1232
#define REPLY_MAX     4096
#define LOOKUP_TTL_MS 5000ULL
#define TYPE_AAAA     28

struct query {
    struct query *next;
    struct dns_client who;
    size_t len;
    uint8_t msg[QUERY_MAX];
};

struct lookup {
    struct ev_node ev4;
    struct ev_node ev6;
    bool used;
    bool local;       /* only the network's own server is asked */
    uint8_t tier;     /* next fallback tier to ask */
    uint64_t tier_ms; /* when the previous one was asked */
    uint64_t sent_ms;
    union addr primary;
    size_t question_end;
    struct query *q;
};

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static struct query *g_queue_head = NULL;
static struct query **g_queue_tail = &g_queue_head;
static int g_queued = 0;
static struct engine_dns g_dns = {
    .ipv6 = true,
    .dns4 = GDPI_DNS4, .dns4_port = GDPI_DNS_PORT,
    .dns6 = GDPI_DNS6, .dns6_port = GDPI_DNS_PORT
};
static char g_suffixes[512];
static dns_reply_fn g_reply = NULL;
static struct lookup g_lookups[LOOKUPS_MAX];

void dns_set_reply(dns_reply_fn fn) {
    g_reply = fn;
}

static bool parse_ip(const char *ip, int port, union addr *out) {
    memset(out, 0, sizeof(*out));
    if (inet_pton(AF_INET, ip, &out->in.sin_addr) == 1) {
        out->in.sin_family = AF_INET;
        out->in.sin_port = htons((uint16_t)port);
        return true;
    }
    if (inet_pton(AF_INET6, ip, &out->in6.sin6_addr) == 1) {
        out->in6.sin6_family = AF_INET6;
        out->in6.sin6_port = htons((uint16_t)port);
        return true;
    }
    return false;
}

void dns_set_upstream(const struct engine_dns *d) {
    struct engine_dns n = *d;
    union addr a;
    if (!parse_ip(n.dns4, n.dns4_port, &a) || a.sa.sa_family != AF_INET || n.dns4_port < 1 ||
        n.dns4_port > 65535) {
        strcpy(n.dns4, GDPI_DNS4);
        n.dns4_port = GDPI_DNS_PORT;
    }
    if (!parse_ip(n.dns6, n.dns6_port, &a) || a.sa.sa_family != AF_INET6 || n.dns6_port < 1 ||
        n.dns6_port > 65535) {
        strcpy(n.dns6, GDPI_DNS6);
        n.dns6_port = GDPI_DNS_PORT;
    }
    if (n.enc_port < 0 || n.enc_port > 65535) {
        n.enc_port = 0;
    }
    pthread_mutex_lock(&g_mu);
    g_dns = n;
    pthread_mutex_unlock(&g_mu);
    dnsfb_reset();
    if (n.enc_port > 0) {
        dnsfb_set_chosen(n.dns4, n.dns4_port, n.dns6, n.dns6_port);
    } else {
        dnsfb_set_chosen(NULL, 0, NULL, 0);
    }
}

void dns_set_local(const char *suffixes) {
    pthread_mutex_lock(&g_mu);
    snprintf(g_suffixes, sizeof(g_suffixes), "%s", suffixes ? suffixes : "");
    _strlwr(g_suffixes);
    pthread_mutex_unlock(&g_mu);
}

static bool ends_with_label(const char *name, const char *suffix, size_t n) {
    size_t len = strlen(name);
    if (n == 0 || len < n || memcmp(name + len - n, suffix, n) != 0) {
        return false;
    }
    return len == n || name[len - n - 1] == '.';
}

bool dns_is_local_name(const char *name) {
    static const char *const known[] = {
        "local", "lan", "home", "internal", "intranet", "corp", "localdomain", "localhost",
        "home.arpa", "10.in-addr.arpa", "168.192.in-addr.arpa", "254.169.in-addr.arpa",
        "d.f.ip6.arpa", "8.e.f.ip6.arpa"
    };
    if (!strchr(name, '.')) {
        return true;
    }
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (ends_with_label(name, known[i], strlen(known[i]))) {
            return true;
        }
    }
    bool found = false;
    pthread_mutex_lock(&g_mu);
    for (const char *p = g_suffixes; *p && !found;) {
        size_t n = strcspn(p, ", ");
        found = ends_with_label(name, p, n);
        p += n;
        p += strspn(p, ", ");
    }
    pthread_mutex_unlock(&g_mu);
    return found;
}

int dns_question(const uint8_t *msg, size_t len, char *name, size_t cap, size_t *end) {
    size_t p = 12;
    size_t n = 0;
    if (len < 17 || msg[4] != 0 || msg[5] != 1 || cap < 256) {
        return -1;
    }
    for (;;) {
        if (p >= len) {
            return -1;
        }
        size_t l = msg[p++];
        if (l == 0) {
            break;
        }
        if (l > 63 || p + l > len || n + l + 1 >= 256) {
            return -1;
        }
        if (n > 0) {
            name[n++] = '.';
        }
        for (size_t i = 0; i < l; i++) {
            uint8_t ch = msg[p + i];
            name[n++] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : (ch ? ch : '?'));
        }
        p += l;
    }
    name[n] = '\0';
    if (p + 4 > len) {
        return -1;
    }
    *end = p + 4;
    return (msg[p] << 8) | msg[p + 1];
}

void dns_submit(const struct dns_client *who, const uint8_t *msg, size_t len) {
    if (len < 12 || len > QUERY_MAX) {
        return;
    }
    struct query *q = malloc(sizeof(*q));
    if (!q) {
        return;
    }
    q->next = NULL;
    q->who = *who;
    q->len = len;
    memcpy(q->msg, msg, len);
    pthread_mutex_lock(&g_mu);
    bool full = g_queued >= 1024;
    if (!full) {
        *g_queue_tail = q;
        g_queue_tail = &q->next;
        g_queued++;
    }
    pthread_mutex_unlock(&g_mu);
    if (full) {
        free(q);
        return;
    }
    loop_wake();
}

void dns_tcp_target(const union addr *requested, union addr *out) {
    pthread_mutex_lock(&g_mu);
    struct engine_dns d = g_dns;
    pthread_mutex_unlock(&g_mu);
    if (dnsfb_primary_suspect()) {
        union addr fb[DNSFB_MAX_TARGETS];
        for (int t = 0; t < DNSFB_SYSTEM; t++) {
            if (dnsfb_targets(AF_INET, (enum dnsfb_tier)t, fb, DNSFB_MAX_TARGETS) > 0) {
                *out = fb[0];
                return;
            }
        }
    }
    if (!(d.enc_port > 0 ? parse_ip("127.0.0.1", d.enc_port, out)
                         : parse_ip(d.dns4, d.dns4_port, out))) {
        *out = *requested;
    }
}

static void close_ev(struct ev_node *ev) {
    if (ev->fd >= 0) {
        int fd = ev->fd;
        ev->fd = -1;
        loop_del_fd(fd);
        sock_close(fd);
    }
}

static void end_lookup(struct lookup *l) {
    if (l->used) {
        close_ev(&l->ev4);
        close_ev(&l->ev6);
        free(l->q);
        l->q = NULL;
        l->used = false;
    }
}

static void on_reply(struct lookup *l, struct ev_node *ev) {
    uint8_t buf[REPLY_MAX];
    while (l->used && ev->fd >= 0) {
        union addr from;
        int n = sock_recvfrom(ev->fd, buf, sizeof(buf), &from);
        if (n < 0) {
            return;
        }
        const struct query *q = l->q;
        size_t end = l->question_end;
        /* Same id and same question: a stray packet must not answer a lookup. */
        if ((size_t)n < end || buf[0] != q->msg[0] || buf[1] != q->msg[1] ||
            !(buf[2] & 0x80) || _memicmp(buf + 12, q->msg + 12, end - 12) != 0) {
            continue;
        }
        if (!l->local && addr_equal(&from, &l->primary)) {
            dnsfb_primary_reply();
        }
        if (g_reply) {
            g_reply(&q->who, buf, (size_t)n);
        }
        end_lookup(l);
    }
}

static void on_reply4(struct ev_node *node, uint32_t events) {
    (void)events;
    on_reply((struct lookup *)((char *)node - offsetof(struct lookup, ev4)), node);
}

static void on_reply6(struct ev_node *node, uint32_t events) {
    (void)events;
    on_reply((struct lookup *)((char *)node - offsetof(struct lookup, ev6)), node);
}

static void ask(struct lookup *l, const union addr *server) {
    bool v6 = server->sa.sa_family == AF_INET6;
    struct ev_node *ev = v6 ? &l->ev6 : &l->ev4;
    if (ev->fd < 0) {
        ev->fd = sock_open_own(server->sa.sa_family, SOCK_DGRAM);
        ev->on_event = v6 ? on_reply6 : on_reply4;
        if (ev->fd < 0 || loop_add_fd(ev, EPOLLIN) < 0) {
            close_ev(ev);
            return;
        }
    }
    sock_sendto(ev->fd, l->q->msg, l->q->len, server);
}

/* Send a pending query to the next fallback tier that has any server. */
static void next_tier(struct lookup *l, uint64_t now) {
    if (l->tier == 0) {
        relay_count(RS_DNS_FALLBACK);
    }
    int n = 0;
    while (n == 0 && l->tier < DNSFB_TIERS) {
        static const int families[] = {AF_INET, AF_INET6};
        for (int f = 0; f < 2; f++) {
            if (f == 1 && l->q->who.from.sa.sa_family != AF_INET6 && n > 0) {
                break; /* IPv4 servers are enough unless there are none */
            }
            union addr fb[DNSFB_MAX_TARGETS];
            int k = dnsfb_targets(families[f], (enum dnsfb_tier)l->tier, fb, DNSFB_MAX_TARGETS);
            for (int i = 0; i < k; i++) {
                ask(l, &fb[i]);
            }
            n += k;
        }
        l->tier++;
    }
    l->tier_ms = now;
}

/* "This name has no IPv6 address", for people who switched IPv6 off. */
static void answer_empty(const struct query *q, size_t question_end) {
    uint8_t out[QUERY_MAX];
    memcpy(out, q->msg, question_end);
    out[2] = (uint8_t)(0x80 | (q->msg[2] & 0x79));
    out[3] = 0x80;
    memset(out + 6, 0, 6);
    if (g_reply) {
        g_reply(&q->who, out, question_end);
    }
}

static struct lookup *slot_for(const struct query *q) {
    struct lookup *free_slot = NULL;
    for (int i = 0; i < LOOKUPS_MAX; i++) {
        struct lookup *l = &g_lookups[i];
        if (!l->used) {
            free_slot = free_slot ? free_slot : l;
        } else if (l->q->msg[0] == q->msg[0] && l->q->msg[1] == q->msg[1] &&
                   addr_equal(&l->q->who.from, &q->who.from)) {
            return NULL; /* Windows asks again when it gets impatient; we are on it */
        }
    }
    return free_slot;
}

static void begin(struct query *q) {
    char name[256];
    size_t end = 0;
    int type = dns_question(q->msg, q->len, name, sizeof(name), &end);
    if (type < 0) {
        free(q);
        return;
    }
    pthread_mutex_lock(&g_mu);
    struct engine_dns d = g_dns;
    pthread_mutex_unlock(&g_mu);
    bool local = dns_is_local_name(name);
    if (type == TYPE_AAAA && !d.ipv6 && !local) {
        answer_empty(q, end);
        free(q);
        return;
    }
    struct lookup *l = slot_for(q);
    if (!l) {
        free(q);
        return;
    }
    uint64_t now = plat_now_ms();
    memset(l, 0, sizeof(*l));
    l->ev4.fd = -1;
    l->ev6.fd = -1;
    l->used = true;
    l->local = local;
    l->q = q;
    l->question_end = end;
    l->sent_ms = now;
    relay_count(RS_DNS);
    if (local) {
        l->primary = q->who.to;
    } else if (d.enc_port > 0) {
        parse_ip("127.0.0.1", d.enc_port, &l->primary);
    } else {
        parse_ip(d.dns4, d.dns4_port, &l->primary);
    }
    ask(l, &l->primary);
    if (!local && dnsfb_primary_suspect()) {
        /* Upstream is known to be unreachable: do not make every lookup wait. */
        next_tier(l, now);
    }
}

void dns_drain(void) {
    pthread_mutex_lock(&g_mu);
    struct query *q = g_queue_head;
    g_queue_head = NULL;
    g_queue_tail = &g_queue_head;
    g_queued = 0;
    pthread_mutex_unlock(&g_mu);
    while (q) {
        struct query *next = q->next;
        begin(q);
        q = next;
    }
}

void dns_tick(uint64_t now) {
    dns_drain(); /* in case a wake-up packet was lost */
    for (int i = 0; i < LOOKUPS_MAX; i++) {
        struct lookup *l = &g_lookups[i];
        if (!l->used) {
            continue;
        }
        uint64_t age = now - l->sent_ms;
        if (age > LOOKUP_TTL_MS) {
            end_lookup(l);
        } else if (l->local) {
            continue;
        } else if (l->tier == 0 && age >= dnsfb_timeout_ms()) {
            dnsfb_primary_timeout();
            next_tier(l, now);
        } else if (l->tier > 0 && l->tier < DNSFB_TIERS && now - l->tier_ms >= DNSFB_TIER_DELAY_MS) {
            next_tier(l, now);
        }
    }
}

void dns_close_all(void) {
    for (int i = 0; i < LOOKUPS_MAX; i++) {
        end_lookup(&g_lookups[i]);
    }
    pthread_mutex_lock(&g_mu);
    struct query *q = g_queue_head;
    g_queue_head = NULL;
    g_queue_tail = &g_queue_head;
    g_queued = 0;
    pthread_mutex_unlock(&g_mu);
    while (q) {
        struct query *next = q->next;
        free(q);
        q = next;
    }
}
