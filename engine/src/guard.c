#include "guard.h"

static int g_state = GUARD_FAKE_ACTIVE;
static int g_successes = 0;
static int g_failures = 0;
static int g_streak = 0;

void guard_reset(bool fake_on) {
    __atomic_store_n(&g_successes, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_failures, 0, __ATOMIC_RELAXED);
    g_streak = 0;
    __atomic_store_n(&g_state, fake_on ? GUARD_FAKE_ACTIVE : GUARD_FAKE_OFF_USER, __ATOMIC_RELAXED);
}

bool guard_fake_allowed(void) {
    return guard_state() == GUARD_FAKE_ACTIVE;
}

void guard_report(bool success) {
    if (!guard_fake_allowed()) {
        return;
    }
    if (success) {
        __atomic_add_fetch(&g_successes, 1, __ATOMIC_RELAXED);
        g_streak = 0;
        return;
    }
    __atomic_add_fetch(&g_failures, 1, __ATOMIC_RELAXED);
    g_streak++;
    if ((guard_successes() == 0 && g_streak >= GUARD_FAIL_FIRST) || g_streak >= GUARD_FAIL_STREAK) {
        __atomic_store_n(&g_state, GUARD_FAKE_OFF_AUTO, __ATOMIC_RELAXED);
    }
}

int guard_state(void) {
    return __atomic_load_n(&g_state, __ATOMIC_RELAXED);
}

int guard_successes(void) {
    return __atomic_load_n(&g_successes, __ATOMIC_RELAXED);
}

int guard_failures(void) {
    return __atomic_load_n(&g_failures, __ATOMIC_RELAXED);
}
