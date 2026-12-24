#include "desync.h"
#include "fake.h"
#include "plat.h"

#include <mstcpip.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static bool starts_with(const uint8_t *buf, size_t len, const char *prefix) {
    size_t plen = strlen(prefix);
    return len >= plen && memcmp(buf, prefix, plen) == 0;
}

enum kind classify(const uint8_t *buf, size_t len) {
    if (!buf || len == 0) {
        return K_OTHER;
    }

    /* TLS Handshake record (0x16), TLS version major 0x03, ClientHello (0x01) */
    if (len >= 6 && buf[0] == 0x16 && buf[1] == 0x03 && buf[5] == 0x01) {
        return K_TLS_HELLO;
    }

    static const char *const methods[] = {
        "GET ", "POST ", "HEAD ", "PUT ",
        "DELETE ", "OPTIONS ", "PATCH ", "CONNECT "
    };
    for (size_t i = 0; i < sizeof(methods) / sizeof(methods[0]); i++) {
        if (starts_with(buf, len, methods[i])) {
            return K_HTTP;
        }
    }

    return K_OTHER;
}

int desync_plan(enum kind k, size_t len, const struct dcfg *c, struct step *out, int max) {
    if (!out || max <= 0 || len == 0) {
        return 0;
    }

    if (k == K_OTHER || !c || c->split_pos == 0 || len <= c->split_pos) {
        out[0].op = S_SEND;
        out[0].off = 0;
        out[0].len = len;
        out[0].ttl = 0;
        return 1;
    }

    int count = 0;
    if (c->fake && c->fake_ttl > 0 && count < max) {
        /* All but the last byte. That byte is then sent normally and reaches the
         * server, whose reply makes the kernel resend the rest at once. Without
         * it every connection waits for the resend timer (200 ms and more). */
        out[count].op = S_FAKE;
        out[count].off = 0;
        out[count].len = len - 1;
        out[count].ttl = c->fake_ttl;
        out[count].vary = c->vary;
        count++;
    }

    if (count < max) {
        out[count].op = c->disorder ? S_SEND_LOWTTL : S_SEND;
        out[count].off = 0;
        out[count].len = c->split_pos;
        out[count].ttl = c->disorder ? 1 : 0;
        count++;
    }

    if (count < max) {
        out[count].op = S_SEND;
        out[count].off = c->split_pos;
        out[count].len = len - c->split_pos;
        out[count].ttl = 0;
        count++;
    }

    return count;
}

int desync_exec(const uint8_t *buf, size_t len, const struct step *plan, int n,
                const struct desync_ops *ops, void *ctx) {
    if (!buf || !plan || n <= 0 || !ops || !ops->send_plain) {
        return -1;
    }

    size_t sent_end = 0;
    for (int i = 0; i < n; i++) {
        const struct step *s = &plan[i];
        if (s->off > len || s->len > len - s->off) {
            return -1;
        }
        if (s->off + s->len <= sent_end) {
            continue;
        }

        size_t start = (s->off < sent_end) ? sent_end : s->off;
        size_t count = (s->off + s->len) - start;

        if (s->op == S_FAKE) {
            if (ops->send_fake) {
                size_t committed = ops->send_fake(ctx, start, count, s->ttl, s->vary, buf);
                if (committed > 0) {
                    sent_end = start + committed;
                }
            }
            continue;
        }

        if (s->op == S_SEND_LOWTTL && ops->send_lowttl) {
            ssize_t w = ops->send_lowttl(ctx, start, count, s->ttl, buf);
            if (w < 0) {
                return -1;
            }
            sent_end = start + (size_t)w;
            if ((size_t)w < count) {
                break;
            }
        } else {
            ssize_t w = ops->send_plain(ctx, start, count, buf);
            if (w < 0) {
                return -1;
            }
            sent_end = start + (size_t)w;
            if ((size_t)w < count) {
                break;
            }
        }
    }

    return (int)sent_end;
}

/*
 * Sending on Windows. The Android engine puts the decoy in a memory page, hands
 * the page to the kernel and then writes the real bytes into it, so that the
 * kernel's resend carries the real handshake. Windows has no vmsplice(), but a socket
 * without a send buffer sends straight from the program's own memory and reads it again
 * for a resend. TransmitFile() does the same from a file, but Windows 10 and 11 run only
 * two of those at a time: two sites that never answer would stop all others.
 */

