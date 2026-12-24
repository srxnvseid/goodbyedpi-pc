#include "divert.h"
#include "loop.h"
#include "plat.h"
#include "quic.h"

#include <windivert.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define BATCH          64
#define BATCH_BYTES    (4 * 65536)
#define BUCKETS        4096
#define FLOWS_MAX      32768
#define DONE_KEEP_MS   60000ULL
#define UNUSED_KEEP_MS 60000ULL
#define GC_EVERY_MS    10000ULL
#define EXCLUDE_MAX    64
/* This many new connections without one reaching us means a firewall is in the way. */
#define BLOCKED_AFTER  6
#define BLOCKED_MS     4000ULL

/* One redirected connection, known by program address, server and local port. */
struct flow {
    struct flow *next;
    uint8_t app[16];
    uint8_t server[16];
    uint16_t app_port;    /* network order */
    uint16_t server_port; /* network order */
    bool v6;
    bool taken;       /* the engine has accepted it */
    uint64_t born_ms;
    uint64_t done_ms; /* 0 while it is open */
};

static HANDLE g_handle = INVALID_HANDLE_VALUE;
static HANDLE g_thread = NULL;
static SRWLOCK g_lock = SRWLOCK_INIT;
static struct flow *g_flows[BUCKETS];
static int g_flow_count = 0;
static uint16_t g_relay_port_n = 0;
static bool g_keep_dns_tcp = false;

static bool g_blocked = false;
static int g_new = 0;
static int g_taken = 0;
static uint64_t g_first_new_ms = 0;

static SRWLOCK g_exclude_lock = SRWLOCK_INIT;
static wchar_t g_exclude[EXCLUDE_MAX][MAX_PATH];
static int g_exclude_count = 0;

/* ------------------------------------------------------------------ filter */

size_t divert_build_filter(char *out, size_t cap, int relay_port, bool dns_tcp) {
    /* 443 and 80, plus the ports Cloudflare offers for HTTPS: Discord's voice
     * servers use them. Private addresses (router page, printer, NAS) are never
     * blocked by a provider and go direct. */
    int n = snprintf(out, cap,
        "(outbound and !loopback and ("
        "(tcp.SrcPort == %d)"
        " or ((tcp.SrcPort < %d or tcp.SrcPort > %d)"
        " and (tcp.DstPort == 443 or tcp.DstPort == 80 or tcp.DstPort == 8443"
        " or tcp.DstPort == 2053 or tcp.DstPort == 2083 or tcp.DstPort == 2087 or tcp.DstPort == 2096)"
        " and ((ip.DstAddr < 10.0.0.0 or ip.DstAddr > 10.255.255.255)"
        " and (ip.DstAddr < 172.16.0.0 or ip.DstAddr > 172.31.255.255)"
        " and (ip.DstAddr < 192.168.0.0 or ip.DstAddr > 192.168.255.255)"
        " and (ip.DstAddr < 169.254.0.0 or ip.DstAddr > 169.254.255.255)"
        " and ip.DstAddr < 224.0.0.0"
        " or (ipv6.DstAddr >= 2000:: and ipv6.DstAddr <= 3fff:ffff:ffff:ffff:ffff:ffff:ffff:ffff)))"
        " or (udp.DstPort == 443)"
        " or (udp.DstPort == 53 and (udp.SrcPort < %d or udp.SrcPort > %d))"
        "%s))"
        " or (inbound and !loopback and tcp.DstPort == %d)",
        relay_port, OWN_PORT_FIRST, OWN_PORT_LAST, OWN_PORT_FIRST, OWN_PORT_LAST,
        dns_tcp ? " or (tcp.DstPort == 53 and (tcp.SrcPort < 28000 or tcp.SrcPort > 33999))" : "",
        relay_port);
    return n > 0 && (size_t)n < cap ? (size_t)n : 0;
}

/* ------------------------------------------------------------- connections */

static unsigned bucket_of(const uint8_t *app, const uint8_t *server, uint16_t app_port) {
    uint32_t h = 2166136261u ^ app_port;
    for (int i = 0; i < 16; i++) {
        h = (h ^ server[i]) * 16777619u;
        h = (h ^ app[i]) * 16777619u;
    }
    return (h ^ (h >> 16)) % BUCKETS;
}

