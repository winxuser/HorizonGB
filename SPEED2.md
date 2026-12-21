# HorizonGB speed pass 2

This source snapshot keeps the 3DS profiler and the previous display optimizations.
Build in this directory with your devkitPro environment.

    make test
    make test-batch
    make 3ds

Use HorizonGB.3dsx from this directory. Keep the previous binary for comparison.
Test the same scene, scale and normal speed. Let the profiler settle for several
seconds. Compare CORE, TOP and WAIT along with FPS. The profiler includes
emulated audio in CORE. AUD measures delivery to the frontend.

## Changes

During HALT the CPU can advance several whole machine cycles up to the next
event. DMA, serial transfers, timer reloads and event boundaries retain the
single-cycle path. Quiet intervals support CGB double speed and RTC cartridges.
Audio channel updates accumulate between observable events and drain before
audio register access, divider resets, slow clocks and public step/frame returns.
An unused 16-bit field holds pending dots without growing the snapshot structure.
The renderer decodes each visible tile segment once and visits only the pixels
covered by each selected sprite. No frame skipping or audio disabling is used.

## Verification on the desktop

Both versions were built using make with CFLAGS="-O3 -flto" in clean directories.
Median seconds for five runs of 600 frames including startup were 0.322 to
0.137 for Blue and 1.110 to 0.258 for Crystal. These are host timings only.

To compare two versions, build this trace tool in each source tree, using the
same tests/frame_trace.c from this package. Use different output paths for the
two traces and compare them with cmp. Each trace contains PC, dot counts, raw
frame pixels and stereo samples. The harness applies Start and A at fixed times.

    cc -Iinclude -O3 -flto source/core/*.c tests/frame_trace.c -o build/trace
    ./build/trace /path/to/rom 1800 > build/run.trace

Both games matched over 1800 frames each. These are regression checks against
the uploaded emulator, not validation against original Game Boy hardware.
The 3DS toolchain and console were unavailable in the test environment.
