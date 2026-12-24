#include <assert.h>
#include <stdio.h>

#include "guard.h"

static void off_by_user(void) {
    guard_reset(false);
    assert(!guard_fake_allowed());
    assert(guard_state() == GUARD_FAKE_OFF_USER);
    guard_reset(true);
    assert(guard_fake_allowed());
}

static void disables_after_first_failures(void) {
    guard_reset(true);
    for (int i = 0; i < GUARD_FAIL_FIRST - 1; i++) {
        guard_report(false);
        assert(guard_fake_allowed());
    }
    guard_report(false);
    assert(!guard_fake_allowed());
    assert(guard_state() == GUARD_FAKE_OFF_AUTO);
    /* Reports after it is off change nothing. */
    guard_report(true);
    assert(guard_state() == GUARD_FAKE_OFF_AUTO);
}

static void success_resets_streak(void) {
    guard_reset(true);
    guard_report(true);
    for (int i = 0; i < GUARD_FAIL_STREAK - 1; i++) {
        guard_report(false);
    }
    assert(guard_fake_allowed());
    guard_report(true);
    for (int i = 0; i < GUARD_FAIL_STREAK - 1; i++) {
        guard_report(false);
    }
    assert(guard_fake_allowed());
    guard_report(false);
    assert(!guard_fake_allowed());
    assert(guard_successes() == 2);
}

int main(void) {
    off_by_user();
    disables_after_first_failures();
    success_resets_streak();
    printf("test_guard: OK\n");
    return 0;
}
