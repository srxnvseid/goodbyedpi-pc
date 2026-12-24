#include "loop.h"
#include "dns.h"
#include "plat.h"
#include "relay.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "wepoll.h"

#define MAX_EVENTS 128
#define TICK_MS    200ULL
#define SWEEP_MS   1000ULL

struct defer_item {
    struct defer_item *next;
};

static HANDLE g_epoll = NULL;
static HANDLE g_thread = NULL;
static bool g_stop = false;
static bool g_running = false;
static struct defer_item *g_defer_head = NULL;

static struct ev_node g_socks = {.fd = -1};
static struct ev_node g_relay4 = {.fd = -1};
static struct ev_node g_relay6 = {.fd = -1};
static struct ev_node g_wake = {.fd = -1};
static union addr g_wake_addr;
static int g_socks_port = 0;
static int g_relay_port = 0;

static int ctl(int op, struct ev_node *node, uint32_t events) {
    if (!g_epoll || !node || node->fd < 0) {
        return -1;
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = events;
    ev.data.ptr = node;
    return epoll_ctl(g_epoll, op, (SOCKET)node->fd, &ev);
}

int loop_add_fd(struct ev_node *node, uint32_t events) {
    return ctl(EPOLL_CTL_ADD, node, events);
}

int loop_mod_fd(struct ev_node *node, uint32_t events) {
    return ctl(EPOLL_CTL_MOD, node, events);
}

void loop_del_fd(int fd) {
    if (g_epoll && fd >= 0) {
        struct epoll_event ev;
        memset(&ev, 0, sizeof(ev));
        epoll_ctl(g_epoll, EPOLL_CTL_DEL, (SOCKET)fd, &ev);
    }
}

/* Events of this round may still point at the memory: free it afterwards. */
void loop_defer_free(void *ptr) {
    struct defer_item *item = ptr;
    if (item) {
        item->next = g_defer_head;
        g_defer_head = item;
    }
}

static void flush_deferred(void) {
    while (g_defer_head) {
        struct defer_item *next = g_defer_head->next;
        free(g_defer_head);
        g_defer_head = next;
    }
}

static void on_listen(struct ev_node *node, uint32_t events) {
    (void)events;
    for (;;) {
        union addr peer;
        int n = sizeof(peer);
        memset(&peer, 0, sizeof(peer));
        SOCKET s = accept((SOCKET)node->fd, &peer.sa, &n);
        if (s == INVALID_SOCKET) {
            return;
        }
        SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
        u_long on = 1;
        ioctlsocket(s, FIONBIO, &on);
        if (node == &g_socks) {
            relay_accept_socks((int)s);
        } else {
            union addr local;
            int ln = sizeof(local);
            memset(&local, 0, sizeof(local));
            getsockname(s, &local.sa, &ln);
            relay_accept_redirected((int)s, &peer, &local);
        }
    }
}

static void on_wake(struct ev_node *node, uint32_t events) {
    (void)events;
    char buf[64];
    union addr from;
    while (sock_recvfrom(node->fd, buf, sizeof(buf), &from) > 0) {
    }
    dns_drain();
}

void loop_wake(void) {
    int fd = g_wake.fd;
    if (fd >= 0) {
        sock_sendto(fd, "w", 1, &g_wake_addr);
    }
}

static bool listen_on(struct ev_node *node, int family, bool loopback, int *port) {
    union addr a;
    memset(&a, 0, sizeof(a));
    a.sa.sa_family = (ADDRESS_FAMILY)family;
    if (family == AF_INET6) {
        a.in6.sin6_port = htons((uint16_t)*port);
    } else {
        a.in.sin_port = htons((uint16_t)*port);
        a.in.sin_addr.s_addr = htonl(loopback ? INADDR_LOOPBACK : INADDR_ANY);
    }
    int fd = sock_open(family, SOCK_STREAM);
    if (fd < 0) {
        return false;
    }
    /* Nobody else may take the port over while the engine runs. */
    BOOL one = TRUE;
    setsockopt((SOCKET)fd, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof(one));
    int n = sizeof(a);
    if (bind((SOCKET)fd, &a.sa, addr_socklen(&a)) != 0 || listen((SOCKET)fd, SOMAXCONN) != 0 ||
        getsockname((SOCKET)fd, &a.sa, &n) != 0) {
        sock_close(fd);
        return false;
    }
    *port = addr_port(&a);
    node->fd = fd;
    node->on_event = on_listen;
    return loop_add_fd(node, EPOLLIN) == 0;
}

static bool open_wake(void) {
    int fd = sock_open(AF_INET, SOCK_DGRAM);
    if (fd < 0) {
        return false;
    }
    memset(&g_wake_addr, 0, sizeof(g_wake_addr));
    g_wake_addr.in.sin_family = AF_INET;
    g_wake_addr.in.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int n = sizeof(g_wake_addr);
    if (bind((SOCKET)fd, &g_wake_addr.sa, sizeof(g_wake_addr.in)) != 0 ||
        getsockname((SOCKET)fd, &g_wake_addr.sa, &n) != 0) {
        sock_close(fd);
        return false;
    }
    g_wake.fd = fd;
    g_wake.on_event = on_wake;
    return loop_add_fd(&g_wake, EPOLLIN) == 0;
}

static void close_node(struct ev_node *node) {
    if (node->fd >= 0) {
        int fd = node->fd;
        node->fd = -1;
        loop_del_fd(fd);
        sock_close(fd);
    }
}

static void close_all(void) {
    close_node(&g_socks);
    close_node(&g_relay4);
    close_node(&g_relay6);
    close_node(&g_wake);
    if (g_epoll) {
        epoll_close(g_epoll);
        g_epoll = NULL;
    }
}

static DWORD WINAPI run(LPVOID arg) {
    (void)arg;
    struct epoll_event events[MAX_EVENTS];
    uint64_t last_sweep = plat_now_ms();
    uint64_t last_tick = last_sweep;

    while (!__atomic_load_n(&g_stop, __ATOMIC_ACQUIRE)) {
        int n = epoll_wait(g_epoll, events, MAX_EVENTS, (int)TICK_MS);
        if (n < 0) {
            plat_log("event loop failed, error %lu", GetLastError());
            break;
        }
        for (int i = 0; i < n; i++) {
            struct ev_node *node = events[i].data.ptr;
            if (node && node->fd >= 0) {
                node->on_event(node, events[i].events);
            }
        }
        flush_deferred();

        uint64_t now = plat_now_ms();
        if (now - last_tick >= TICK_MS) {
            relay_tick();
            dns_tick(now);
            last_tick = now;
        }
        if (now - last_sweep >= SWEEP_MS) {
            relay_sweep(now);
            flush_deferred();
            last_sweep = now;
        }
    }

    relay_close_all();
    dns_close_all();
    flush_deferred();
    __atomic_store_n(&g_running, false, __ATOMIC_RELEASE);
    return 0;
}

bool loop_start(void) {
    if (g_thread) {
        return false;
    }
    g_stop = false;
    g_epoll = epoll_create1(0);
    if (!g_epoll) {
        return false;
    }
    g_socks_port = 0;
    g_relay_port = 0;
    /* IPv6 can be switched off in Windows; the engine then runs without it. */
    if (!open_wake() || !listen_on(&g_socks, AF_INET, true, &g_socks_port) ||
        !listen_on(&g_relay4, AF_INET, false, &g_relay_port)) {
        close_all();
        return false;
    }
    listen_on(&g_relay6, AF_INET6, false, &g_relay_port);

    g_running = true;
    g_thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (!g_thread) {
        g_running = false;
        close_all();
        return false;
    }
    return true;
}

void loop_stop(void) {
    if (!g_thread) {
        return;
    }
    __atomic_store_n(&g_stop, true, __ATOMIC_RELEASE);
    loop_wake();
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    g_thread = NULL;
    close_all();
}

bool loop_running(void) {
    return __atomic_load_n(&g_running, __ATOMIC_ACQUIRE);
}

int loop_socks_port(void) {
    return g_socks_port;
}

int loop_relay_port(void) {
    return g_relay_port;
}
