#!/usr/bin/env python3
"""Source-contract checks for Prototype 0.10.12 Room Reuse Memory Scrubbing."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

def require(text, needle, label):
    if needle not in text:
        raise ValueError("missing source contract: " + label)

def ordered(text, needles, label):
    cursor = 0
    for needle in needles:
        pos = text.find(needle, cursor)
        if pos < 0:
            raise ValueError("missing or out-of-order source contract: " + label)
        cursor = pos + len(needle)

def main():
    try:
        phys = read("kernel/mm/phys.c")
        free_start = phys.index("bool larativa_phys_free_pages(")
        free_end = phys.index("\n#if defined(LARATIVA_GUARDED_STACK_FAULT_TEST", free_start)
        free_body = phys[free_start:free_end]
        ordered(free_body, [
            "volatile uint64_t *words =",
            "for (uint64_t p = 0; p < page_count; ++p)",
            "for (uint64_t w = 0; w < words_per_page; ++w) page_words[w] = 0;",
            '__asm__ volatile("mfence" ::: "memory");',
            "for (uint64_t p = 0; p < page_count; ++p) bit_clear(first_frame + p);",
        ], "scrub every byte before returning frames to the free bitmap")
        require(phys, 'record->tag = "room-reuse-scrubbed-pending";',
                "Room A frames remain quarantined between scrub and B reuse")
        claim_start = phys.index("bool larativa_phys_claim_scrubbed_test_page(")
        claim_end = phys.index("\n#endif", claim_start)
        claim = phys[claim_start:claim_end]
        require(claim, 'static const char pending[] = "room-reuse-scrubbed-pending";',
                "B can only claim a fully scrubbed pending allocation")
        require(claim, 'record->tag = "room-reuse-B";',
                "scrubbed frame ownership transfers to Room B")

        process = read("kernel/process/process.c")
        helper_start = process.index("uint32_t larativa_process_spawn_room_reuse_scrub_image(")
        helper_end = process.index("\n#endif", helper_start)
        helper = process[helper_start:helper_end]
        release_start = process.index("static bool release_record_resources(")
        release_end = process.index("\\nstatic void clear_record", release_start)
        release = process[release_start:release_end]
        ordered(release, [
            "larativa_vmm_space_destroy(record->root)",
            "A_ROOT_DESTROYED",
            "larativa_phys_free_pages(page->physical_address, 1u)",
        ], "Room A root is destroyed before its owned data frames are scrubbed")
        ordered(helper, [
            "larativa_phys_claim_scrubbed_test_page(reuse_frames[i])",
            'larativa_phys_alloc_pages(1u, 1u, "room-reuse-A", false)',
            "larativa_vmm_space_map_user_page(record->root, page->virtual_address",
        ], "reuse frames are claimed before B maps them")
        if "zero_bytes((void *)(uintptr_t)page->physical_address" in helper:
            raise ValueError("Room B loader must not pre-zero the data frames")
        require(helper, 'log_room_reuse_frame(reuse ? "B" : "A", i, page->physical_address);',
                "physical frame identity is emitted by the kernel acceptance logger")
        require(helper, "out_frames[i] = page->physical_address;",
                "physical frame list is retained in kernel-side test state")

        asm = read("kernel/process/room_isolation_test.S")
        a_start = asm.index("larativa_room_reuse_a_start:")
        a_end = asm.index("larativa_room_reuse_a_end:", a_start)
        a_body = asm[a_start:a_end]
        require(asm, "movabsq $0xC0DEC0DE5A17F00D,%rax",
                "Room A uses the fixed checker-known secret pattern")
        require(asm, "movl $512,%ecx\n rep stosq",
                "Room A writes all 512 qwords in each frame")
        for offset in ("0x20000", "0x21000", "0x22000"):
            require(a_body, "ROOM_REUSE_FILL_VERIFY " + offset,
                    "Room A fills each of the three frames")
        require(asm, "cmpq %rdx,(%rsi)", "Room A reads every qword back")
        require(asm, "loop .Lreuse_a_verify", "Room A verifies through the last qword")

        b_start = asm.index("larativa_room_reuse_b_start:")
        b_end = asm.index("larativa_room_reuse_b_end:", b_start)
        b_body = asm[b_start:b_end]
        ordered(b_body, [
            "ROOM_REUSE_CHECK_ZERO 0x20000",
            "ROOM_REUSE_CHECK_ZERO 0x21000",
            "ROOM_REUSE_CHECK_ZERO 0x22000",
            "ROOM_B_ALL_FRAMES_ZERO",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x20000",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x21000",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x22000",
            "ROOM_B_SECRET_ABSENT",
            "ROOM_REUSE_SCRUBBING_PASS",
        ], "Room B checks all frames and emits success only after the secret scan")
        require(asm, "cmpq $0,(%rsi)", "Room B zero-checks every qword")
        require(asm, "cmpq %rdx,(%rsi)", "Room B scans every qword for the secret")
        if "larativa_phys_" in asm or "0x000000000010" in asm:
            raise ValueError("physical frame addresses/helpers must not appear in userland fixtures")

        checker = read("tools/check_room_isolation_log.py")
        for mutation in (
            "scrubbing skipped", "scrubbing partially skipped",
            "first frame not scrubbed", "last frame not scrubbed",
            "scrubbing after Room B mapping", "physical frame differs on reuse",
        ):
            require(checker, '"' + mutation + '"', "checker mutation: " + mutation)
        require(checker, "PASS ordered checker negative tests (21 mutations)",
                "all original and new negative mutations are executed")

        runner = read("tools/run_room_isolation_qemu.sh")
        require(runner, "for boot in 1 2 3; do", "three independent QEMU/OVMF boots")
        require(runner, "timeout_seconds=%s", "runner records the configured runtime timeout")
        require(runner, 'RUN_SECONDS="$(printenv ROOM_ISOLATION_RUN_SECONDS || echo 120)"',
                "existing 120-second per-boot timeout remains unchanged")

        room_tests = read("kernel/process/room_isolation_tests.c")
        if "ROOM_REUSE_SCRUBBING_PASS" in room_tests:
            raise ValueError("kernel monitor must not emit a Room B success marker without observing userland checks")

        default_map = read("tools/check_room_isolation_default_map.py")
        require(default_map, "larativa_phys_claim_scrubbed_test_page",
                "production default map excludes scrubber test hook")
        require(default_map, "larativa_process_spawn_room_reuse_scrub_image",
                "production default map excludes Room Reuse loader")

        print("PASS: free-path scrubbing precedes frame release")
        print("PASS: Room A writes and verifies every qword of all three frames")
        print("PASS: Room B receives kernel-claimed frames and reads zero before reuse writes")
        print("PASS: userland fixtures do not receive physical frame addresses")
        print("PASS: checker contains all six required scrubbing/reuse mutations")
        print("PASS: QEMU runner retains three boots and original per-boot timeout")
        print("PASS: default map rejects Room Reuse test-only hooks")
        return 0
    except (ValueError, IndexError) as error:
        print("FAIL: " + str(error), file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
