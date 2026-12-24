#include "relay.h"
#include "desync.h"
#include "divert.h"
#include "dns.h"
#include "guard.h"
#include "loop.h"
#include "plat.h"
#include "rnd.h"
#include "shape.h"
#include "tls.h"

#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "wepoll.h"

#define RELAY_BUF_SIZE       65536
#define HANDSHAKE_TIMEOUT_MS 15000ULL
#define CONNECT_TIMEOUT_MS   15000ULL
#define HELLO_WAIT_MS        300ULL
/* Computers keep quiet connections open for long (chat, push messages); dead
 * ones are found by keep-alive packets. */
#define TCP_IDLE_TIMEOUT_MS  7200000ULL

/* Fake-guard probe of one TLS connection that used the decoy. */
enum fake_probe {
    PROBE_NONE = 0,
    PROBE_WAIT_SERVER,  /* decoy sent, waiting for the server's first bytes */
    PROBE_WAIT_CLIENT   /* server answered, waiting for the client's next flight */
};

/*
 * SOCKS method numbers 0x80-0x9f (private use, RFC 1928) in the greeting select
 * the bypass methods for that one connection.
 */
#define TRY_BASE      0x80
#define TRY_FAKE      0x01
#define TRY_DISORDER  0x02
#define TRY_TLSREC    0x04
#define TRY_HOSTSPLIT 0x08
#define TRY_VARY      0x10

enum conn_state {
    ST_GREET = 0,
    ST_REQ,
    ST_CONNECTING,
    ST_RELAY
};

struct tcp_conn;

struct tcp_conn {
    struct tcp_conn *prev;
    struct tcp_conn *next;

    enum conn_state state;
    /* Turned to us by WinDivert: nobody waits for SOCKS replies. */
    bool redirected;
    union addr peer;
    union addr local;
    bool closed;
    bool client_eof;
    bool remote_eof;
    bool desync_done;
    uint64_t hold_ms; /* waiting for the rest of the hello since then */
    /* The app's own test handshake: try exactly these methods (TRY_* bits) and
     * leave the decoy guard and the shape memory alone. */
    bool trial;
    uint8_t trial_bits;
    uint8_t fake_probe;
    bool shape_wait;    /* hello sent, server has not answered yet */
    bool shape_classic; /* it was sent in v0.1's shape */
    uint64_t hello_ms;
    /* The hello as the app sent it, kept until the server answers, so a refused
     * one can be sent again on a new connection without the app noticing. */
    uint8_t *hello;
    size_t hello_len;
    bool retried;
    union addr remote_addr;
    int remote_family;
    uint64_t last_active_ms;

    struct ev_node client_ev;
    struct ev_node remote_ev;

    uint8_t c2s[RELAY_BUF_SIZE];
    size_t c2s_off;
    size_t c2s_len;

    uint8_t s2c[RELAY_BUF_SIZE];
    size_t s2c_off;
    size_t s2c_len;
};

static struct tcp_conn *g_conns = NULL;
static struct engine_profile g_cfg = {
    .split_pos = GDPI_SPLIT_POS,
    .fake_on = GDPI_FAKE,
    .fake_ttl = GDPI_FAKE_TTL,
    .disorder = GDPI_DISORDER
};
static bool g_ipv6 = true;

static pthread_mutex_t g_next_mu = PTHREAD_MUTEX_INITIALIZER;
static struct engine_profile g_next_cfg;
static bool g_next_set = false;

static int g_stats[RS_COUNT];

void relay_count(enum relay_stat s) {
    __atomic_add_fetch(&g_stats[s], 1, __ATOMIC_RELAXED);
}

void relay_stats(int out[RS_COUNT]) {
    for (int i = 0; i < RS_COUNT; i++) {
        out[i] = __atomic_load_n(&g_stats[i], __ATOMIC_RELAXED);
    }
}

void relay_stats_reset(void) {
    for (int i = 0; i < RS_COUNT; i++) {
        __atomic_store_n(&g_stats[i], 0, __ATOMIC_RELAXED);
    }
}

static void use_profile(const struct engine_profile *p) {
    shape_reset();
    guard_reset(p->fake_on);
    g_cfg = *p;
    if (g_cfg.split_pos < 1 || g_cfg.split_pos > 64) {
        g_cfg.split_pos = GDPI_SPLIT_POS;
    }
    if (g_cfg.fake_ttl < 1 || g_cfg.fake_ttl > 255) {
        g_cfg.fake_ttl = GDPI_FAKE_TTL;
    }
}

