# HorizonGB speed pass 3

This version keeps the speed pass 2 core, audio and VBlank pacing. It updates the top screen in 16 by 24 source pixel blocks. Each physical framebuffer has its own previous image. This uses about 90 KiB more memory. Scale or palette changes and leaving the game screen invalidate cached content. The bottom display now remembers profiler updates per buffer and restores just the strip behind expired notifications.

Run make test, make test-batch, make test-display and make 3ds. The desktop display test covers all scales, palette changes, notices, dual buffers and debug transitions. It can also take a frame_trace file as an optional argument to build/display. For hardware comparison use the same display scale in the same scene. Compare TOP and FPS on the Blue title screen and while walking. Large scrolling scenes may change every block.

Desktop test results do not establish 3DS performance. If a screen fails to refresh after returning from sleep or the HOME menu, or artifacts appear, record the scene and switch back to the previous binary.
