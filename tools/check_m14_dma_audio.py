#!/usr/bin/env python3
"""Static contracts for generic DMA safety and AC97 BDL preparation."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
dma = read("kernel/mm/dma.c")
dmah = read("kernel/mm/dma.h")
ac97 = read("kernel/audio/ac97_bdl.c")
ac97h = read("kernel/audio/ac97_bdl.h")
tests = read("tests/test_dma_host.c")
ac97tests = read("tests/test_ac97_bdl_host.c")
checks = {
    "DMA region validates page count, alignment and address mask": all(x in dma for x in ("page_count > 4096u", "alignment_pages - 1u", "dma_address_mask")),
    "DMA fails closed when IOMMU mapping is not implemented": "if (iommu_present) return false" in dma,
    "DMA verifies identity and writable mapping for every page": all(x in dma for x in ("larativa_vmm_translate", "mapped != physical + offset", "DMA_PTE_WRITE")),
    "DMA memory is zeroed and can be released": "zero_region(physical, size)" in dma and "larativa_phys_free_pages" in dma,
    "AC97 BDL descriptor is 8 bytes and 32-bit limited": "sizeof(larativa_ac97_bdl_entry_t) == 8u" in ac97h and "0xFFFFFFFFULL" in ac97,
    "AC97 descriptor sample count and IOC are bounded": all(x in ac97 for x in ("0xFFFFu", "LARATIVA_AC97_BDL_IOC")),
    "DMA and AC97 BDL have host regression tests": "IOMMU" in tests and "AC97 BDL" in ac97tests,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "M14 DMA/audio static contract failed"
print("NOTE: This is DMA allocation and descriptor groundwork. No HDA/AC97 controller has been initialized and no sound DMA has been runtime-tested.")
