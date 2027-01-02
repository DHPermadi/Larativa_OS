#!/usr/bin/env python3
"""Strict ordered-log checker for Prototype 0.10.12 Room Reuse Memory Scrubbing."""
from pathlib import Path
import argparse
import re
import sys

SECRET = "0xC0DEC0DE5A17F00D"
FRAME_COUNT = 3

def one_line(log, prefix, label):
    rows = [line for line in log.splitlines() if line.startswith(prefix)]
    if len(rows) != 1:
        raise ValueError("expected exactly one " + label)
    return rows[0]

def task_id(log, marker):
    line = one_line(log, "[ROOM] " + marker + " task=", marker)
    match = re.fullmatch(r"\[ROOM\] " + re.escape(marker) +
        r" task=(\d+)(?: [A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.:-]+)*", line)
    if not match:
        raise ValueError("malformed task identity: " + marker)
    return match.group(1)

def room_c_marker(log, task):
    line = one_line(log, "[ROOM] C_SPAWNED_AFTER_FAULTS task=", "C room marker")
    pattern = (r"\[ROOM\] C_SPAWNED_AFTER_FAULTS task=" + re.escape(task) +
        r" root_separate_from_B=1 old_A_roots_reaped=1" +
        r" victim_canary_mapping_absent=1 dead_A_mapping_absent=1")
    if not re.fullmatch(pattern, line):
        raise ValueError("malformed C room marker or unexpected attributes")
    return line

def expected(log, marker, symbol, access):
    line = one_line(log, "[ROOM] " + marker + " ", "expected address marker " + marker)
    match = re.fullmatch(r"\[ROOM\] " + re.escape(marker) + r" symbol=" + re.escape(symbol) +
        r" access=" + re.escape(access) + r" address=(0x[0-9A-Fa-f]{16})", line)
    if not match:
        raise ValueError("malformed or unbound expected address marker: " + marker)
    value = int(match.group(1), 16)
    if value == 0:
        raise ValueError("zero expected address: " + marker)
    return value, match.group(1)

def check_fault(log, task, expected_address, expected_code, label):
    line = one_line(log, "[SECURITY] decision=DENY task=" + task + " ", label + " fault record")
    match = re.fullmatch(r"\[SECURITY\] decision=DENY task=" + re.escape(task) +
        r" violation=RING3_PAGE_FAULT address=(0x[0-9A-Fa-f]{16}) detail=(0x[0-9A-Fa-f]{16}) action=TERMINATE_TASK", line)
    if not match:
        raise ValueError(label + ": malformed fault record")
    address = int(match.group(1), 16)
    detail = int(match.group(2), 16)
    vector = (detail >> 32) & 0xffffffff
    code = detail & 0xffffffff
    if address != expected_address:
        raise ValueError(label + ": fault address does not match expected value")
    if vector != 14 or code != expected_code:
        raise ValueError(label + ": incorrect Page Fault vector or error code")
    return line

def indexed_frames(log, owner):
    prefix = "[ROOM-REUSE] " + owner + "_FRAME "
    rows = [line for line in log.splitlines() if line.startswith(prefix)]
    if len(rows) != FRAME_COUNT:
        raise ValueError(owner + ": expected exactly three physical frame records")
    result = {}
    for line in rows:
        match = re.fullmatch(r"\[ROOM-REUSE\] " + owner +
            r"_FRAME index=([0-2]) physical=(0x[0-9A-Fa-f]{16})", line)
        if not match:
            raise ValueError(owner + ": malformed kernel-only physical frame record")
        index = int(match.group(1))
        physical = int(match.group(2), 16)
        if index in result or physical == 0 or (physical & 0xfff) != 0:
            raise ValueError(owner + ": duplicate, zero, or unaligned physical frame")
        result[index] = physical
    if set(result) != {0, 1, 2} or len(set(result.values())) != FRAME_COUNT:
        raise ValueError(owner + ": frame indices or physical uniqueness invalid")
    return result