static struct flow *find_flow(const uint8_t *app, const uint8_t *server, uint16_t app_port) {
    struct flow *f = g_flows[bucket_of(app, server, app_port)];
    while (f && (f->app_port != app_port || memcmp(f->app, app, 16) != 0 ||
                 memcmp(f->server, server, 16) != 0)) {
        f = f->next;
    }
    return f;
}

static void collect_flows(uint64_t now, bool all) {
    for (int i = 0; i < BUCKETS; i++) {
        struct flow **p = &g_flows[i];
        while (*p) {
            struct flow *f = *p;
            if (all || (f->done_ms && now - f->done_ms > DONE_KEEP_MS) ||
                (!f->taken && now - f->born_ms > UNUSED_KEEP_MS)) {
                *p = f->next;
                free(f);
                g_flow_count--;
            } else {
                p = &f->next;
            }
        }
    }
}

static void split_addr(const union addr *a, uint8_t ip[16], uint16_t *port) {
    memset(ip, 0, 16);
    if (a->sa.sa_family == AF_INET6) {
        memcpy(ip, &a->in6.sin6_addr, 16);
        *port = a->in6.sin6_port;
    } else {
        memcpy(ip, &a->in.sin_addr, 4);
        *port = a->in.sin_port;
    }
}

bool divert_tcp_target(const union addr *peer, const union addr *local, union addr *target) {
    uint8_t app[16];
    uint8_t server[16];
    uint16_t app_port;
    uint16_t own;
    split_addr(peer, server, &app_port);
    split_addr(local, app, &own);
    bool ok = false;
    AcquireSRWLockExclusive(&g_lock);
    struct flow *f = find_flow(app, server, app_port);
    if (f && !f->taken && !f->done_ms) {
        f->taken = true;
        g_taken++;
        *target = *peer;
        if (f->v6) {
            target->in6.sin6_port = f->server_port;
            target->in6.sin6_flowinfo = 0;
        } else {
            target->in.sin_port = f->server_port;
        }
        ok = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return ok;
}

void divert_tcp_done(const union addr *peer, const union addr *local) {
    uint8_t app[16];
    uint8_t server[16];
    uint16_t app_port;
    uint16_t own;
    split_addr(peer, server, &app_port);
    split_addr(local, app, &own);
    AcquireSRWLockExclusive(&g_lock);
    struct flow *f = find_flow(app, server, app_port);
    if (f) {
        /* The last packets of both sides are still on their way. */
        f->done_ms = plat_now_ms();
    }
    ReleaseSRWLockExclusive(&g_lock);
}

/* ------------------------------------------------- programs left unprotected */

void divert_exclude_clear(void) {
    AcquireSRWLockExclusive(&g_exclude_lock);
    g_exclude_count = 0;
    ReleaseSRWLockExclusive(&g_exclude_lock);
}

bool divert_exclude_add(const wchar_t *exe) {
    bool ok = false;
    AcquireSRWLockExclusive(&g_exclude_lock);
    if (g_exclude_count < EXCLUDE_MAX && exe[0] && wcslen(exe) < MAX_PATH) {
        wcscpy(g_exclude[g_exclude_count++], exe);
        ok = true;
    }
    ReleaseSRWLockExclusive(&g_exclude_lock);
    return ok;
}

static bool process_excluded(DWORD pid) {
    wchar_t path[1024];
    DWORD n = 1024;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) {
        return false;
    }
    BOOL ok = QueryFullProcessImageNameW(p, 0, path, &n);
    CloseHandle(p);
    if (!ok) {
        return false;
    }
    const wchar_t *name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    bool found = false;
    AcquireSRWLockShared(&g_exclude_lock);
    for (int i = 0; i < g_exclude_count && !found; i++) {
        found = _wcsicmp(g_exclude[i], name) == 0;
    }
    ReleaseSRWLockShared(&g_exclude_lock);
    return found;
}