/* TCP_INFO_v0 from mstcpip.h; older headers do not have it. */
struct tcp_info_v0 {
    ULONG State;
    ULONG Mss;
    ULONG64 ConnectionTimeMs;
    BOOLEAN TimestampsEnabled;
    ULONG RttUs;
    ULONG MinRttUs;
    ULONG BytesInFlight;
    ULONG Cwnd;
    ULONG SndWnd;
    ULONG RcvWnd;
    ULONG RcvBuf;
    ULONG64 BytesOut;
    ULONG64 BytesIn;
    ULONG BytesReordered;
    ULONG BytesRetrans;
    ULONG FastRetrans;
    ULONG DupAcksIn;
    ULONG TimeoutEpisodes;
    UCHAR SynRetrans;
};
#define GDPI_SIO_TCP_INFO _WSAIORW(IOC_VENDOR, 39)

static bool g_fake_warned = false;

static void warn_fake_once(const char *reason, unsigned long err) {
    if (!g_fake_warned) {
        g_fake_warned = true;
        plat_log("decoy could not be sent (%s, error %lu)", reason, err);
    }
}

static int get_ttl(int fd, int family) {
    int val = 0;
    int vlen = sizeof(val);
    int level = (family == AF_INET6) ? IPPROTO_IPV6 : IPPROTO_IP;
    int opt = (family == AF_INET6) ? IPV6_UNICAST_HOPS : IP_TTL;
    if (getsockopt((SOCKET)fd, level, opt, (char *)&val, &vlen) != 0 || val <= 0) {
        return 128;
    }
    return val;
}

static bool set_ttl(int fd, int family, int ttl) {
    int level = (family == AF_INET6) ? IPPROTO_IPV6 : IPPROTO_IP;
    int opt = (family == AF_INET6) ? IPV6_UNICAST_HOPS : IP_TTL;
    return setsockopt((SOCKET)fd, level, opt, (const char *)&ttl, sizeof(ttl)) == 0;
}

/* Bytes handed to the network so far, or -1 when Windows does not say. */
static int64_t bytes_out(int fd) {
    DWORD version = 0;
    DWORD n = 0;
    struct tcp_info_v0 info;
    memset(&info, 0, sizeof(info));
    if (WSAIoctl((SOCKET)fd, GDPI_SIO_TCP_INFO, &version, sizeof(version), &info, sizeof(info),
                 &n, NULL, NULL) != 0) {
        return -1;
    }
    return (int64_t)info.BytesOut;
}

/* Wait until the data has left with the TTL it was meant to have. */
static void wait_sent(int fd, int64_t target, int max_ms) {
    for (int i = 0; i < max_ms * 4; i++) {
        int64_t now = bytes_out(fd);
        if (now < 0) {
            plat_sleep_us(3000);
            return;
        }
        if (now >= target) {
            return;
        }
        plat_sleep_us(250);
    }
}

static ssize_t send_chunk(int fd, const uint8_t *data, size_t len) {
    size_t done = 0;
    while (done < len) {
        int n = sock_send(fd, data + done, len - done);
        if (n > 0) {
            done += (size_t)n;
        } else if (n < 0 && sock_would_block()) {
            WSAPOLLFD p = {.fd = (SOCKET)fd, .events = POLLOUT};
            if (WSAPoll(&p, 1, 15) <= 0) {
                break;
            }
        } else {
            return done > 0 ? (ssize_t)done : -1;
        }
    }
    return (ssize_t)done;
}

struct win_send_ctx {
    int fd;
    int family;
    enum kind kind;
    int orig_ttl;
    bool fake_committed;
};

/*
 * Windows reads the bytes until the server has confirmed the real ones, so they and
 * OVERLAPPED stay until then. Closing the socket ends the wait as well.
 */
struct decoy {
    OVERLAPPED ov;
    struct decoy *next;
    uint8_t data[];
};
static struct decoy *g_decoys = NULL;

static void free_decoy(struct decoy *d) {
    if (d->ov.hEvent) {
        CloseHandle(d->ov.hEvent);
    }
    free(d);
}

/* Size of the send buffer after the decoy. Once set, Windows no longer adjusts it, so it
 * is large enough for fast uploads. */
#define SEND_BUFFER (1024 * 1024)

static bool set_send_buffer(int fd, int size) {
    return setsockopt((SOCKET)fd, SOL_SOCKET, SO_SNDBUF, (const char *)&size, sizeof(size)) == 0;
}