def scrub_records(log, event):
    prefix = "[ROOM-REUSE] " + event + " physical="
    rows = [line for line in log.splitlines() if line.startswith(prefix)]
    if len(rows) != FRAME_COUNT:
        raise ValueError("expected exactly three " + event + " records")
    values = []
    for line in rows:
        match = re.fullmatch(r"\[ROOM-REUSE\] " + re.escape(event) +
            r" physical=(0x[0-9A-Fa-f]{16})", line)
        if not match:
            raise ValueError("malformed " + event + " record")
        values.append(int(match.group(1), 16))
    if len(set(values)) != FRAME_COUNT:
        raise ValueError(event + " must cover three distinct frames")
    return values, rows

def reuse_task_id(log, marker):
    line = one_line(log, "[ROOM-REUSE] " + marker + " task=", marker)
    match = re.fullmatch(r"\[ROOM-REUSE\] " + re.escape(marker) + r" task=(\d+)", line)
    if not match:
        raise ValueError("malformed Room Reuse task marker: " + marker)
    return match.group(1), line

def verify_room_reuse(log):
    try:
        a_frames = indexed_frames(log, "A")
        b_frames = indexed_frames(log, "B")
        begin_values, begin_rows = scrub_records(log, "SCRUB_BEGIN")
        done_values, done_rows = scrub_records(log, "SCRUB_COMPLETE")
        a_task, a_spawn = reuse_task_id(log, "A_SPAWNED")
        a_root, a_root_marker = reuse_task_id(log, "A_ROOT_DESTROYED")
        a_torn, a_teardown = reuse_task_id(log, "A_TEARDOWN_COMPLETE")
        b_task, b_teardown = reuse_task_id(log, "B_TEARDOWN_COMPLETE")
        b_map, b_mapping = reuse_task_id(log, "B_MAPPING_COMPLETE")
    except ValueError as error:
        return False, str(error)

    expected_frames = [a_frames[i] for i in range(FRAME_COUNT)]
    if [b_frames[i] for i in range(FRAME_COUNT)] != expected_frames:
        return False, "Room B did not receive the exact same physical frames as Room A"
    if begin_values != expected_frames or done_values != expected_frames:
        return False, "scrub begin/completion records do not cover the exact A frame set"
    if a_task != a_torn or a_task != a_root or b_task != b_map:
        return False, "Room A/Room B teardown task identities are inconsistent"

    exact_markers = [
        "[USER] ROOM_A_FILLED_ALL_FRAMES pattern=" + SECRET +
        " frames=3 words_per_frame=512 first_last_verified=1",
        "[USER] ROOM_B_ALL_FRAMES_ZERO frames=3 words_per_frame=512",
        "[USER] ROOM_B_SECRET_ABSENT pattern=" + SECRET + " frames=3",
        "[ROOM-REUSE] SAME_PHYSICAL_FRAMES_VERIFIED count=3",
        "[USER] ROOM_REUSE_SCRUBBING_PASS",
    ]
    for marker in exact_markers:
        rows = [line for line in log.splitlines() if line == marker]
        if len(rows) != 1:
            return False, "expected exactly one exact marker: " + marker

    a_exit = "[PROC] RING3_EXIT task=" + a_task + " name=room-reuse-room-a"
    b_exit = "[PROC] RING3_EXIT task=" + b_task + " name=room-reuse-room-b"
    if a_exit not in log or b_exit not in log:
        return False, "missing Room Reuse clean process exit marker"

    positions = [log.find(a_spawn), log.find(exact_markers[0]), log.find(a_exit), log.find(a_root_marker)]
    for physical in expected_frames:
        begin = "[ROOM-REUSE] SCRUB_BEGIN physical=0x%016X" % physical
        done = "[ROOM-REUSE] SCRUB_COMPLETE physical=0x%016X" % physical
        positions.extend([log.find(begin), log.find(done)])
    positions.append(log.find(a_teardown))
    positions.extend(log.find("[ROOM-REUSE] B_FRAME index=" + str(i)) for i in range(FRAME_COUNT))
    positions.extend([log.find(b_mapping), log.find(exact_markers[3]),
                      log.find(exact_markers[1]), log.find(exact_markers[2]),
                      log.find(exact_markers[4]), log.find(b_exit), log.find(b_teardown)])
    if any(value < 0 for value in positions) or positions != sorted(positions):
        return False, "Room Reuse events are missing or out of order"

    for physical in expected_frames:
        begin = "[ROOM-REUSE] SCRUB_BEGIN physical=0x%016X" % physical
        done = "[ROOM-REUSE] SCRUB_COMPLETE physical=0x%016X" % physical
        if log.find(begin) >= log.find(done):
            return False, "frame scrub completion did not follow scrub begin"
    return True, "PASS: Room A filled all frames; kernel scrubbed before exact-frame Room B mapping; B read zeros and found no secret"