void relay_set_profile(const struct engine_profile *p) {
    if (!loop_running()) {
        use_profile(p);
        return;
    }
    pthread_mutex_lock(&g_next_mu);
    g_next_cfg = *p;
    g_next_set = true;
    pthread_mutex_unlock(&g_next_mu);
}

void relay_set_ipv6(bool on) {
    __atomic_store_n(&g_ipv6, on, __ATOMIC_RELAXED);
}

static void compact_c2s(struct tcp_conn *c);

static void forget_hello(struct tcp_conn *c) {
    free(c->hello);
    c->hello = NULL;
    c->hello_len = 0;
}

/*
 * Prepare the first client payload of a connection: optionally split the TLS
 * ClientHello into two records inside the hostname (rewrites c2s in place,
 * +5 bytes) and pick the TCP split position. Returns the split position.
 */
static size_t prepare_first_payload(struct tcp_conn *c, enum kind k, const struct engine_profile *cfg) {
    size_t split = (size_t)cfg->split_pos;
    if (k == K_TLS_HELLO && !c->trial) {
        c->shape_wait = true;
        c->shape_classic = true;
        c->hello_ms = plat_now_ms();
        size_t n = c->c2s_len - c->c2s_off;
        if (!c->retried && (c->hello = malloc(n)) != NULL) {
            memcpy(c->hello, c->c2s + c->c2s_off, n);
            c->hello_len = n;
        }
    }
    if (k == K_OTHER || (!cfg->tlsrec && !cfg->host_split)) {
        return split;
    }
    c->shape_classic = !c->trial && shape_use_classic(&c->remote_addr);
    if (c->shape_classic) {
        return split;
    }
    compact_c2s(c);
    size_t avail = c->c2s_len;
    size_t host_off = 0;
    size_t host_len = 0;
    bool found = (k == K_TLS_HELLO)
                     ? tls_find_sni(c->c2s, avail, &host_off, &host_len)
                     : http_find_host(c->c2s, avail, &host_off, &host_len);
    if (!found) {
        return split;
    }
    size_t rec_at = host_off + 1;
    size_t tcp_at = host_split_pos(host_off, host_len);
    if (cfg->vary) {
        /* A new cut inside the site's own name each time. */
        size_t lo = 0;
        size_t ln = 0;
        host_main_label(c->c2s + host_off, host_len, &lo, &ln);
        if (ln > 0 && lo + 1 < host_len) {
            rec_at = host_off + lo + 1 + rnd_below((uint32_t)ln - 1);
            tcp_at = host_off + lo + 1 + rnd_below((uint32_t)ln - 1);
        }
    }
    size_t rec_pos = 0;
    if (k == K_TLS_HELLO && cfg->tlsrec) {
        rec_pos = rec_at;
        size_t nl = tls_split_record(c->c2s, avail, RELAY_BUF_SIZE, rec_pos);
        if (nl > 0) {
            c->c2s_len = nl;
        } else {
            rec_pos = 0;
        }
    }
    if (cfg->host_split) {
        split = tcp_at;
        if (rec_pos > 0 && split >= rec_pos) {
            split += 5;
        }
    } else if (rec_pos > 0 && split >= rec_pos) {
        split += 5;
    }
    return split;
}

static void conn_list_add(struct tcp_conn *c) {
    c->prev = NULL;
    c->next = g_conns;
    if (g_conns) {
        g_conns->prev = c;
    }
    g_conns = c;
}

static void conn_list_remove(struct tcp_conn *c) {
    if (c->prev) {
        c->prev->next = c->next;
    } else if (g_conns == c) {
        g_conns = c->next;
    }
    if (c->next) {
        c->next->prev = c->prev;
    }
    c->prev = NULL;
    c->next = NULL;
}

static void close_side(struct ev_node *ev, bool abort) {
    if (ev->fd >= 0) {
        int fd = ev->fd;
        ev->fd = -1;
        loop_del_fd(fd);
        if (abort) {
            sock_abort(fd);
        } else {
            sock_close(fd);
        }
    }
}

