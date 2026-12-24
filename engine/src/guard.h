#ifndef GDPI_GUARD_H
#define GDPI_GUARD_H

#include <stdbool.h>

/*
 * Decoy safety guard.
 *
 * The decoy trick sends a decoy ClientHello from a cached file and then writes
 * the real bytes over it, so that the resend carries the real handshake. If
 * Windows, a driver or a security program copies the data on the way, the
 * *decoy* is sent to the server again and every HTTPS connection breaks.
 *
 * The guard switches the decoy off for the rest of the session when TLS
 * handshakes that used it keep failing (the client answers the server with an
 * alert or hangs up instead of continuing the handshake).
 * Split, disorder and TLS-record split keep working without the decoy.
 */

/* The numbers are the same as in the Android app. */
enum guard_state {
    GUARD_FAKE_ACTIVE = 0,
    GUARD_FAKE_OFF_AUTO = 2,
    GUARD_FAKE_OFF_USER = 3
};

/* Failures in a row (with no success yet) that switch the decoy off. */
#define GUARD_FAIL_FIRST  3
/* Failures in a row that switch the decoy off even after earlier successes. */
#define GUARD_FAIL_STREAK 5

/* Start a session. fake_on=false means the profile has no decoy. */
void guard_reset(bool fake_on);
bool guard_fake_allowed(void);
void guard_report(bool success);
int guard_state(void);
int guard_successes(void);
int guard_failures(void);

#endif /* GDPI_GUARD_H */
