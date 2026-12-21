#!/usr/bin/env python3
"""Generate an original fast-boot-only GB or GBC graphics demo.
No copyrighted cartridge header logo, ROM bytes or BIOS are embedded.
"""
from pathlib import Path
import argparse

parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("--gbc", action="store_true")
a = parser.parse_args()
rom = bytearray(32768)
rom[0x100:0x103] = bytes([0xC3, 0x50, 0x01])  # JP $0150
rom[0x134:0x13C] = b"HGB DEMO"
rom[0x143] = 0xC0 if a.gbc else 0
rom[0x147:0x14A] = bytes([0, 0, 0])
code = bytearray()
def emit(*values):
    code.extend(values)
emit(0xF3, 0xAF, 0xE0, 0x40)  # DI; XOR A; LDH [LCDC],A
emit(0x3E,0xE4,0xE0,0x47)    # DMG palette
emit(0x21,0x00,0x80)         # LD HL,$8000
for row in range(8):
    emit(0x36, 0xAA if row % 2 else 0x55, 0x23)
    emit(0x36, 0x0F if row % 2 else 0xF0, 0x23)
if a.gbc:
    emit(0x3E,0x80,0xE0,0x68)
    for byte in [0xFF,0x7F,0x1F,0,0xE0,3,0,0x7C]:
        emit(0x3E,byte,0xE0,0x69)
emit(0x3E,0x91,0xE0,0x40)     # Enable LCD, background
loop = len(code)
emit(0xF0,0x44,0xFE,0x90,0x20,0xFA)  # wait until line 144
emit(0xF0,0x43,0x3C,0xE0,0x43)       # scroll
emit(0xF0,0x44,0xFE,0x90,0x28,0xFA)  # wait until outside line 144
emit(0x18, (loop-(len(code)+2)) & 255)
rom[0x150:0x150+len(code)] = code
rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 255
checksum = sum(rom) & 65535
rom[0x14E:0x150] = checksum.to_bytes(2, "big")
a.output.parent.mkdir(parents=True, exist_ok=True)
a.output.write_bytes(rom)
print(a.output)