/* refused: the app gets a reset, as if the server itself had not answered. */
static void end_conn(struct tcp_conn *c, bool refused) {
    if (!c || c->closed) {
        return;
    }
    c->closed = true;
    conn_list_remove(c);
    if (c->shape_wait && plat_now_ms() - c->hello_ms >= SHAPE_SILENT_MS) {
        shape_failed(&c->remote_addr, c->shape_classic, false);
        relay_count(RS_SILENT);
    }
    forget_hello(c);

    close_side(&c->client_ev, refused);
    close_side(&c->remote_ev, false);
    if (c->redirected) {
        divert_tcp_done(&c->peer, &c->local);
    }
    loop_defer_free(c);
}

static void close_conn(struct tcp_conn *c) {
    end_conn(c, false);
}

static bool queue_s2c(struct tcp_conn *c, const uint8_t *data, size_t len) {
    if (c->s2c_len + len > RELAY_BUF_SIZE) {
        return false;
    }
    memcpy(c->s2c + c->s2c_len, data, len);
    c->s2c_len += len;
    return true;
}

static void compact_c2s(struct tcp_conn *c) {
    if (c->c2s_off == 0) {
        return;
    }
    size_t rem = c->c2s_len - c->c2s_off;
    if (rem > 0) {
        memmove(c->c2s, c->c2s + c->c2s_off, rem);
    }
    c->c2s_off = 0;
    c->c2s_len = rem;
}

static void compact_s2c(struct tcp_conn *c) {
    if (c->s2c_off == 0) {
        return;
    }
    size_t rem = c->s2c_len - c->s2c_off;
    if (rem > 0) {
        memmove(c->s2c, c->s2c + c->s2c_off, rem);
    }
    c->s2c_off = 0;
    c->s2c_len = rem;
}

static void update_epoll(struct tcp_conn *c) {
    if (c->closed) {
        return;
    }

    if (c->client_ev.fd >= 0) {
        uint32_t cev = 0;
        if (!c->client_eof) {
            if (c->c2s_len < RELAY_BUF_SIZE) {
                cev |= EPOLLIN;
            }
        }
        if (c->s2c_off < c->s2c_len) {
            cev |= EPOLLOUT;
        }
        loop_mod_fd(&c->client_ev, cev);
    }

    if (c->remote_ev.fd >= 0) {
        uint32_t rev = 0;
        if (c->state == ST_CONNECTING) {
            rev = EPOLLOUT;
        } else if (c->state == ST_RELAY) {
            if (!c->remote_eof && c->s2c_len < RELAY_BUF_SIZE) {
                rev |= EPOLLIN;
            }
            if (c->c2s_off < c->c2s_len && !c->hold_ms) {
                rev |= EPOLLOUT;
            }
        }
        loop_mod_fd(&c->remote_ev, rev);
    }
}

static bool flush_s2c(struct tcp_conn *c) {
    while (c->s2c_off < c->s2c_len) {
        int n = sock_send(c->client_ev.fd, c->s2c + c->s2c_off, c->s2c_len - c->s2c_off);
        if (n > 0) {
            c->s2c_off += (size_t)n;
            c->last_active_ms = plat_now_ms();
        } else if (n < 0 && sock_would_block()) {
            break;
        } else {
            return false;
        }
    }
    if (c->s2c_off == c->s2c_len) {
        c->s2c_off = 0;
        c->s2c_len = 0;
    }
    return true;
}

/*
 * Browsers' hellos are larger than one packet, and the name can be in the second
 * one. Wait for it, but not for long: some other protocol may look like TLS.
 */
static bool hello_incomplete(struct tcp_conn *c) {
    const uint8_t *p = c->c2s + c->c2s_off;
    size_t n = c->c2s_len - c->c2s_off;
    if (classify(p, n) != K_TLS_HELLO || c->client_eof ||
        n >= 5 + (((size_t)p[3] << 8) | p[4])) {
        return false;
    }
    uint64_t now = plat_now_ms();
    if (!c->hold_ms) {
        c->hold_ms = now;
    }
    return now - c->hold_ms < HELLO_WAIT_MS;
}

