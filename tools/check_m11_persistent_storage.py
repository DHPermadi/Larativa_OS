#!/usr/bin/env python3
"""Static checks for opt-in NVMe writes and block flush; no disk runtime claim."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
nvme = read("kernel/drivers/storage/nvme.c")
nvme_contract = read("kernel/drivers/storage/nvme_queue_contract.h")
nvmeh = read("kernel/drivers/storage/nvme.h")
block = read("kernel/storage/block.c")
blockh = read("kernel/storage/block.h")
test = read("tests/test_block_host.c")
larafs = read("kernel/fs/larafs.c")
larafs_test = read("tests/test_larafs_host.c")
checks = {
    "NVMe read/write/flush opcodes exist": all(x in nvme for x in ("NVME_OPC_READ", "NVME_OPC_WRITE", "NVME_OPC_FLUSH")),
    "NVMe write API is exposed": all(x in nvmeh for x in ("larativa_nvme_write_one", "larativa_nvme_flush", "larativa_nvme_set_write_enabled")),
    "NVMe remains read-only by default": "g_info.read_only = true" in nvme,
    "NVMe write permission requires explicit opt-in": "g_info.read_only = !enabled" in nvme and "if (!g_ready) return false" in nvme,
    "NVMe command IDs are unique per queue and encoded in CDW0": "next_command_id" in nvme and "(uint32_t)command_id << 16" in nvme,
    "NVMe completion CID, SQID and SQ head are validated": "larativa_nvme_completion_matches(command_id, queue->queue_id, queue->depth" in nvme and all(x in nvme_contract for x in ("completion_cid == expected_cid", "completion_sqid == expected_sqid", "completion_sq_head < expected_depth")),
    "NVMe timeout poisons queue and quarantines controller": "queue->poisoned = true" in nvme and "quarantine_controller(queue" in nvme and "g_ready = false" in nvme,
    "NVMe disables controller and revokes PCI bus mastering on quarantine": "NVME_REG_CC, cc & ~NVME_CC_ENABLE" in nvme and "command & ~(1u << 2)" in nvme,
    "NVMe uses private persistent DMA transfer buffer": "nvme-io-transfer-retained" in nvme and "g_io_transfer_phys" in nvme and "copy_memory(page_aligned_buffer, g_io_transfer_buffer" in nvme,
    "DMA validation does not confuse NX with DMA write permission": "NX is a CPU instruction-fetch permission" in nvme and "if (require_write && (page_flags & (1ULL << 63)))" not in nvme,
    "DMA buffers are aligned and bounds checked": all(x in nvme for x in ("page_aligned_buffer", "lba >= g_info.namespace_blocks", "(1ULL << 1)", "LARATIVA_PAGE_SIZE")),
    "block API exposes opt-in write and flush": all(x in blockh for x in ("larativa_block_set_write_enabled", "larativa_block_write_bytes", "larativa_block_flush")),
    "block partial writes use read-modify-write": "larativa_nvme_read_one" in block and "larativa_nvme_write_one" in block,
    "block writes issue durable flush": "larativa_nvme_flush" in block,
    "host tests cover default-deny and bounded writes": all(x in test for x in ("larativa_block_set_write_enabled", "default deny", "larativa_block_write_bytes", "flush")),
    "LARAFS limits writes to existing file bytes without changing metadata": all(x in larafs for x in ("larativa_larafs_write", "extent_start_block", "larativa_block_write_bytes", "length > available")),
    "LARAFS reports bounded write mode and tests reject EOF overrun": "existing-file in-place writes enabled" in larafs and "persistent in-place write beyond EOF was not rejected" in larafs_test,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "M11 storage static contract failed"
print("NOTE: No NVMe hardware or VM disk write/read/reboot persistence test was performed in this environment.")
