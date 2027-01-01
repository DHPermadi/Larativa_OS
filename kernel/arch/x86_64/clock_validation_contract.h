#ifndef LARATIVA_CLOCK_VALIDATION_CONTRACT_H
#define LARATIVA_CLOCK_VALIDATION_CONTRACT_H

#include <stdbool.h>
#include <stdint.h>

/* Normal boot keeps the NVMe trust gate short. Dedicated QEMU clock tests opt
 * into the longer observation window to exercise many 24-bit PM-timer wraps. */
#if defined(LARATIVA_CLOCK_VALIDATION_LONG)
#define LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS 1500ULL
#define LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US 20000000ULL
#define LARATIVA_CLOCK_VALIDATION_LABEL "15-second test"
#else
#define LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS 100ULL
#define LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US 4000000ULL
#define LARATIVA_CLOCK_VALIDATION_LABEL "1-second boot"
#endif

/* Transient host/virtual-timer scheduling jitter can skew one short sample.
 * Retry independent measurement windows up to three times before rejecting
 * the clock and keeping NVMe disabled. Each attempt remains independently
 * bounded by a monotonic deadline and a spin ceiling. */
#define LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS 3u

/* A stopped/missing clock must not turn the boot-time trust gate into an
 * unbounded wait. The monotonic deadline is primary; this is the last resort
 * when the clock itself cannot advance or be sampled. */
#define LARATIVA_CLOCK_VALIDATION_MAX_SPINS 300000000ULL
#define LARATIVA_CLOCK_VALIDATION_POLL_MASK 0x3FFULL

typedef enum {
    LARATIVA_CLOCK_ATTEMPT_ACCEPT = 0,
    LARATIVA_CLOCK_ATTEMPT_RETRY,
    LARATIVA_CLOCK_ATTEMPT_EXHAUSTED
} larativa_clock_attempt_action_t;

static inline larativa_clock_attempt_action_t
larativa_clock_validation_next_action(uint32_t completed_attempts, bool matched) {
    if (matched) return LARATIVA_CLOCK_ATTEMPT_ACCEPT;
    if (completed_attempts < LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS)
        return LARATIVA_CLOCK_ATTEMPT_RETRY;
    return LARATIVA_CLOCK_ATTEMPT_EXHAUSTED;
}

static inline uint64_t larativa_clock_validation_expected_us(uint64_t ticks,
                                                               uint64_t ticks_per_second) {
    if (ticks_per_second == 0u || ticks > UINT64_MAX / 1000000ULL) return 0u;
    return (ticks * 1000000ULL) / ticks_per_second;
}

#endif