/* The program that owns a local port, or 0. */
static DWORD owner_of(bool tcp, bool v6, uint16_t port_n) {
    static void *table = NULL; /* only the packet thread comes here */
    static DWORD cap = 0;
    ULONG family = v6 ? AF_INET6 : AF_INET;
    for (int i = 0; i < 4; i++) {
        DWORD need = cap;
        DWORD rc = tcp ? GetExtendedTcpTable(table, &need, FALSE, family,
                                             TCP_TABLE_OWNER_PID_CONNECTIONS, 0)
                       : GetExtendedUdpTable(table, &need, FALSE, family, UDP_TABLE_OWNER_PID, 0);
        if (rc == NO_ERROR && table) {
            break;
        }
        if (rc != ERROR_INSUFFICIENT_BUFFER || i == 3) {
            return 0;
        }
        free(table);
        cap = need + 4096;
        table = malloc(cap);
        if (!table) {
            cap = 0;
            return 0;
        }
    }
#define SEARCH(TABLE, STATE_OK)                                          \
    do {                                                                 \
        const TABLE *t = table;                                          \
        for (DWORD i = 0; i < t->dwNumEntries; i++) {                    \
            if ((uint16_t)t->table[i].dwLocalPort == port_n && (STATE_OK)) { \
                return t->table[i].dwOwningPid;                          \
            }                                                            \
        }                                                                \
    } while (0)
    if (tcp && v6) {
        SEARCH(MIB_TCP6TABLE_OWNER_PID, t->table[i].dwState == MIB_TCP_STATE_SYN_SENT);
    } else if (tcp) {
        SEARCH(MIB_TCPTABLE_OWNER_PID, t->table[i].dwState == MIB_TCP_STATE_SYN_SENT);
    } else if (v6) {
        SEARCH(MIB_UDP6TABLE_OWNER_PID, true);
    } else {
        SEARCH(MIB_UDPTABLE_OWNER_PID, true);
    }
#undef SEARCH
    return 0;
}

static bool excluded(bool tcp, bool v6, uint16_t port_n) {
    AcquireSRWLockShared(&g_exclude_lock);
    int n = g_exclude_count;
    ReleaseSRWLockShared(&g_exclude_lock);
    if (n == 0) {
        return false;
    }
    DWORD pid = owner_of(tcp, v6, port_n);
    if (!pid && !v6) {
        pid = owner_of(tcp, true, port_n); /* an IPv6 socket that also speaks IPv4 */
    }
    return pid && process_excluded(pid);
}

/* ----------------------------------------------------------------- packets */

struct packet {
    WINDIVERT_IPHDR *ip;
    WINDIVERT_IPV6HDR *ip6;
    WINDIVERT_TCPHDR *tcp;
    WINDIVERT_UDPHDR *udp;
    uint8_t *data;
    UINT data_len;
};

enum verdict { V_PASS, V_DROP, V_CHANGED };

static void packet_addrs(const struct packet *p, uint8_t src[16], uint8_t dst[16]) {
    memset(src, 0, 16);
    memset(dst, 0, 16);
    if (p->ip6) {
        memcpy(src, p->ip6->SrcAddr, 16);
        memcpy(dst, p->ip6->DstAddr, 16);
    } else {
        memcpy(src, &p->ip->SrcAddr, 4);
        memcpy(dst, &p->ip->DstAddr, 4);
    }
}

/* Send it back up the stack with sender and receiver exchanged. */
static void turn_around(struct packet *p, WINDIVERT_ADDRESS *addr) {
    if (p->ip6) {
        uint8_t t[16];
        memcpy(t, p->ip6->SrcAddr, 16);
        memcpy(p->ip6->SrcAddr, p->ip6->DstAddr, 16);
        memcpy(p->ip6->DstAddr, t, 16);
    } else {
        UINT32 t = p->ip->SrcAddr;
        p->ip->SrcAddr = p->ip->DstAddr;
        p->ip->DstAddr = t;
    }
    addr->Outbound = 0;
}

static enum verdict on_tcp(struct packet *p, WINDIVERT_ADDRESS *addr) {
    if (!addr->Outbound) {
        return V_DROP; /* someone on the network knocking at the engine's port */
    }
    uint8_t src[16];
    uint8_t dst[16];
    packet_addrs(p, src, dst);
    enum verdict v = V_PASS;

