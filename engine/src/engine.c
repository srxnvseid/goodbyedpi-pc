#include "engine.h"
#include "config.h"
#include "divert.h"
#include "dns.h"
#include "dnsfb.h"
#include "guard.h"
#include "loop.h"
#include "netinfo.h"
#include "plat.h"
#include "relay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static bool g_use_divert = true;
static bool g_on = false;
static uint64_t g_since_ms = 0;
static HANDLE g_owner = NULL;

void engine_without_divert(void) {
    g_use_divert = false;
}

/* Value of " key=" in a request, or NULL. Values have no spaces. */
static bool arg(const char *line, const char *key, char *out, size_t cap) {
    size_t k = strlen(key);
    for (const char *p = line; (p = strchr(p, ' ')) != NULL;) {
        p++;
        if (strncmp(p, key, k) == 0 && p[k] == '=') {
            size_t n = strcspn(p + k + 1, " ");
            if (n == 0 || n >= cap) {
                return false;
            }
            memcpy(out, p + k + 1, n);
            out[n] = '\0';
            return true;
        }
    }
    return false;
}

static int num(const char *line, const char *key, int lo, int hi, int fallback) {
    char v[16];
    if (!arg(line, key, v, sizeof(v))) {
        return fallback;
    }
    char *end = NULL;
    long n = strtol(v, &end, 10);
    return *end == '\0' && n >= lo && n <= hi ? (int)n : fallback;
}

static struct engine_profile read_profile(const char *line) {
    return (struct engine_profile){
        .split_pos = num(line, "split", 1, 64, GDPI_SPLIT_POS),
        .fake_on = num(line, "fake", 0, 1, 1),
        .fake_ttl = num(line, "ttl", 1, 64, GDPI_FAKE_TTL),
        .disorder = num(line, "disorder", 0, 1, 1),
        .tlsrec = num(line, "tlsrec", 0, 1, 1),
        .host_split = num(line, "host", 0, 1, 1),
        .vary = num(line, "vary", 0, 1, 1)
    };
}

static struct engine_dns read_dns(const char *line) {
    struct engine_dns d = {
        .ipv6 = num(line, "ipv6", 0, 1, 1),
        .enc_port = num(line, "enc", 0, 65535, 0),
        .dns4_port = num(line, "dns4port", 1, 65535, GDPI_DNS_PORT),
        .dns6_port = num(line, "dns6port", 1, 65535, GDPI_DNS_PORT)
    };
    if (!arg(line, "dns4", d.dns4, sizeof(d.dns4))) {
        strcpy(d.dns4, GDPI_DNS4);
    }
    if (!arg(line, "dns6", d.dns6, sizeof(d.dns6))) {
        strcpy(d.dns6, GDPI_DNS6);
    }
    return d;
}

static void forget_owner(void) {
    if (g_owner) {
        CloseHandle(g_owner);
        g_owner = NULL;
    }
}

bool engine_owner_gone(void) {
    return g_owner && WaitForSingleObject(g_owner, 0) == WAIT_OBJECT_0;
}

void engine_shutdown(void) {
    if (g_on) {
        loop_stop();
        /* Let the last packets of closing connections reach the programs. */
        Sleep(150);
        divert_stop();
        g_on = false;
        plat_log("stopped");
    }
    forget_owner();
}

static unsigned long start(const char *line) {
    engine_shutdown();
    if (!plat_sockets_init()) {
        return (unsigned long)WSAGetLastError();
    }
    struct engine_profile p = read_profile(line);
    struct engine_dns d = read_dns(line);
    relay_set_profile(&p);
    relay_set_ipv6(d.ipv6);
    relay_stats_reset();
    dns_set_upstream(&d);
    dns_set_reply(divert_dns_reply);

    struct netinfo net;
    netinfo_apply(&net);
    divert_keep_dns_tcp(strchr(net.suffixes, '.') != NULL);

    if (!loop_start()) {
        unsigned long e = (unsigned long)WSAGetLastError();
        plat_log("engine could not open its ports, error %lu", e);
        return e ? e : ERROR_GEN_FAILURE;
    }
    if (g_use_divert) {
        unsigned long e = divert_start();
        if (e) {
            plat_log("WinDivert did not start, error %lu", e);
            loop_stop();
            return e;
        }
    }
    int pid = num(line, "owner", 1, INT32_MAX, 0);
    if (pid) {
        g_owner = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
    }
    g_on = true;
    g_since_ms = plat_now_ms();
    plat_log("started");
    return 0;
}

