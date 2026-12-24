#ifndef GDPI_RND_H
#define GDPI_RND_H

#include <stddef.h>
#include <stdint.h>
#include <windows.h>

#include <bcrypt.h>

static inline void rnd_fill(uint8_t *p, size_t n) {
    BCryptGenRandom(NULL, p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
}

/* Number in [0, n); 0 when n is 0. The tiny bias does not matter here. */
static inline uint32_t rnd_below(uint32_t n) {
    uint32_t v = 0;
    rnd_fill((uint8_t *)&v, sizeof(v));
    return n ? v % n : 0;
}

#endif /* GDPI_RND_H */