    if (p->tcp->SrcPort == g_relay_port_n) { /* engine -> program */
        AcquireSRWLockShared(&g_lock);
        struct flow *f = find_flow(src, dst, p->tcp->DstPort);
        if (f) {
            p->tcp->SrcPort = f->server_port;
            v = V_CHANGED;
        } else {
            v = V_DROP;
        }
        ReleaseSRWLockShared(&g_lock);
        if (v == V_CHANGED) {
            turn_around(p, addr);
        }
        return v;
    }

    bool opening = p->tcp->Syn && !p->tcp->Ack;
    AcquireSRWLockShared(&g_lock);
    struct flow *f = find_flow(src, dst, p->tcp->SrcPort);
    bool known = f && f->server_port == p->tcp->DstPort && !(opening && f->done_ms);
    bool other = f && f->server_port != p->tcp->DstPort && !f->done_ms;
    ReleaseSRWLockShared(&g_lock);

    if (!known) {
        /* Connections older than the engine are left as they are. */
        if (!opening || other || g_blocked || excluded(true, p->ip6 != NULL, p->tcp->SrcPort)) {
            return V_PASS;
        }
        uint64_t now = plat_now_ms();
        AcquireSRWLockExclusive(&g_lock);
        f = find_flow(src, dst, p->tcp->SrcPort);
        if (!f && g_flow_count < FLOWS_MAX && (f = calloc(1, sizeof(*f))) != NULL) {
            unsigned b = bucket_of(src, dst, p->tcp->SrcPort);
            memcpy(f->app, src, 16);
            memcpy(f->server, dst, 16);
            f->app_port = p->tcp->SrcPort;
            f->v6 = p->ip6 != NULL;
            f->next = g_flows[b];
            g_flows[b] = f;
            g_flow_count++;
        }
        if (f) {
            f->server_port = p->tcp->DstPort;
            f->taken = false;
            f->born_ms = now;
            f->done_ms = 0;
            if (g_new++ == 0) {
                g_first_new_ms = now;
            }
            if (g_taken == 0 && g_new >= BLOCKED_AFTER && now - g_first_new_ms > BLOCKED_MS) {
                g_blocked = true;
                collect_flows(now, true);
                f = NULL;
                plat_log("a firewall blocks redirected connections, letting them pass");
            }
        }
        ReleaseSRWLockExclusive(&g_lock);
        if (!f) {
            return V_PASS;
        }
    }
    p->tcp->DstPort = g_relay_port_n;
    turn_around(p, addr);
    return V_CHANGED;
}

static void from_packet(const struct packet *p, bool source, union addr *out) {
    memset(out, 0, sizeof(*out));
    uint16_t port = source ? p->udp->SrcPort : p->udp->DstPort;
    if (p->ip6) {
        out->in6.sin6_family = AF_INET6;
        out->in6.sin6_port = port;
        memcpy(&out->in6.sin6_addr, source ? p->ip6->SrcAddr : p->ip6->DstAddr, 16);
    } else {
        out->in.sin_family = AF_INET;
        out->in.sin_port = port;
        memcpy(&out->in.sin_addr, source ? &p->ip->SrcAddr : &p->ip->DstAddr, 4);
    }
}

