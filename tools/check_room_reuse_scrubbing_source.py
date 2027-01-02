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
        alloc_start = phys.index("uint64_t larativa_phys_alloc_pages(")
        alloc_end = phys.index("\n#ifdef LARATIVA_ROOM_ISOLATION_TEST", alloc_start)
        alloc_body = phys[alloc_start:alloc_end]
        require(alloc_body, "record->active = true;", "normal page allocator records allocation ownership")
        if "zero_bytes" in alloc_body or "page_words[" in alloc_body:
            raise ValueError("normal allocator must not zero-on-alloc; B must observe the teardown scrub")

        free_start = phys.index("bool larativa_phys_free_pages(")
        free_end = phys.index("\n#if defined(LARATIVA_GUARDED_STACK_FAULT_TEST", free_start)
        free_body = phys[free_start:free_end]
        ordered(free_body, [
            "volatile uint64_t *words =",
            "uint64_t words_per_page = LARATIVA_PAGE_SIZE / sizeof(uint64_t);",
            "for (uint64_t p = 0; p < page_count; ++p)",
            "for (uint64_t w = 0; w < words_per_page; ++w) page_words[w] = 0;",
            '__asm__ volatile("mfence" ::: "memory");',
            'larativa_serial_write("[ROOM-REUSE] SCRUB_COMPLETE physical=");',
            "for (uint64_t p = 0; p < page_count; ++p) bit_clear(first_frame + p);",
            "record->active = false;",
        ], "scrub every qword and fence before frames return to the free bitmap")
        require(free_body, 'bool trace_room_reuse_a = room_reuse_a_tag(record->tag);',
                "Room A frames are identified for kernel-only acceptance logging")
        if "room-reuse-scrubbed-pending" in phys or "larativa_phys_claim_scrubbed_test_page" in phys:
            raise ValueError("Room Reuse must return frames to the ordinary free bitmap")

        process = read("kernel/process/process.c")
        helper_start = process.index("uint32_t larativa_process_spawn_room_reuse_scrub_image(")
        helper_end = process.index("\n#endif", helper_start)
        helper = process[helper_start:helper_end]
        release_start = process.index("static bool release_record_resources(")
        release_end = process.index("\nstatic void clear_record", release_start)
        release = process[release_start:release_end]
        ordered(release, [
            "larativa_vmm_space_destroy(record->root)",
            "A_ROOT_DESTROYED",
            "larativa_phys_free_pages(page->physical_address, 1u)",
        ], "Room A address-space root is destroyed before owned frames are scrubbed")
        ordered(helper, [
            'larativa_phys_alloc_pages(1u, 1u, "room-reuse-B", false)',
            'larativa_phys_alloc_pages(1u, 1u, "room-reuse-A", false)',
            "larativa_vmm_space_map_user_page(record->root, page->virtual_address",
        ], "both rooms use the ordinary allocator, with frames mapped only after allocation")
        if "larativa_phys_claim_scrubbed_test_page" in helper or "reuse_frames" in helper:
            raise ValueError("Room B must not claim a test-pinned frame list")
        if "zero_bytes((void *)(uintptr_t)page->physical_address" in helper:
            raise ValueError("Room B loader must not zero target data pages")
        require(helper, 'log_room_reuse_frame(reuse ? "B" : "A", i, page->physical_address);',
                "physical-frame proof is emitted only by kernel logger")
        require(helper, "out_frames[i] = page->physical_address;",
                "physical frame identities stay in kernel-side test state")
        require(release, "record->room_reuse_a", "Room A teardown marker is limited to Room A test record")
        require(process, 'larativa_serial_write("[ROOM-REUSE] A_ROOT_DESTROYED task=");',
                "root teardown is logged before data-page release")

        asm = read("kernel/process/room_isolation_test.S")
        a_start = asm.index("larativa_room_reuse_a_start:")
        a_end = asm.index("larativa_room_reuse_a_end:", a_start)
        a_body = asm[a_start:a_end]
        require(asm, "movabsq $0xC0DEC0DE5A17F00D,%rax",
                "Room A uses a fixed checker-known secret pattern")
        require(asm, "movl $512,%ecx\n rep stosq",
                "Room A fills every 8-byte word in a 4 KiB frame")
        for offset in ("0x20000", "0x21000", "0x22000"):
            require(a_body, "ROOM_REUSE_FILL_VERIFY " + offset,
                    "Room A writes all three mapped physical frames")
        require(asm, "cmpq %rdx,(%rsi)", "Room A reads back every qword")
        require(asm, "loop .Lreuse_a_verify", "Room A verification includes the last qword")
        require(a_body, "first_last_verified=1", "Room A evidence explicitly covers frame boundaries")

        b_start = asm.index("larativa_room_reuse_b_start:")
        b_end = asm.index("larativa_room_reuse_b_end:", b_start)
        b_body = asm[b_start:b_end]
        ordered(b_body, [
            "ROOM_REUSE_CHECK_ZERO 0x20000",
            "ROOM_REUSE_CHECK_ZERO 0x21000",
            "ROOM_REUSE_CHECK_ZERO 0x22000",
            "RW .Lreuse_b_zero,.Lreuse_b_zero_end",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x20000",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x21000",
            "ROOM_REUSE_CHECK_SECRET_ABSENT 0x22000",
            "RW .Lreuse_b_absent,.Lreuse_b_absent_end",
            "RW .Lreuse_b_pass,.Lreuse_b_pass_end",
        ], "Room B reads all data pages as zero before the secret scan and PASS syscall")
        require(b_body, '"[USER] ROOM_B_ALL_FRAMES_ZERO frames=3 words_per_frame=512\\n"',
                "Room B emits the all-zero verification marker")
        require(b_body, '"[USER] ROOM_B_SECRET_ABSENT pattern=0xC0DEC0DE5A17F00D frames=3\\n"',
                "Room B emits the secret-absence verification marker")
        require(b_body, '"[USER] ROOM_REUSE_SCRUBBING_PASS\\n"',
                "Room B emits PASS only after both read-only checks succeed")
        require(asm, "cmpq $0,(%rsi)", "Room B checks every qword is zero")
        require(asm, "cmpq %rdx,(%rsi)", "Room B scans every qword for A secret")
        if "larativa_phys_" in asm or "physical=" in asm or "0x000000000010" in asm:
            raise ValueError("physical frame addresses and kernel APIs must not enter userland fixture")

        checker = read("tools/check_room_isolation_log.py")
        for mutation in (
            "scrubbing skipped", "scrubbing partially skipped",
            "first frame not scrubbed", "last frame not scrubbed",
            "scrubbing after Room B mapping", "physical frame differs on reuse",
        ):
            require(checker, '"' + mutation + '"', "negative checker mutation: " + mutation)
        require(checker, "PASS ordered checker negative tests (21 mutations)",
                "all legacy and new negative mutations are executed")
        require(checker, 'a_root, a_root_marker = reuse_task_id(log, "A_ROOT_DESTROYED")',
                "runtime checker requires Room A root teardown marker")
        require(checker, '"[USER] ROOM_REUSE_SCRUBBING_PASS"',
                "runtime checker requires Room B userland completion marker")

        default_map = read("tools/check_room_isolation_default_map.py")
        require(default_map, "larativa_process_spawn_room_reuse_scrub_image",
                "normal EFI excludes Room Reuse test-only loader")
        runner = read("tools/run_room_isolation_qemu.sh")
        require(runner, "for boot in 1 2 3; do", "three independent QEMU/OVMF boots")
        require(runner, "timeout_seconds=%s", "runner records timeout")
        require(runner, 'ROOM_ISOLATION_RUN_SECONDS || echo 120',
                "existing 120-second per-boot timeout remains unchanged")

        build_sh = read("build.sh")
        build_ps = read("build.ps1")
        require(build_sh, "project-version: 0.10.12", "Linux build manifest version")
        require(build_ps, "project-version: 0.10.12", "Windows build manifest version")
        workflow = read(".github/workflows/larativa-0-10-11-room-isolation.yml")
        require(workflow, "larativa-0.10.12-room-reuse-scrubbing",
                "dedicated acceptance workflow targets this feature branch")
        require(workflow, "timeout-minutes: 45", "dedicated workflow retains original timeout")
        require(workflow, "tools/check_room_reuse_scrubbing_source.py",
                "dedicated workflow runs source-level scrubbing acceptance checks")

        print("PASS: all free-path qwords are scrubbed and fenced before bitmap release")
        print("PASS: normal allocator does not zero-on-alloc")
        print("PASS: Room A root teardown precedes scrub of all target data frames")
        print("PASS: Room B uses the ordinary allocator and must receive the exact A frames")
        print("PASS: Room A fills/verifies all words; Room B reads zero and rejects the secret")
        print("PASS: physical frame identity stays in kernel acceptance logs")
        print("PASS: all six required reuse/scrubbing mutations are in the strict checker")
        print("PASS: QEMU runner keeps three boots and the 120-second timeout")
        print("PASS: 0.10.12 build and dedicated workflow contracts")
        return 0
    except (ValueError, IndexError) as error:
        print("FAIL: " + str(error), file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
