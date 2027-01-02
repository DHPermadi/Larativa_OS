#!/usr/bin/env python3
"""Reject room-isolation-only symbols from a normal EFI linker map."""
from pathlib import Path
import argparse, re, sys
FORBIDDEN=("larativa_room_","larativa_process_task_get_root","larativa_process_task_mapping_absent",
           "larativa_phys_claim_scrubbed_test_page","larativa_process_spawn_room_reuse_scrub_image")
def verify(text):
    found=[token for token in FORBIDDEN if re.search(re.escape(token),text)]
    if found:return False,"forbidden default-map symbol(s): "+", ".join(found)
    return True,"PASS: no room-isolation fixture or query symbols in default map"
def self_test():
    clean="  0000000140001000  larativa_process_spawn_demo_task\n  0000000140002000  kernel_main\n"
    ok,msg=verify(clean)
    if not ok:print("FAIL clean synthetic map:",msg);return False
    print("PASS clean synthetic map")
    for token in FORBIDDEN:
        ok,msg=verify("  0000000140001000  "+token+"\n")
        if ok:print("FAIL accepted forbidden symbol:",token);return False
        print("PASS rejects synthetic map symbol:",token)
    print("PASS default-map checker negative tests");return True
def main():
    p=argparse.ArgumentParser();p.add_argument("map",nargs="?");p.add_argument("--self-test",action="store_true");a=p.parse_args()
    if a.self_test:return 0 if self_test() else 1
    if not a.map:p.error("provide map file or --self-test")
    ok,msg=verify(Path(a.map).read_text(errors="replace"));print(msg if ok else "FAIL: "+msg);return 0 if ok else 1
if __name__=="__main__":sys.exit(main())
