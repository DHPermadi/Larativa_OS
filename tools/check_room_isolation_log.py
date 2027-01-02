#!/usr/bin/env python3
"""Strict ordered-log checker for Prototype 0.10.11 two-room isolation."""
from pathlib import Path
import argparse, re, sys

def one_line(log,prefix,label):
    rows=[line for line in log.splitlines() if line.startswith(prefix)]
    if len(rows)!=1: raise ValueError("expected exactly one "+label)
    return rows[0]

def task_id(log,marker):
    line=one_line(log,"[ROOM] "+marker+" task=",marker)
    m=re.fullmatch(
        r"\[ROOM\] "+re.escape(marker)+
        r" task=(\d+)(?: [A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.:-]+)*",
        line)
    if not m: raise ValueError("malformed task identity: "+marker)
    return m.group(1)

def room_c_marker(log,task):
    line=one_line(log,"[ROOM] C_SPAWNED_AFTER_FAULTS task=","C room marker")
    pattern=(r"\[ROOM\] C_SPAWNED_AFTER_FAULTS task="+re.escape(task)+
        r" root_separate_from_B=1 old_A_roots_reaped=1"+
        r" victim_canary_mapping_absent=1 dead_A_mapping_absent=1")
    if not re.fullmatch(pattern,line):
        raise ValueError("malformed C room marker or unexpected attributes")
    return line

def expected(log,marker,symbol,access):
    line=one_line(log,"[ROOM] "+marker+" ","expected address marker "+marker)
    m=re.fullmatch(r"\[ROOM\] "+re.escape(marker)+r" symbol="+re.escape(symbol)+
                   r" access="+re.escape(access)+r" address=(0x[0-9A-Fa-f]{16})",line)
    if not m: raise ValueError("malformed or unbound expected address marker: "+marker)
    value=int(m.group(1),16)
    if value==0: raise ValueError("zero expected address: "+marker)
    return value,m.group(1)

def check_fault(log,task,expected_address,expected_code,label):
    line=one_line(log,"[SECURITY] decision=DENY task="+task+" ",label+" fault record")
    m=re.fullmatch(r"\[SECURITY\] decision=DENY task="+re.escape(task)+
        r" violation=RING3_PAGE_FAULT address=(0x[0-9A-Fa-f]{16}) detail=(0x[0-9A-Fa-f]{16}) action=TERMINATE_TASK",line)
    if not m: raise ValueError(label+": malformed fault record")
    address=int(m.group(1),16); detail=int(m.group(2),16)
    vector=(detail>>32)&0xffffffff; code=detail&0xffffffff
    if address!=expected_address: raise ValueError(label+": fault address "+m.group(1)+" != expected 0x%016x"%expected_address)
    if vector!=14 or code!=expected_code:
        raise ValueError(label+": expected #PF vector=14 error_code=0x%x, got vector=%d error_code=0x%x"%(expected_code,vector,code))
    return line