size_t divert_build_udp(uint8_t *out, size_t cap, const union addr *from, const union addr *to,
                        const uint8_t *data, size_t len) {
    bool v6 = from->sa.sa_family == AF_INET6;
    size_t ip_len = v6 ? sizeof(WINDIVERT_IPV6HDR) : sizeof(WINDIVERT_IPHDR);
    size_t udp_len = sizeof(WINDIVERT_UDPHDR) + len;
    size_t total = ip_len + udp_len;
    if (total > cap || total > 65535 || from->sa.sa_family != to->sa.sa_family) {
        return 0;
    }
    memset(out, 0, ip_len + sizeof(WINDIVERT_UDPHDR));
    WINDIVERT_UDPHDR *udp = (WINDIVERT_UDPHDR *)(out + ip_len);
    if (v6) {
        WINDIVERT_IPV6HDR *ip = (WINDIVERT_IPV6HDR *)out;
        ip->Version = 6;
        ip->Length = htons((uint16_t)udp_len);
        ip->NextHdr = IPPROTO_UDP;
        ip->HopLimit = 64;
        memcpy(ip->SrcAddr, &from->in6.sin6_addr, 16);
        memcpy(ip->DstAddr, &to->in6.sin6_addr, 16);
        udp->SrcPort = from->in6.sin6_port;
        udp->DstPort = to->in6.sin6_port;
    } else {
        WINDIVERT_IPHDR *ip = (WINDIVERT_IPHDR *)out;
        ip->Version = 4;
        ip->HdrLength = sizeof(WINDIVERT_IPHDR) / 4;
        ip->Length = htons((uint16_t)total);
        ip->TTL = 64;
        ip->Protocol = IPPROTO_UDP;
        memcpy(&ip->SrcAddr, &from->in.sin_addr, 4);
        memcpy(&ip->DstAddr, &to->in.sin_addr, 4);
        udp->SrcPort = from->in.sin_port;
        udp->DstPort = to->in.sin_port;
    }
    udp->Length = htons((uint16_t)udp_len);
    memcpy(out + ip_len + sizeof(WINDIVERT_UDPHDR), data, len);
    WinDivertHelperCalcChecksums(out, (UINT)total, NULL, 0);
    return total;
}

/* Hand a UDP answer to a program, as if [from] had sent it. */
static void inject_udp(const union addr *from, const union addr *to, uint32_t if_idx,
                       uint32_t sub_if_idx, const uint8_t *data, size_t len) {
    uint8_t buf[4096 + 64];
    size_t n = divert_build_udp(buf, sizeof(buf), from, to, data, len);
    if (n == 0 || g_handle == INVALID_HANDLE_VALUE) {
        return;
    }
    WINDIVERT_ADDRESS a;
    memset(&a, 0, sizeof(a));
    a.Layer = WINDIVERT_LAYER_NETWORK;
    a.Outbound = 0;
    a.IPv6 = from->sa.sa_family == AF_INET6;
    a.IPChecksum = 1;
    a.UDPChecksum = 1;
    a.Network.IfIdx = if_idx;
    a.Network.SubIfIdx = sub_if_idx;
    WinDivertSend(g_handle, buf, (UINT)n, NULL, &a);
}

void divert_dns_reply(const struct dns_client *to, const uint8_t *msg, size_t len) {
    inject_udp(&to->to, &to->from, to->if_idx, to->sub_if_idx, msg, len);
}

static enum verdict on_udp(struct packet *p, WINDIVERT_ADDRESS *addr) {
    if (!p->data || p->data_len == 0) {
        return V_PASS;
    }
    struct dns_client who;
    from_packet(p, true, &who.from);
    from_packet(p, false, &who.to);
    who.if_idx = addr->Network.IfIdx;
    who.sub_if_idx = addr->Network.SubIfIdx;

    if (addr_port(&who.to) == 53) {
        if (p->data_len < 12 || p->data_len > 1232) {
            return V_PASS;
        }
        dns_submit(&who, p->data, p->data_len);
        return V_DROP;
    }
    /* Only a new QUIC connection starts with this bit; a VPN on the same port
     * and QUIC connections older than the engine do not have it. */
    if (!(p->data[0] & 0x80) || excluded(false, p->ip6 != NULL, p->udp->SrcPort)) {
        return V_PASS;
    }
    uint8_t vn[128];
    size_t n = quic_build_version_negotiation(p->data, p->data_len, vn, sizeof(vn));
    if (n > 0) {
        /* Tell the program at once, so that it switches to TCP without waiting. */
        inject_udp(&who.to, &who.from, who.if_idx, who.sub_if_idx, vn, n);
    }
    return V_DROP;
}