static void status(char *reply, size_t cap) {
    int st[RS_COUNT];
    relay_stats(st);
    bool alive = g_on && loop_running() && (!g_use_divert || divert_running());
    snprintf(reply, cap,
             "{\"on\":%s,\"alive\":%s,\"socks\":%d,\"own_first\":%d,\"own_last\":%d,"
             "\"uptime_ms\":%llu,\"decoy\":%d,\"dns_backup\":%s,\"blocked\":%s,"
             "\"stats\":[%d,%d,%d,%d,%d,%d,%d,%d,%d]}",
             g_on ? "true" : "false", alive ? "true" : "false", g_on ? loop_socks_port() : 0,
             OWN_PORT_FIRST, OWN_PORT_LAST,
             (unsigned long long)(g_on ? plat_now_ms() - g_since_ms : 0), guard_state(),
             dnsfb_primary_suspect() ? "true" : "false", divert_blocked() ? "true" : "false",
             st[0], st[1], st[2], st[3], st[4], st[5], st[6], guard_successes(), guard_failures());
}

/* Suffixes come from the network, so they are not trusted to be plain text. */
static void json_text(const char *in, char *out, size_t cap) {
    size_t n = 0;
    for (; *in && n + 1 < cap; in++) {
        unsigned char ch = (unsigned char)*in;
        out[n++] = ch < 0x20 || ch >= 0x7f || ch == '"' || ch == '\\' ? '?' : (char)ch;
    }
    out[n] = '\0';
}

static void network(char *reply, size_t cap) {
    struct netinfo n;
    char suffixes[256];
    netinfo_apply(&n);
    json_text(n.suffixes, suffixes, sizeof(suffixes));
    snprintf(reply, cap,
             "{\"online\":%s,\"ipv6\":%s,\"type\":\"%s\",\"gateway\":\"%s\",\"dns\":\"%s\","
             "\"suffixes\":\"%s\"}",
             n.online ? "true" : "false", n.ipv6 ? "true" : "false", n.type, n.gateway, n.dns,
             suffixes);
}

static bool exclude(const char *name) {
    wchar_t w[MAX_PATH];
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, w, MAX_PATH) > 0 &&
           divert_exclude_add(w);
}

void engine_command(char *line, char *reply, size_t cap) {
    line[strcspn(line, "\r\n")] = '\0';
    size_t n = strcspn(line, " ");
#define IS(word) (n == sizeof(word) - 1 && memcmp(line, word, n) == 0)
    snprintf(reply, cap, "ok");
    if (IS("status")) {
        status(reply, cap);
    } else if (IS("network")) {
        network(reply, cap);
    } else if (IS("log")) {
        plat_log_copy(reply, cap);
    } else if (IS("exclude")) {
        if (line[n] == '\0') {
            divert_exclude_clear();
        } else if (!exclude(line + n + 1)) {
            snprintf(reply, cap, "error %ld", ERROR_INVALID_PARAMETER);
        }
    } else if (IS("start")) {
        unsigned long e = start(line);
        if (e) {
            snprintf(reply, cap, "error %lu", e);
        }
    } else if (IS("stop")) {
        engine_shutdown();
    } else if (IS("profile")) {
        struct engine_profile p = read_profile(line);
        relay_set_profile(&p);
    } else if (IS("dns-down")) {
        dnsfb_hint_primary_dead();
    } else if (IS("dns-forget")) {
        dnsfb_reset();
    } else {
        snprintf(reply, cap, "error %ld", ERROR_INVALID_FUNCTION);
    }
#undef IS
}
