#include <assert.h>
#include <stdio.h>
#include "../kernel/drivers/storage/nvme_queue_contract.h"

int main(void) {
    uint16_t cid = larativa_nvme_next_command_id(0u);
    assert(cid == 1u);
    assert(larativa_nvme_completion_matches(cid, 1u, 32u, 1u, 1u, 0u));
    assert(!larativa_nvme_completion_matches(cid, 1u, 32u, 2u, 1u, 0u));
    assert(!larativa_nvme_completion_matches(cid, 1u, 32u, 1u, 0u, 0u));
    assert(!larativa_nvme_completion_matches(cid, 1u, 32u, 1u, 1u, 32u));
    assert(larativa_nvme_next_command_id(65535u) == 1u);
    assert(!larativa_nvme_completion_matches(0u, 1u, 32u, 0u, 1u, 0u));
    assert(larativa_nvme_cap_to_timeout_us(0u) == 500000ULL);
    assert(larativa_nvme_cap_to_timeout_us(1u) == 500000ULL);
    assert(larativa_nvme_cap_to_timeout_us(0xFFu) == 127500000ULL);
    assert(!larativa_nvme_deadline_expired(100u, 109u, 10u));
    assert(larativa_nvme_deadline_expired(100u, 110u, 10u));
    assert(larativa_nvme_deadline_expired(UINT64_MAX - 5u, 4u, 10u));
    assert(!larativa_nvme_poll_limit_reached(0u, 100u));
    assert(!larativa_nvme_poll_limit_reached(99u, 100u));
    assert(larativa_nvme_poll_limit_reached(100u, 100u));
    assert(larativa_nvme_poll_limit_reached(1u, 0u));
    puts("PASS: NVMe CID validation, CAP.TO conversion, wrap-safe deadlines and stalled-clock poll limits");
    return 0;
}