static DWORD WINAPI run(LPVOID arg) {
    (void)arg;
    uint8_t *buf = malloc(BATCH_BYTES);
    static WINDIVERT_ADDRESS addrs[BATCH];
    uint64_t last_gc = plat_now_ms();
    int errors = 0;
    while (buf) {
        UINT got = 0;
        UINT addr_len = sizeof(addrs);
        if (!WinDivertRecvEx(g_handle, buf, BATCH_BYTES, &got, 0, addrs, &addr_len, NULL)) {
            DWORD e = GetLastError();
            if (e == ERROR_NO_DATA || e == ERROR_INVALID_HANDLE || ++errors > 100) {
                break;
            }
            continue;
        }
        errors = 0;
        uint8_t *in = buf;
        UINT left = got;
        size_t out = 0;
        UINT count = 0;
        for (UINT i = 0; i < addr_len / sizeof(WINDIVERT_ADDRESS) && left > 0; i++) {
            struct packet p;
            memset(&p, 0, sizeof(p));
            PVOID next = NULL;
            UINT next_len = 0;
            WinDivertHelperParsePacket(in, left, &p.ip, &p.ip6, NULL, NULL, NULL, &p.tcp, &p.udp,
                                       (PVOID *)&p.data, &p.data_len, &next, &next_len);
            UINT len = next ? left - next_len : left;
            WINDIVERT_ADDRESS a = addrs[i];
            enum verdict v = V_PASS;
            if ((p.ip || p.ip6) && p.tcp) {
                v = on_tcp(&p, &a);
            } else if ((p.ip || p.ip6) && p.udp) {
                v = on_udp(&p, &a);
            }
            if (v == V_CHANGED) {
                WinDivertHelperCalcChecksums(in, len, &a, 0);
            }
            if (v != V_DROP) {
                memmove(buf + out, in, len);
                out += len;
                addrs[count++] = a;
            }
            in += len;
            left -= len;
        }
        if (count > 0) {
            WinDivertSendEx(g_handle, buf, (UINT)out, NULL, 0, addrs,
                            count * (UINT)sizeof(WINDIVERT_ADDRESS), NULL);
        }
        uint64_t now = plat_now_ms();
        if (now - last_gc > GC_EVERY_MS) {
            AcquireSRWLockExclusive(&g_lock);
            collect_flows(now, false);
            ReleaseSRWLockExclusive(&g_lock);
            last_gc = now;
        }
    }
    free(buf);
    return 0;
}

void divert_keep_dns_tcp(bool keep) {
    g_keep_dns_tcp = keep;
}

unsigned long divert_start(void) {
    char filter[2048];
    if (!divert_build_filter(filter, sizeof(filter), loop_relay_port(), !g_keep_dns_tcp)) {
        return ERROR_INVALID_PARAMETER;
    }
    g_relay_port_n = htons((uint16_t)loop_relay_port());
    g_blocked = false;
    g_new = 0;
    g_taken = 0;
    g_handle = WinDivertOpen(filter, WINDIVERT_LAYER_NETWORK, 0, 0);
    if (g_handle == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        return e ? e : ERROR_GEN_FAILURE;
    }
    WinDivertSetParam(g_handle, WINDIVERT_PARAM_QUEUE_LENGTH, WINDIVERT_PARAM_QUEUE_LENGTH_MAX);
    WinDivertSetParam(g_handle, WINDIVERT_PARAM_QUEUE_TIME, WINDIVERT_PARAM_QUEUE_TIME_DEFAULT);
    WinDivertSetParam(g_handle, WINDIVERT_PARAM_QUEUE_SIZE, WINDIVERT_PARAM_QUEUE_SIZE_MAX);
    g_thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (!g_thread) {
        DWORD e = GetLastError();
        WinDivertClose(g_handle);
        g_handle = INVALID_HANDLE_VALUE;
        return e ? e : ERROR_GEN_FAILURE;
    }
    SetThreadPriority(g_thread, THREAD_PRIORITY_ABOVE_NORMAL);
    return 0;
}

void divert_stop(void) {
    if (g_handle == INVALID_HANDLE_VALUE) {
        return;
    }
    WinDivertShutdown(g_handle, WINDIVERT_SHUTDOWN_RECV);
    if (g_thread) {
        WaitForSingleObject(g_thread, 5000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    WinDivertClose(g_handle);
    g_handle = INVALID_HANDLE_VALUE;
    AcquireSRWLockExclusive(&g_lock);
    collect_flows(0, true);
    ReleaseSRWLockExclusive(&g_lock);
}

bool divert_running(void) {
    return g_handle != INVALID_HANDLE_VALUE && g_thread &&
           WaitForSingleObject(g_thread, 0) == WAIT_TIMEOUT;
}

bool divert_blocked(void) {
    return g_blocked;
}