static bool flush_c2s(struct tcp_conn *c) {
    if (!c->desync_done && c->c2s_off < c->c2s_len) {
        if (hello_incomplete(c)) {
            return true;
        }
        c->hold_ms = 0;
    }
    if (!c->desync_done && c->c2s_off < c->c2s_len) {
        enum kind k = classify(c->c2s + c->c2s_off, c->c2s_len - c->c2s_off);
        struct engine_profile use = g_cfg;
        if (c->trial) {
            use.fake_on = (c->trial_bits & TRY_FAKE) != 0;
            use.disorder = (c->trial_bits & TRY_DISORDER) != 0;
            use.tlsrec = (c->trial_bits & TRY_TLSREC) != 0;
            use.host_split = (c->trial_bits & TRY_HOSTSPLIT) != 0;
            use.vary = (c->trial_bits & TRY_VARY) != 0;
        }
        size_t split = prepare_first_payload(c, k, &use);
        const uint8_t *p = c->c2s + c->c2s_off;
        size_t avail = c->c2s_len - c->c2s_off;
        struct dcfg cfg = {
            .split_pos = split,
            .disorder = use.disorder,
            .fake = use.fake_on && (c->trial || (guard_fake_allowed() &&
                                                 !shape_no_decoy(&c->remote_addr))),
            .fake_ttl = (uint8_t)use.fake_ttl,
            .vary = use.vary
        };
        struct step plan[4];
        int nsteps = desync_plan(k, avail, &cfg, plan, 4);
        bool fake_used = false;
        int sent = desync_send(c->remote_ev.fd, c->remote_family, p, avail, plan, nsteps,
                               &fake_used);
        if (sent < 0) {
            return false;
        }
        if (k == K_TLS_HELLO && !c->trial) {
            relay_count(RS_HANDSHAKES);
        }
        if (fake_used && k == K_TLS_HELLO && !c->trial) {
            c->fake_probe = PROBE_WAIT_SERVER;
        }
        c->c2s_off += (size_t)sent;
        c->desync_done = true;
        c->last_active_ms = plat_now_ms();
        if (c->c2s_off == c->c2s_len) {
            c->c2s_off = 0;
            c->c2s_len = 0;
            return true;
        }
    }

    if (c->c2s_off < c->c2s_len && c->hello) {
        forget_hello(c); /* more than the hello went out: it cannot be replayed */
    }
    while (c->c2s_off < c->c2s_len) {
        int n = sock_send(c->remote_ev.fd, c->c2s + c->c2s_off, c->c2s_len - c->c2s_off);
        if (n > 0) {
            c->c2s_off += (size_t)n;
            c->last_active_ms = plat_now_ms();
        } else if (n < 0 && sock_would_block()) {
            break;
        } else {
            return false;
        }
    }
    if (c->c2s_off == c->c2s_len) {
        c->c2s_off = 0;
        c->c2s_len = 0;
    }
    return true;
}

static void on_remote_event(struct ev_node *node, uint32_t events);

static void send_s5_reply(struct tcp_conn *c, uint8_t rep) {
    if (c->redirected || c->retried) { /* no SOCKS, or the app was already told */
        return;
    }
    const uint8_t reply[10] = {S5_VER, rep, 0x00, S5_ATYP_IPV4};
    queue_s2c(c, reply, sizeof(reply));
    flush_s2c(c);
}

static void refuse(struct tcp_conn *c, uint8_t rep) {
    send_s5_reply(c, rep);
    end_conn(c, c->redirected);
}

static void enter_relay_state(struct tcp_conn *c) {
    relay_count(RS_CONNECTED);
    c->state = ST_RELAY;
    send_s5_reply(c, 0x00);
    if (c->c2s_off < c->c2s_len) {
        if (!flush_c2s(c)) {
            close_conn(c);
            return;
        }
    }
    if (c->client_eof && c->c2s_off == c->c2s_len) {
        shutdown((SOCKET)c->remote_ev.fd, SD_SEND);
    }
    update_epoll(c);
}

