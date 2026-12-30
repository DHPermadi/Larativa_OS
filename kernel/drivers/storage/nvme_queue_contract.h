#ifndef LARATIVA_NVME_QUEUE_CONTRACT_H
#define LARATIVA_NVME_QUEUE_CONTRACT_H

#include <stdbool.h>
#include <stdint.h>

/* CAP.TO uses 500 ms units. A zero field gets a documented 500 ms safety floor. */
static inline uint64_t larativa_nvme_cap_to_timeout_us(uint8_t timeout_units) {
    uint64_t units = timeout_units ? timeout_units : 1u;
    return units * 500000ULL;
}

/* Unsigned monotonic subtraction remains valid across uint64_t wraparound. */
static inline bool larativa_nvme_deadline_expired(uint64_t start_us,
                                                  uint64_t now_us,
                                                  uint64_t timeout_us) {
    return timeout_us != 0u && (uint64_t)(now_us - start_us) >= timeout_us;
}

/* Independent failsafe for a broken/stalled monotonic clock source. */
static inline bool larativa_nvme_poll_limit_reached(uint64_t polls, uint64_t limit) {
    return limit == 0u || polls >= limit;
}

static inline uint16_t larativa_nvme_next_command_id(uint16_t previous) {
    uint16_t next = (uint16_t)(previous + 1u);
    return next == 0u ? 1u : next;
}

static inline bool larativa_nvme_completion_matches(uint16_t expected_cid,
                                                      uint16_t expected_sqid,
                                                      uint16_t expected_depth,
                                                      uint16_t completion_cid,
                                                      uint16_t completion_sqid,
                                                      uint16_t completion_sq_head) {
    return expected_cid != 0u && expected_depth >= 2u &&
           completion_cid == expected_cid && completion_sqid == expected_sqid &&
           completion_sq_head < expected_depth;
}

#endif