def verify(log):
    try:
        b=task_id(log,"B_SPAWNED"); ak=task_id(log,"A_KERNEL_READ_SPAWNED")
        aw=task_id(log,"A_B_WRITE_SPAWNED"); c=task_id(log,"C_SPAWNED_AFTER_FAULTS")
        c_line=room_c_marker(log,c)
        a1,a1s=expected(log,"EXPECTED_FAULT_A1","larativa_room_kernel_canary","read")
        a2,a2s=expected(log,"EXPECTED_FAULT_A2","room_b_private_canary","write")
        f1=check_fault(log,ak,a1,0x5,"A1 kernel-canary read")
        f2=check_fault(log,aw,a2,0x6,"A2 victim-canary write")
    except ValueError as e:return False,str(e)
    if "[FAIL]" in log:return False,"failure marker present"
    tokens=[
      "[ROOM] PROBE_BEGIN","[ROOM] B_SPAWNED task="+b,
      "[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address="+a1s,
      "[ROOM] A_KERNEL_READ_SPAWNED task="+ak,
      "[ROOM] EXPECTED_FAULT_A2 symbol=room_b_private_canary access=write address="+a2s,
      "[ROOM] A_B_WRITE_SPAWNED task="+aw,
      "[USER] ROOM_B_ALIVE_BEFORE","[USER] ROOM_A_KERNEL_SELF_CANARY_OK",f1,
      "[PROC] RING3_EXIT task="+ak+" name=room-a-kernel-read",
      "[USER] ROOM_A_B_WRITE_SELF_CANARY_OK",f2,
      "[PROC] RING3_EXIT task="+aw+" name=room-a-b-canary-write",
      "[ROOM] B_ALIVE_AFTER_FAULTS",
      c_line,
      "[USER] ROOM_C_COMPLETED","[USER] ROOM_B_CANARY_UNCHANGED","[ROOM] PROBE_COMPLETE"]
    pos=-1
    for token in tokens:
        pos=log.find(token,pos+1)
        if pos<0:return False,"required markers missing or out of order"
    after=log.find("[ROOM] B_ALIVE_AFTER_FAULTS")
    if any(line.startswith("[PROC] RING3_EXIT task="+b+" ") for line in log[:after].splitlines()):
        return False,"victim B exited before post-fault liveness check"
    for tid,name in ((b,"room-b-victim"),(c,"room-c-replacement")):
        if "[PROC] RING3_EXIT task="+tid+" name="+name not in log:
            return False,"missing clean process exit: "+name
    if "[NOT VERIFIED] ROOM_MEMORY_SCRUBBING" not in log:return False,"scrubbing limitation missing"
    return True,"PASS: exact A1/A2 addresses and #PF error codes; two-room isolation, victim liveness, fresh C address space"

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
[NOT VERIFIED] ROOM_MEMORY_SCRUBBING physical-page reuse is not deterministic.
[ROOM] PROBE_COMPLETE
"""

def self_test():
    base=fixture(); ok,why=verify(base)
    if not ok:print("FAIL checker baseline:",why);return False
    mutations={
      "B dies":base.replace("[ROOM] B_ALIVE_AFTER_FAULTS","[PROC] RING3_EXIT task=10 name=room-b-victim\n[ROOM] B_ALIVE_AFTER_FAULTS"),
      "B canary changes":base.replace("[USER] ROOM_B_CANARY_UNCHANGED","[FAIL] ROOM_B_CANARY_CHANGED"),
      "marker order wrong":base.replace("[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n","").replace("[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n","[USER] ROOM_A_KERNEL_SELF_CANARY_OK\n[USER] ROOM_A_B_WRITE_SELF_CANARY_OK\n"),
      "A1 address mismatch":base.replace("address=0x000000007E14C0E8 detail=0x0000000E00000005","address=0xffff8000 detail=0x0000000E00000005"),
      "A1 expected marker missing":base.replace("[ROOM] EXPECTED_FAULT_A1 symbol=larativa_room_kernel_canary access=read address=0x000000007E14C0E8\n",""),
      "A1 error code wrong":base.replace("detail=0x0000000E00000005","detail=0x0000000E00000007"),
      "A2 address mismatch":base.replace("address=0x0000008000020000 detail=0x0000000E00000006","address=0xffff8000 detail=0x0000000E00000007"),
      "A2 error code wrong":base.replace("detail=0x0000000E00000006","detail=0x0000000E00000005"),
      "unbound invalid address":base.replace("address=0x000000007E14C0E8 detail=0x0000000E00000005","address=0xffff8000 detail=0x0000000E00000005")
    }
    cline="[ROOM] C_SPAWNED_AFTER_FAULTS task=13 root_separate_from_B=1 old_A_roots_reaped=1 victim_canary_mapping_absent=1 dead_A_mapping_absent=1"
    c_mutations={
      "C attribute missing":base.replace(cline,cline.replace(" victim_canary_mapping_absent=1","")),
      "C attribute value zero":base.replace(cline,cline.replace(" old_A_roots_reaped=1"," old_A_roots_reaped=0")),
      "C task ID nonnumeric":base.replace("C_SPAWNED_AFTER_FAULTS task=13","C_SPAWNED_AFTER_FAULTS task=thirteen"),
      "C trailing garbage":base.replace(cline,cline+" GARBAGE"),
      "C unknown structured attribute":base.replace(cline,cline+" unexpected_flag=1")
    }
    mutations.update(c_mutations)
    for name,mutated in mutations.items():
        if verify(mutated)[0]:print("FAIL accepted mutation:",name);return False
        print("PASS rejects mutation:",name)
    print("PASS ordered checker negative tests (14 mutations)");return True

def main():
    p=argparse.ArgumentParser();p.add_argument("log",nargs="?");p.add_argument("--self-test",action="store_true");a=p.parse_args()
    if a.self_test:return 0 if self_test() else 1
    if not a.log:p.error("provide log or --self-test")
    ok,msg=verify(Path(a.log).read_text(errors="replace"));print(msg if ok else "FAIL: "+msg);return 0 if ok else 1
if __name__=="__main__":sys.exit(main())