void desync_collect(void) {
    for (struct decoy **p = &g_decoys; *p;) {
        struct decoy *d = *p;
        if (HasOverlappedIoCompleted(&d->ov)) {
            *p = d->next;
            free_decoy(d);
        } else {
            p = &d->next;
        }
    }
}

static size_t win_send_fake(void *raw_ctx, size_t off, size_t len, uint8_t fake_ttl, bool vary,
                            const uint8_t *real_buf) {
    struct win_send_ctx *c = (struct win_send_ctx *)raw_ctx;
    struct decoy *d = len > 0 && len <= 65536 ? calloc(1, sizeof(*d) + len) : NULL;
    if (!d) {
        return 0;
    }
    size_t flen;
    if (c->kind == K_TLS_HELLO) {
        flen = vary ? fake_tls_varied(d->data, len, len) : fake_tls(d->data, len, len);
    } else {
        flen = vary ? fake_http_varied(d->data, len, len) : fake_http(d->data, len, len);
    }
    d->ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (flen != len || !d->ov.hEvent) {
        free_decoy(d);
        return 0;
    }
    if (!set_ttl(c->fd, c->family, fake_ttl) || !set_send_buffer(c->fd, 0)) {
        warn_fake_once("options", (unsigned long)WSAGetLastError());
        set_ttl(c->fd, c->family, c->orig_ttl);
        free_decoy(d);
        return 0;
    }

    int64_t before = bytes_out(c->fd);
    WSABUF buf = {.len = (ULONG)len, .buf = (char *)d->data};
    DWORD n = 0;
    int rc = WSASend((SOCKET)c->fd, &buf, 1, &n, 0, &d->ov, NULL);
    int err = rc ? WSAGetLastError() : 0;
    set_send_buffer(c->fd, SEND_BUFFER);
    if (rc != 0 && err != WSA_IO_PENDING) {
        set_ttl(c->fd, c->family, c->orig_ttl);
        warn_fake_once("send", (unsigned long)err);
        free_decoy(d);
        return 0;
    }
    d->next = g_decoys;
    g_decoys = d;
    wait_sent(c->fd, before + (int64_t)len, 15);
    plat_sleep_us(1000);

    /* From here on the bytes belong to the connection: the resend must be real. */
    memcpy(d->data, real_buf + off, len);
    set_ttl(c->fd, c->family, c->orig_ttl);
    c->fake_committed = true;
    if (rc == 0) {
        /* Windows made its own copy, so the resend would be the decoy: end the
         * connection, the app retries. */
        warn_fake_once("copied", 0);
        shutdown((SOCKET)c->fd, SD_BOTH);
    }
    return len;
}

static ssize_t win_send_lowttl(void *raw_ctx, size_t off, size_t len, uint8_t ttl,
                               const uint8_t *buf) {
    struct win_send_ctx *c = (struct win_send_ctx *)raw_ctx;
    int64_t before = bytes_out(c->fd);
    bool changed = set_ttl(c->fd, c->family, ttl);
    ssize_t w = send_chunk(c->fd, buf + off, len);
    if (changed) {
        if (w > 0) {
            wait_sent(c->fd, before + w, 15);
        }
        set_ttl(c->fd, c->family, c->orig_ttl);
    }
    return w;
}

static ssize_t win_send_plain(void *raw_ctx, size_t off, size_t len, const uint8_t *buf) {
    struct win_send_ctx *c = (struct win_send_ctx *)raw_ctx;
    return send_chunk(c->fd, buf + off, len);
}

int desync_send(int fd, int family, const uint8_t *buf, size_t len, const struct step *plan, int n,
                bool *fake_used) {
    if (fake_used) {
        *fake_used = false;
    }
    if (fd < 0 || !buf || !plan || n <= 0) {
        return -1;
    }
    sock_nodelay(fd);

    struct win_send_ctx ctx = {
        .fd = fd,
        .family = family,
        .kind = classify(buf, len),
        .orig_ttl = get_ttl(fd, family),
        .fake_committed = false
    };
    struct desync_ops ops = {
        .send_fake = win_send_fake,
        .send_lowttl = win_send_lowttl,
        .send_plain = win_send_plain
    };
    int rc = desync_exec(buf, len, plan, n, &ops, &ctx);
    if (fake_used) {
        *fake_used = ctx.fake_committed;
    }
    return rc;
}