static void start_tcp_connect(struct tcp_conn *c, const union addr *requested) {
    union addr target = *requested;
    if (c->redirected && addr_port(requested) == 53) {
        dns_tcp_target(requested, &target); /* a lookup too big for UDP */
    }
    if (target.sa.sa_family == AF_INET6 && !__atomic_load_n(&g_ipv6, __ATOMIC_RELAXED)) {
        refuse(c, 0x04);
        return;
    }
    if (addr_socklen(&target) == 0) {
        refuse(c, 0x08);
        return;
    }
    int fd = sock_open_own(target.sa.sa_family, SOCK_STREAM);
    if (fd < 0) {
        refuse(c, 0x01);
        return;
    }
    sock_nodelay(fd);
    sock_keepalive(fd);

    c->remote_family = target.sa.sa_family;
    c->remote_addr = target;
    c->remote_ev.fd = fd;
    c->remote_ev.on_event = on_remote_event;

    int rc = sock_connect(fd, &target);
    if (rc < 0) {
        relay_count(RS_CONNECT_FAILED);
        refuse(c, 0x05);
        return;
    }
    if (loop_add_fd(&c->remote_ev, rc == 0 ? EPOLLIN : EPOLLOUT) < 0) {
        close_conn(c);
        return;
    }
    if (rc == 0) {
        enter_relay_state(c);
        return;
    }
    c->state = ST_CONNECTING;
    c->last_active_ms = plat_now_ms();
    update_epoll(c);
}

static void process_handshake(struct tcp_conn *c) {
    for (;;) {
        if (c->closed) {
            return;
        }
        size_t avail = c->c2s_len - c->c2s_off;
        const uint8_t *p = c->c2s + c->c2s_off;

        if (c->state == ST_GREET) {
            if (avail < 2) {
                return;
            }
            if (p[0] != S5_VER) {
                close_conn(c);
                return;
            }
            size_t need = 2 + (size_t)p[1];
            if (avail < need) {
                return;
            }
            for (size_t i = 2; i < need; i++) {
                if ((p[i] & 0xe0) == TRY_BASE) {
                    c->trial = true;
                    c->trial_bits = p[i] & 0x1f;
                }
            }
            c->c2s_off += need;
            compact_c2s(c);

            const uint8_t resp[2] = {S5_VER, 0x00};
            queue_s2c(c, resp, sizeof(resp));
            if (!flush_s2c(c)) {
                close_conn(c);
                return;
            }
            c->state = ST_REQ;
            continue;
        }

        if (c->state == ST_REQ) {
            struct s5_req req;
            int used = s5_parse_request(p, avail, &req);
            if (used == 0) {
                return;
            }
            if (used < 0) {
                close_conn(c);
                return;
            }
            c->c2s_off += (size_t)used;
            compact_c2s(c);

            if (req.cmd == S5_CMD_CONNECT) {
                start_tcp_connect(c, &req.dst);
            } else {
                refuse(c, 0x07);
            }
            return;
        }

        return;
    }
}

static void check_half_close(struct tcp_conn *c) {
    if (c->closed || c->state != ST_RELAY) {
        return;
    }
    if (c->client_eof && c->c2s_off == c->c2s_len && c->remote_ev.fd >= 0) {
        shutdown((SOCKET)c->remote_ev.fd, SD_SEND);
    }
    if (c->remote_eof && c->s2c_off == c->s2c_len && c->client_ev.fd >= 0) {
        shutdown((SOCKET)c->client_ev.fd, SD_SEND);
    }
    if (c->client_eof && c->remote_eof &&
        c->c2s_off == c->c2s_len && c->s2c_off == c->s2c_len) {
        close_conn(c);
    }
}

static void on_client_event(struct ev_node *node, uint32_t events) {
    struct tcp_conn *c = (struct tcp_conn *)((char *)node - offsetof(struct tcp_conn, client_ev));
    if (c->closed) {
        return;
    }
    if (events & EPOLLERR) {
        close_conn(c);
        return;
    }

    if (events & EPOLLOUT) {
        if (!flush_s2c(c)) {
            close_conn(c);
            return;
        }
        compact_s2c(c);
    }

    if (events & (EPOLLIN | EPOLLHUP)) {
        if (!c->client_eof) {
            compact_c2s(c);
            size_t c2s_before = c->c2s_len;
            bool did_read = false;
            while (c->c2s_len < RELAY_BUF_SIZE) {
                int n = sock_recv(node->fd, c->c2s + c->c2s_len, RELAY_BUF_SIZE - c->c2s_len, 0);
                if (n > 0) {
                    did_read = true;
                    c->c2s_len += (size_t)n;
                    c->last_active_ms = plat_now_ms();
                } else if (n == 0) {
                    c->client_eof = true;
                    break;
                } else if (sock_would_block()) {
                    break;
                } else {
                    close_conn(c);
                    return;
                }
            }

            if (c->fake_probe == PROBE_WAIT_CLIENT) {
                if (c->c2s_len > c2s_before) {
                    /* After the server's hello a working TLS client goes on with
                     * the handshake; a broken one sends an alert (0x15). */
                    guard_report(c->c2s[c2s_before] != 0x15);
                    c->fake_probe = PROBE_NONE;
                } else if (c->client_eof) {
                    guard_report(false);
                    c->fake_probe = PROBE_NONE;
                }
            }

            if ((events & EPOLLHUP) && !did_read) {
                /* Peer fully hung up (no read or write possible); avoid EPOLLHUP spin */
                close_conn(c);
                return;
            }

            if (c->state == ST_GREET || c->state == ST_REQ) {
                process_handshake(c);
                if (c->closed) {
                    return;
                }
                if (c->client_eof && (c->state == ST_GREET || c->state == ST_REQ)) {
                    close_conn(c);
                    return;
                }
            } else if (c->state == ST_RELAY) {
                if (!flush_c2s(c)) {
                    close_conn(c);
                    return;
                }
            }
        } else if (events & EPOLLHUP) {
            close_conn(c);
            return;
        }
    }

    check_half_close(c);
    update_epoll(c);
}