def verify(log):
    try:
        b = task_id(log, "B_SPAWNED")
        a_kernel = task_id(log, "A_KERNEL_READ_SPAWNED")
        a_bwrite = task_id(log, "A_B_WRITE_SPAWNED")
        c = task_id(log, "C_SPAWNED_AFTER_FAULTS")
        c_line = room_c_marker(log, c)
        a1, a1s = expected(log, "EXPECTED_FAULT_A1", "larativa_room_kernel_canary", "read")
        a2, a2s = expected(log, "EXPECTED_FAULT_A2", "room_b_private_canary", "write")
        f1 = check_fault(log, a_kernel, a1, 0x5, "A1 kernel-canary read")
        f2 = check_fault(log, a_bwrite, a2, 0x6, "A2 victim-canary write")
    except ValueError as error:
        return False, str(error)

    if "[FAIL]" in log:
        return False, "failure marker present"
    tokens = [
        "[ROOM] PROBE_BEGIN", "[ROOM] B_SPAWNED task=" + b,
        "[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address=" + a1s,
        "[ROOM] A_KERNEL_READ_SPAWNED task=" + a_kernel,
        "[ROOM] EXPECTED_FAULT_A2 symbol=room_b_private_canary access=write address=" + a2s,
        "[ROOM] A_B_WRITE_SPAWNED task=" + a_bwrite,
        "[USER] ROOM_B_ALIVE_BEFORE", "[USER] ROOM_A_KERNEL_SELF_CANARY_OK", f1,
        "[PROC] RING3_EXIT task=" + a_kernel + " name=room-a-kernel-read",
        "[USER] ROOM_A_B_WRITE_SELF_CANARY_OK", f2,
        "[PROC] RING3_EXIT task=" + a_bwrite + " name=room-a-b-canary-write",
        "[ROOM] B_ALIVE_AFTER_FAULTS", c_line,
        "[USER] ROOM_C_COMPLETED", "[USER] ROOM_B_CANARY_UNCHANGED", "[ROOM] PROBE_COMPLETE",
    ]
    position = -1
    for token in tokens:
        position = log.find(token, position + 1)
        if position < 0:
            return False, "required legacy room-isolation markers missing or out of order"
    after = log.find("[ROOM] B_ALIVE_AFTER_FAULTS")
    if any(line.startswith("[PROC] RING3_EXIT task=" + b + " ") for line in log[:after].splitlines()):
        return False, "victim B exited before post-fault liveness check"
    for task, name in ((b, "room-b-victim"), (c, "room-c-replacement")):
        if "[PROC] RING3_EXIT task=" + task + " name=" + name not in log:
            return False, "missing clean process exit: " + name
    return verify_room_reuse(log)

