#!/usr/bin/env python3
"""Apply the existing Wi-Fi profile's SDIO DMA fallback to pinned ESP-Hosted."""
# SPDX-License-Identifier: MIT
from pathlib import Path
import re
import sys

ORIGINAL = re.compile(
    rb'^#define MEM_ALLOC\(x\)[ \t]+heap_caps_aligned_alloc\(64, \(x\), '
    rb'MALLOC_CAP_INTERNAL \| MALLOC_CAP_DMA \| MALLOC_CAP_8BIT\)(?=\r?$)',
    re.MULTILINE,
)
REPLACEMENT = b'''/* The ESP32-P4 SDMMC controller can DMA to supported external RAM. */
static inline void *hosted_mem_alloc(size_t size)
{
    void *memory = heap_caps_aligned_alloc(64, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    if (memory == NULL) {
        memory = heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    }
    return memory;
}
#define MEM_ALLOC(x)                     hosted_mem_alloc(x)'''


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_hosted_allocator.py PATH_TO_OS_WRAPPER")
    wrapper = Path(sys.argv[1])
    source = wrapper.read_bytes()
    if len(ORIGINAL.findall(source)) != 1 or b"hosted_mem_alloc(" in source:
        raise SystemExit("Pinned ESP-Hosted DMA allocator differs from the expected upstream header.")
    replacement = REPLACEMENT.replace(b"\n", b"\r\n") if b"\r\n" in source else REPLACEMENT
    wrapper.write_bytes(ORIGINAL.sub(replacement, source, count=1))


if __name__ == "__main__":
    main()
