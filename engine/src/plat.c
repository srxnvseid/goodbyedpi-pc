#include "plat.h"
#include "rnd.h"

#include <mstcpip.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

uint64_t plat_now_ms(void) {
    return GetTickCount64();
}

void plat_sleep_us(unsigned us) {
    /* Sleep() rounds up to 1-15 ms; this timer keeps short waits short. */
    static __thread HANDLE timer = NULL;
    if (!timer) {
        timer = CreateWaitableTimerExW(NULL, NULL, 0x2 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    }
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)us * 10;
    if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) {
        WaitForSingleObject(timer, us / 1000 + 20);
    } else {
        Sleep(us / 1000 + 1);
    }
}

bool plat_sockets_init(void) {
    WSADATA w;
    return WSAStartup(MAKEWORD(2, 2), &w) == 0;
}

bool sock_would_block(void) {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINTR;
}

int sock_open(int family, int type) {
    SOCKET s = WSASocketW(family, type, 0, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) {
        return -1;
    }
    if (s > INT32_MAX) { /* handles are small numbers; never seen in practice */
        closesocket(s);
        return -1;
    }
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
    if (type == SOCK_DGRAM) {
        /* Without this an unreachable server makes the next recvfrom fail. */
        BOOL report = FALSE;
        DWORD n = 0;
        WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &report, sizeof(report),
                 NULL, 0, &n, NULL, NULL);
    }
    return (int)s;
}

int sock_open_own(int family, int type) {
    int fd = sock_open(family, type);
    if (fd < 0) {
        return -1;
    }
    union addr a;
    for (int i = 0; i < 64; i++) {
        uint16_t port = (uint16_t)(OWN_PORT_FIRST + rnd_below(OWN_PORT_LAST - OWN_PORT_FIRST + 1));
        memset(&a, 0, sizeof(a));
        if (family == AF_INET6) {
            a.in6.sin6_family = AF_INET6;
            a.in6.sin6_port = htons(port);
        } else {
            a.in.sin_family = AF_INET;
            a.in.sin_port = htons(port);
        }
        if (bind((SOCKET)fd, &a.sa, addr_socklen(&a)) == 0) {
            return fd;
        }
    }
    sock_close(fd);
    return -1;
}

void sock_close(int fd) {
    if (fd >= 0) {
        closesocket((SOCKET)fd);
    }
}

void sock_abort(int fd) {
    struct linger l = {.l_onoff = 1, .l_linger = 0};
    setsockopt((SOCKET)fd, SOL_SOCKET, SO_LINGER, (const char *)&l, sizeof(l));
    sock_close(fd);
}

void sock_nodelay(int fd) {
    int one = 1;
    setsockopt((SOCKET)fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
}

void sock_keepalive(int fd) {
    struct tcp_keepalive k = {.onoff = 1, .keepalivetime = 120000, .keepaliveinterval = 10000};
    DWORD n = 0;
    WSAIoctl((SOCKET)fd, SIO_KEEPALIVE_VALS, &k, sizeof(k), NULL, 0, &n, NULL, NULL);
}

int sock_connect(int fd, const union addr *to) {
    if (connect((SOCKET)fd, &to->sa, addr_socklen(to)) == 0) {
        return 0;
    }
    return WSAGetLastError() == WSAEWOULDBLOCK ? 1 : -1;
}

int sock_recv(int fd, void *buf, size_t len, int flags) {
    return recv((SOCKET)fd, buf, (int)len, flags);
}

int sock_send(int fd, const void *buf, size_t len) {
    return send((SOCKET)fd, buf, (int)len, 0);
}

int sock_sendto(int fd, const void *buf, size_t len, const union addr *to) {
    return sendto((SOCKET)fd, buf, (int)len, 0, &to->sa, addr_socklen(to));
}

int sock_recvfrom(int fd, void *buf, size_t len, union addr *from) {
    int n = sizeof(*from);
    memset(from, 0, sizeof(*from));
    return recvfrom((SOCKET)fd, buf, (int)len, 0, &from->sa, &n);
}

socklen_t addr_socklen(const union addr *a) {
    if (a->sa.sa_family == AF_INET) {
        return sizeof(struct sockaddr_in);
    }
    return a->sa.sa_family == AF_INET6 ? sizeof(struct sockaddr_in6) : 0;
}

bool addr_equal(const union addr *a, const union addr *b) {
    if (a->sa.sa_family != b->sa.sa_family) {
        return false;
    }
    if (a->sa.sa_family == AF_INET) {
        return a->in.sin_port == b->in.sin_port &&
               a->in.sin_addr.s_addr == b->in.sin_addr.s_addr;
    }
    return a->sa.sa_family == AF_INET6 && a->in6.sin6_port == b->in6.sin6_port &&
           memcmp(&a->in6.sin6_addr, &b->in6.sin6_addr, 16) == 0;
}

uint16_t addr_port(const union addr *a) {
    return ntohs(a->sa.sa_family == AF_INET6 ? a->in6.sin6_port : a->in.sin_port);
}

#define LOG_LINES 40
#define LOG_WIDTH 160

static SRWLOCK g_log_lock = SRWLOCK_INIT;
static char g_log[LOG_LINES][LOG_WIDTH];
static unsigned g_log_next = 0;

void plat_log(const char *fmt, ...) {
    char text[LOG_WIDTH - 12];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    SYSTEMTIME t;
    GetLocalTime(&t);
    AcquireSRWLockExclusive(&g_log_lock);
    snprintf(g_log[g_log_next++ % LOG_LINES], LOG_WIDTH, "%02u:%02u:%02u %s", t.wHour % 100u,
             t.wMinute % 100u, t.wSecond % 100u, text);
    ReleaseSRWLockExclusive(&g_log_lock);
}

size_t plat_log_copy(char *out, size_t cap) {
    size_t n = 0;
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    AcquireSRWLockShared(&g_log_lock);
    unsigned from = g_log_next > LOG_LINES ? g_log_next - LOG_LINES : 0;
    for (unsigned i = from; i < g_log_next; i++) {
        const char *line = g_log[i % LOG_LINES];
        size_t len = strlen(line);
        if (n + len + 2 > cap) {
            break;
        }
        memcpy(out + n, line, len);
        n += len;
        out[n++] = '\n';
        out[n] = '\0';
    }
    ReleaseSRWLockShared(&g_log_lock);
    return n;
}