/*
 * The server refused the hello. Connect again and send it the way shape_failed()
 * has just chosen for this server. False when that is not possible; the app
 * then gets the server's refusal.
 */
static bool retry_hello(struct tcp_conn *c) {
    if (c->retried || !c->hello || c->client_eof || c->s2c_len > 0 || c->c2s_len > 0 ||
        c->hello_len > RELAY_BUF_SIZE) {
        return false;
    }
    int fd = sock_open_own(c->remote_family, SOCK_STREAM);
    if (fd < 0) {
        return false;
    }
    sock_keepalive(fd);
    if (sock_connect(fd, &c->remote_addr) < 0) {
        sock_close(fd);
        return false;
    }
    close_side(&c->remote_ev, false);
    c->remote_ev.fd = fd;
    if (loop_add_fd(&c->remote_ev, EPOLLOUT) < 0) {
        close_conn(c);
        return true;
    }
    memcpy(c->c2s, c->hello, c->hello_len);
    c->c2s_off = 0;
    c->c2s_len = c->hello_len;
    forget_hello(c);
    c->retried = true;
    c->desync_done = false;
    c->state = ST_CONNECTING;
    c->last_active_ms = plat_now_ms();
    update_epoll(c);
    return true;
}

static void on_remote_event(struct ev_node *node, uint32_t events) {
    struct tcp_conn *c = (struct tcp_conn *)((char *)node - offsetof(struct tcp_conn, remote_ev));
    if (c->closed) {
        return;
    }

    if (c->state == ST_CONNECTING) {
        int err = 0;
        int errlen = sizeof(err);
        if ((events & (EPOLLERR | EPOLLHUP)) ||
            getsockopt((SOCKET)node->fd, SOL_SOCKET, SO_ERROR, (char *)&err, &errlen) != 0 ||
            err != 0) {
            relay_count(RS_CONNECT_FAILED);
            refuse(c, 0x05);
            return;
        }
        enter_relay_state(c);
        return;
    }

    if (c->shape_wait && (events & (EPOLLIN | EPOLLHUP | EPOLLERR))) {
        uint8_t first = 0;
        int n = sock_recv(node->fd, &first, 1, MSG_PEEK);
        bool retry = n < 0 && sock_would_block();
        if (!retry) {
            c->shape_wait = false;
            if (n <= 0 || first == 0x15) {
                /* Closed, reset or TLS alert instead of a server hello. */
                bool alert = n > 0;
                shape_failed(&c->remote_addr, c->shape_classic, alert);
                relay_count(RS_REFUSED);
                enum fake_probe probe = (enum fake_probe)c->fake_probe;
                c->fake_probe = PROBE_NONE;
                if (retry_hello(c)) {
                    if (alert && probe == PROBE_WAIT_SERVER) {
                        guard_report(false);
                    }
                    return;
                }
                c->fake_probe = (uint8_t)probe;
            }
            forget_hello(c);
            if (n < 0) {
                close_conn(c);
                return;
            }
        }
    }

    if (events & EPOLLERR) {
        close_conn(c);
        return;
    }

    if (events & EPOLLOUT) {
        if (!flush_c2s(c)) {
            close_conn(c);
            return;
        }
        compact_c2s(c);
    }

    if (events & (EPOLLIN | EPOLLHUP)) {
        if (!c->remote_eof) {
            compact_s2c(c);
            size_t s2c_before = c->s2c_len;
            bool did_read = false;
            while (c->s2c_len < RELAY_BUF_SIZE) {
                int n = sock_recv(node->fd, c->s2c + c->s2c_len, RELAY_BUF_SIZE - c->s2c_len, 0);
                if (n > 0) {
                    did_read = true;
                    c->s2c_len += (size_t)n;
                    c->last_active_ms = plat_now_ms();
                } else if (n == 0) {
                    c->remote_eof = true;
                    break;
                } else if (sock_would_block()) {
                    break;
                } else {
                    close_conn(c);
                    return;
                }
            }
            if (c->fake_probe == PROBE_WAIT_SERVER && c->s2c_len > s2c_before) {
                if (c->s2c[s2c_before] == 0x15) {
                    /* Server rejected the hello it got: it saw the decoy. */
                    guard_report(false);
                    c->fake_probe = PROBE_NONE;
                } else {
                    c->fake_probe = PROBE_WAIT_CLIENT;
                }
            }
            if (!flush_s2c(c)) {
                close_conn(c);
                return;
            }
            if ((events & EPOLLHUP) && !did_read) {
                if (c->s2c_off == c->s2c_len) {
                    close_conn(c);
                    return;
                }
                c->remote_eof = true;
                close_side(&c->remote_ev, false);
            }
        } else if (events & EPOLLHUP) {
            close_conn(c);
            return;
        }
    }

    check_half_close(c);
    update_epoll(c);
}