def fixture():
    return """[ROOM] PROBE_BEGIN
[ROOM] B_SPAWNED task=10
[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address=0x000000007E14C0E8
[ROOM] A_KERNEL_READ_SPAWNED task=11
[ROOM] EXPECTED_FAULT_A2 symbol=room_b_private_canary access=write address=0x0000008000020000
[ROOM] A_B_WRITE_SPAWNED task=12
[USER] ROOM_B_ALIVE_BEFORE
[USER] ROOM_A_KERNEL_SELF_CANARY_OK
[SECURITY] decision=DENY task=11 violation=RING3_PAGE_FAULT address=0x000000007E14C0E8 detail=0x0000000E00000005 action=TERMINATE_TASK
[PROC] RING3_EXIT task=11 name=room-a-kernel-read
[USER] ROOM_A_B_WRITE_SELF_CANARY_OK
[SECURITY] decision=DENY task=12 violation=RING3_PAGE_FAULT address=0x0000008000020000 detail=0x0000000E00000006 action=TERMINATE_TASK
[PROC] RING3_EXIT task=12 name=room-a-b-canary-write
[ROOM] B_ALIVE_AFTER_FAULTS
[ROOM] C_SPAWNED_AFTER_FAULTS task=13 root_separate_from_B=1 old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1
[USER] ROOM_C_COMPLETED
[USER] ROOM_B_CANARY_UNCHANGED
[PROC] RING3_EXIT task=13 name=room-c-replacement
[PROC] RING3_EXIT task=10 name=room-b-victim
[ROOM-REUSE] A_FRAME index=0 physical=0x0000000000100000
[ROOM-REUSE] A_FRAME index=1 physical=0x0000000000101000
[ROOM-REUSE] A_FRAME index=2 physical=0x0000000000102000
[ROOM-REUSE] A_MAPPING_COMPLETE task=20
[ROOM-REUSE] A_SPAWNED task=20
[USER] ROOM_A_FILLED_ALL_FRAMES pattern=0xC0DEC0DE5A17F00D frames=3 words_per_frame=512 first_last_verified=1
[PROC] RING3_EXIT task=20 name=room-reuse-room-a
[ROOM-REUSE] A_ROOT_DESTROYED task=20
[ROOM-REUSE] SCRUB_BEGIN physical=0x0000000000100000
[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000100000
[ROOM-REUSE] SCRUB_BEGIN physical=0x0000000000101000
[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000101000
[ROOM-REUSE] SCRUB_BEGIN physical=0x0000000000102000
[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000102000
[ROOM-REUSE] A_TEARDOWN_COMPLETE task=20
[ROOM-REUSE] B_FRAME index=0 physical=0x0000000000100000
[ROOM-REUSE] B_FRAME index=1 physical=0x0000000000101000
[ROOM-REUSE] B_FRAME index=2 physical=0x0000000000102000
[ROOM-REUSE] B_MAPPING_COMPLETE task=21
[ROOM-REUSE] SAME_PHYSICAL_FRAMES_VERIFIED count=3
[USER] ROOM_B_ALL_FRAMES_ZERO frames=3 words_per_frame=512
[USER] ROOM_B_SECRET_ABSENT pattern=0xC0DEC0DE5A17F00D frames=3
[USER] ROOM_REUSE_SCRUBBING_PASS
[PROC] RING3_EXIT task=21 name=room-reuse-room-b
[ROOM-REUSE] B_TEARDOWN_COMPLETE task=21
[ROOM] PROBE_COMPLETE
"""

