# Courtyard reader lifetime and memory

Room and courtyard borrow from one weather reader for the active V5 resource
root. Scene teardown clears LVGL image sources and unpins them, invalidates the
cache generation and drops pending work without joining the reader. A stalled
read can finish later, but cannot publish into a different scene generation.
The reader observes cancellation between 128 KiB read-ahead chunks; a system
call already stalled in a card driver cannot be interrupted by this mechanism.
The optional alternate dry plate and paired rain overlay share a separate
bounded reader so they cannot evict the normal maps, shelter or weather layers.
The two readers are joined only when the V5 app actually shuts down, before
another root can be bound or storage is unmounted.

The courtyard still uses the original full-resolution LWR and original LWFA
frames, frame durations, normal maps and overlays. The first valid dry plate
publishes independently; the matched alternate is read asynchronously only
when needed (the existing tinted fallback is shown until it is ready). The dry
worker walks the existing LWFA index and reads cancellable ranges per clip, rather
than reserving a contiguous copy of the whole container. It skips shadowed
dragon variants and the intentionally unused independent dry-day girl blink;
legacy first-available dragon animation and single-plate cards still work.
Selected dry clips remain resident to avoid TF latency in pet pose changes.

## Reproduce on Linux

Use a native host build with Unix Makefiles and pinned LVGL 9.5.0:

    ctest --test-dir build/host -R courtyard-scene-io-cancel --output-on-failure
    python3 tools/run_courtyard_io_probe.py build/host

This probe exercises native LVGL navigation with actual cache-worker I/O: one
read deliberately stalled, then one short read simulating card failure. Each
scenario switches scenes 100 times while the old read is held, verifies
that no stale pixels can be borrowed, checks the thread-count bound and reopens
the yard. It also records first backdrop and full actor readiness over 30
ordinary visits. Host timings do not measure the ESP32-P4 or a physical TF card.

Measured on the public V5.1 card sample, the selected dry motion ranges use
7,496,652 bytes with a largest motion allocation of 1,088,640 bytes, instead of
an 8,236,932-byte monolithic allocation. Before any lantern toggle, one
1,228,816-byte dry plate is resident. The corresponding dry plate + motion
set drops from 10,694,564 to 8,725,468 bytes; weather, allocator overhead, actor
render buffers and firmware asset placement are not included. To evaluate
device-specific cold/warm timings and the largest free PSRAM block, run on an
ESP32-P4 with the actual TF card; no visual quality reduction is made here.
