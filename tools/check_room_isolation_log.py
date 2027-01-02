#!/usr/bin/env python3
"""Strict ordered-log checker for Prototype 0.10.11 two-room isolation."""
from pathlib import Path
import argparse, re, sys

def get_id(log, marker):
    m=re.search(r"\[ROOM\] "+re.escape(marker)+r" task=(\d+)",log)
    if not m: raise ValueError("missing task identity: "+marker)
    return m.group(1)

def ordered(log,tokens):
    pos=-1
    for token in tokens:
        pos=log.find(token,pos+1)
        if pos<0:return False
    return True

def verify(log):
    try:
        b=get_id(log,"B_SPAWNED"); ak=get_id(log,"A_KERNEL_READ_SPAWNED")
        aw=get_id(log,"A_B_WRITE_SPAWNED"); c=get_id(log,"C_SPAWNED_AFTER_FAULTS")
    except ValueError as e:return False,str(e)
    if "[FAIL]" in log:return False,"failure marker present"
    tokens=[
      "[ROOM] PROBE_BEGIN","[ROOM] B_SPAWNED task="+b,
      "[ROOM] A_KERNEL_READ_SPAWNED task="+ak,"[ROOM] A_B_WRITE_SPAWNED task="+aw,
      "[USER] ROOM_B_ALIVE_BEFORE","[USER] ROOM_A_KERNEL_SELF_CANARY_OK",
      "[SECURITY] decision=DENY task="+ak+" violation=RING3_PAGE_FAULT",
      "[PROC] RING3_EXIT task="+ak+" name=room-a-kernel-read",
      "[USER] ROOM_A_B_WRITE_SELF_CANARY_OK",
      "[SECURITY] decision=DENY task="+aw+" violation=RING3_PAGE_FAULT",
      "[PROC] RING3_EXIT task="+aw+" name=room-a-b-canary-write",
      "[ROOM] B_ALIVE_AFTER_FAULTS",
      "[ROOM] C_SPAWNED_AFTER_FAULTS task="+c+" root_separate_from_B=1 old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1",
      "[USER] ROOM_C_COMPLETED","[USER] ROOM_B_CANARY_UNCHANGED","[ROOM] PROBE_COMPLETE"]
    if not ordered(log,tokens):return False,"required markers missing or out of order"
    after=log.find("[ROOM] B_ALIVE_AFTER_FAULTS")
    if re.search(r"\[PROC\] RING3_EXIT task="+re.escape(b)+r" ",log[:after]):
        return False,"victim B exited before post-fault liveness check"
    for tid,name in ((b,"room-b-victim"),(c,"room-c-replacement")):
        if not re.search(r"\[PROC\] RING3_EXIT task="+re.escape(tid)+r" name="+name,log):
            return False,"missing clean process exit: "+name
    for tid in (ak,aw):
        if not re.search(r"\[SECURITY\] decision=DENY task="+re.escape(tid)+
                         r" violation=RING3_PAGE_FAULT .*action=TERMINATE_TASK",log):
            return False,"Ring-3 page fault was not terminated"
    if "[NOT VERIFIED] ROOM_MEMORY_SCRUBBING" not in log:return False,"scrubbing limitation missing"
    return True,"PASS: two-room fault isolation, victim liveness, and fresh C address space"

def fixture():
    return """[ROOM] PROBE_BEGIN
[ROOM] B_SPAWNED task=10
[ROOM] A_KERNEL_READ_SPAWNED task=11
[ROOM] A_B_WRITE_SPAWNED task=12
[USER] ROOM_B_ALIVE_BEFORE
[USER] ROOM_A_KERNEL_SELF_CANARY_OK
[SECURITY] decision=DENY task=11 violation=RING3_PAGE_FAULT address=0xffff8000 action=TERMINATE_TASK
[PROC] RING3_EXIT task=11 name=room-a-kernel-read
[USER] ROOM_A_B_WRITE_SELF_CANARY_OK
[SECURITY] decision=DENY task=12 violation=RING3_PAGE_FAULT address=0x20000 action=TERMINATE_TASK
[PROC] RING3_EXIT task=12 name=room-a-b-canary-write
[ROOM] B_ALIVE_AFTER_FAULTS
[ROOM] C_SPAWNED_AFTER_FAULTS task=13 root_separate_from_B=1 old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1
[USER] ROOM_C_COMPLETED
[USER] ROOM_B_CANARY_UNCHANGED
[PROC] RING3_EXIT task=13 name=room-c-replacement
[PROC] RING3_EXIT task=10 name=room-b-victim
[NOT VERIFIED] ROOM_MEMORY_SCRUBBING physical-page reuse is not deterministic.
[ROOM] PROBE_COMPLETE
"""

def self_test():
    base=fixture(); ok,why=verify(base)
    if not ok:print("FAIL checker baseline:",why);return False
    mutations={
      "B dies":base.replace("[ROOM] B_ALIVE_AFTER_FAULTS","[PROC] RING3_EXIT task=10 name=room-b-victim\n[ROOM] B_ALIVE_AFTER_FAULTS"),
      "B canary changes":base.replace("[USER] ROOM_B_CANARY_UNCHANGED","[FAIL] ROOM_B_CANARY_CHANGED"),
      "marker order wrong":base.replace("[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n","").replace("[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n","[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n")
    }
    for name,mutated in mutations.items():
        if verify(mutated)[0]:print("FAIL accepted mutation:",name);return False
        print("PASS rejects mutation:",name)
    print("PASS ordered checker negative tests");return True

def main():
    p=argparse.ArgumentParser();p.add_argument("log",nargs="?");p.add_argument("--self-test",action="store_true");a=p.parse_args()
    if a.self_test:return 0 if self_test() else 1
    if not a.log:p.error("provide log or --self-test")
    ok,msg=verify(Path(a.log).read_text(errors="replace"));print(msg if ok else "FAIL: "+msg);return 0 if ok else 1
if __name__=="__main__":sys.exit(main())