static struct tcp_conn *new_conn(int client_fd) {
    struct tcp_conn *c = calloc(1, sizeof(*c));
    if (!c) {
        sock_close(client_fd);
        return NULL;
    }
    sock_nodelay(client_fd);
    c->last_active_ms = plat_now_ms();
    c->client_ev.fd = client_fd;
    c->client_ev.on_event = on_client_event;
    c->remote_ev.fd = -1;
    conn_list_add(c);
    if (loop_add_fd(&c->client_ev, EPOLLIN) < 0) {
        close_conn(c);
        return NULL;
    }
    return c;
}

void relay_accept_socks(int client_fd) {
    new_conn(client_fd); /* starts in ST_GREET */
}

void relay_accept_redirected(int client_fd, const union addr *peer, const union addr *local) {
    union addr target;
    if (!divert_tcp_target(peer, local, &target)) {
        sock_abort(client_fd); /* not one of ours: somebody found the port */
        return;
    }
    struct tcp_conn *c = new_conn(client_fd);
    if (!c) {
        divert_tcp_done(peer, local);
        return;
    }
    c->redirected = true;
    c->peer = *peer;
    c->local = *local;
    sock_keepalive(client_fd);
    start_tcp_connect(c, &target);
}

void relay_sweep(uint64_t now_ms) {
    desync_collect();
    struct tcp_conn *cur = g_conns;
    while (cur) {
        struct tcp_conn *next = cur->next;
        uint64_t idle = now_ms - cur->last_active_ms;
        if ((cur->state == ST_GREET || cur->state == ST_REQ) && idle > HANDSHAKE_TIMEOUT_MS) {
            close_conn(cur);
        } else if (cur->state == ST_CONNECTING && idle > CONNECT_TIMEOUT_MS) {
            end_conn(cur, cur->redirected);
        } else if (cur->state == ST_RELAY && idle > TCP_IDLE_TIMEOUT_MS) {
            close_conn(cur);
        }
        cur = next;
    }
}

void relay_tick(void) {
    pthread_mutex_lock(&g_next_mu);
    if (g_next_set) {
        g_next_set = false;
        use_profile(&g_next_cfg);
    }
    pthread_mutex_unlock(&g_next_mu);
    for (struct tcp_conn *c = g_conns, *next; c; c = next) {
        next = c->next;
        if (c->hold_ms && c->state == ST_RELAY) {
            if (flush_c2s(c)) {
                update_epoll(c);
            } else {
                close_conn(c);
            }
        }
    }
}

void relay_close_all(void) {
    while (g_conns) {
        close_conn(g_conns);
    }
    desync_collect();
}
