# HorizonGB speed pass 4

Keep a separate backup of the SD save directory and any saves stored beside ROMs. Use a disposable copy of a game save when testing writes.

Run make test test-batch test-motion test-display followed by make 3ds in the extracted folder. Only transfer HorizonGB.3dsx to the console. The profiler stays enabled.

## What changed

The frame runner groups repeated Game Boy LY reads followed by CP and a taken JR Z or NZ when the source is ROM and no observable event can occur inside the group. The last partial iteration, interrupts and single instruction stepping stay with the interpreter. No frames are intentionally skipped.

The frontend now waits for two 512-sample blocks before starting or restarting an empty audio queue. This adds about one frame of initial delay. It cannot compensate for sustained slow emulation.

A failed rename over an existing regular save now triggers a fallback that moves the old file to a .hgb-prev sibling before installing the complete temporary file. This fallback cannot be atomic across a power loss. If installation fails the code attempts rollback. When a .hgb-prev file remains, battery save loading and writing stop for that path to protect recovery data. Copy all versions off the SD card before investigating. The .sav and .rtc files remain separate transactions. SD errors can have other causes.

## Hardware check

Compare Blue's title screen while still and during the Pokemon change. Note FPS, CORE and TOP at the lowest point. Check normal gameplay and confirm a test save survives two save and reload cycles. Record any SAVE FAILED ERR number. The desktop tests exercise the core and simulated display, audio and file operations. The 3DS toolchain and hardware were unavailable here.