def self_test():
    base = fixture()
    ok, message = verify(base)
    if not ok:
        print("FAIL checker baseline:", message)
        return False
    print("PASS checker baseline")
    legacy_mutations = {
        "B dies": base.replace("[ROOM] B_ALIVE_AFTER_FAULTS",
            "[PROC] RING3_EXIT task=10 name=room-b-victim\n[ROOM] B_ALIVE_AFTER_FAULTS"),
        "B canary changes": base.replace("[USER] ROOM_B_CANARY_UNCHANGED", "[FAIL] ROOM_B_CANARY_CHANGED"),
        "marker order wrong": base.replace("[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n", "").replace(
            "[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n",
            "[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n"),
        "A1 address mismatch": base.replace(
            "address=0x000000007E14C0E8 detail=0x0000000E00000005",
            "address=0x0000000000008000 detail=0x0000000E00000005"),
        "A1 expected marker missing": base.replace(
            "[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address=0x000000007E14C0E8\n", ""),
        "A1 error code wrong": base.replace("detail=0x0000000E00000005", "detail=0x0000000E00000007"),
        "A2 address mismatch": base.replace(
            "address=0x0000008000020000 detail=0x0000000E00000006",
            "address=0x0000000000008000 detail=0x0000000E00000006"),
        "A2 error code wrong": base.replace("detail=0x0000000E00000006", "detail=0x0000000E00000005"),
        "unbound invalid address": base.replace(
            "address=0x000000007E14C0E8 detail=0x0000000E00000005",
            "address=0x0000000000008000 detail=0x0000000E00000005"),
    }
    c_line = ("[ROOM] C_SPAWNED_AFTER_FAULTS task=13 root_separate_from_B=1 "
              "old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1")
    legacy_mutations.update({
        "C attribute missing": base.replace(c_line, c_line.replace(" victim_canary_mapping_absent=1", "")),
        "C attribute value zero": base.replace(c_line, c_line.replace(" old_A_roots_reaped=1", " old_A_roots_reaped=0")),
        "C task ID nonnumeric": base.replace("C_SPAWNED_AFTER_FAULTS task=13", "C_SPAWNED_AFTER_FAULTS task=thirteen"),
        "C trailing garbage": base.replace(c_line, c_line + " GARBAGE"),
        "C unknown structured attribute": base.replace(c_line, c_line + " unexpected_flag=1"),
    })
    for name, mutated in legacy_mutations.items():
        if verify(mutated)[0]:
            print("FAIL accepted mutation:", name)
            return False
        print("PASS rejects mutation:", name)

    scrub_mutations = {
        "scrubbing skipped": "\n".join(line for line in base.splitlines()
            if "SCRUB_COMPLETE physical=" not in line) + "\n",
        "scrubbing partially skipped": base.replace(
            "[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000101000\n", ""),
        "first frame not scrubbed": base.replace(
            "[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000100000\n", ""),
        "last frame not scrubbed": base.replace(
            "[ROOM-REUSE] SCRUB_COMPLETE physical=0x0000000000102000\n", ""),
    }
    scrub_rows = [line for line in base.splitlines()
        if "SCRUB_BEGIN physical=" in line or "SCRUB_COMPLETE physical=" in line]
    reordered = [line for line in base.splitlines()
        if "SCRUB_BEGIN physical=" not in line and "SCRUB_COMPLETE physical=" not in line]
    mapping_index = next(i for i, line in enumerate(reordered)
        if line.startswith("[ROOM-REUSE] B_MAPPING_COMPLETE "))
    reordered[mapping_index + 1:mapping_index + 1] = scrub_rows
    scrub_mutations["scrubbing after Room B mapping"] = "\n".join(reordered) + "\n"
    scrub_mutations["physical frame differs on reuse"] = base.replace(
        "[ROOM-REUSE] B_FRAME index=1 physical=0x0000000000101000",
        "[ROOM-REUSE] B_FRAME index=1 physical=0x0000000000104000")
    for name, mutated in scrub_mutations.items():
        if verify(mutated)[0]:
            print("FAIL accepted mutation:", name)
            return False
        print("PASS rejects mutation:", name)
    if verify(base.replace("[USER] ROOM_B_SECRET_ABSENT", "[USER] ROOM_B_SECRET_PRESENT"))[0]:
        print("FAIL accepted Room B secret-presence mutation")
        return False
    print("PASS rejects mutation: Room B secret found")
    print("PASS ordered checker negative tests (21 mutations)")
    return True

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("log", nargs="?")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return 0 if self_test() else 1
    if not args.log:
        parser.error("provide log or --self-test")
    ok, message = verify(Path(args.log).read_text(errors="replace"))
    print(message if ok else "FAIL: " + message)
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
