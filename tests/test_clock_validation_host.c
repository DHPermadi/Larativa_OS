#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/arch/x86_64/clock_validation_contract.h"

int main(void) {
#if defined(LARATIVA_CLOCK_VALIDATION_LONG)
    assert(LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS == 1500ULL);
    assert(LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US == 20000000ULL);
#else
    assert(LARATIVA_CLOCK_VALIDATION_REQUIRED_TICKS == 100ULL);
    assert(LARATIVA_CLOCK_VALIDATION_MAX_ELAPSED_US == 4000000ULL);
#endif
    assert(LARATIVA_CLOCK_VALIDATION_MAX_SPINS != 0u);
    assert(LARATIVA_CLOCK_VALIDATION_MAX_ATTEMPTS == 3u);
    assert(larativa_clock_validation_next_action(1u, true) == LARATIVA_CLOCK_ATTEMPT_ACCEPT);
    assert(larativa_clock_validation_next_action(1u, false) == LARATIVA_CLOCK_ATTEMPT_RETRY);
    assert(larativa_clock_validation_next_action(2u, false) == LARATIVA_CLOCK_ATTEMPT_RETRY);
    assert(larativa_clock_validation_next_action(3u, false) == LARATIVA_CLOCK_ATTEMPT_EXHAUSTED);
    assert(larativa_clock_validation_next_action(0u, false) == LARATIVA_CLOCK_ATTEMPT_RETRY);
    assert(larativa_clock_validation_expected_us(100u, 100u) == 1000000ULL);
    assert(larativa_clock_validation_expected_us(1500u, 100u) == 15000000ULL);
    assert(larativa_clock_validation_expected_us(1u, 0u) == 0u);
    puts("PASS: clock validation retry policy, boot/test windows and monotonic watchdog bounds.");
    return 0;
}
