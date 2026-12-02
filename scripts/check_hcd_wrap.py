#!/usr/bin/env python3
"""Check that hub_root_stop() calls __wrap_hcd_port_command in a firmware ELF (US-159, ADR 0015).

-Wl,--wrap=hcd_port_command only works while ESP-IDF's hub.c.obj calls hcd_port_command as an
undefined symbol. Run this after every pioarduino or ESP-IDF update and after a rebase that
touches the USB port cycle.

    python scripts/check_hcd_wrap.py .pio/build/esp32-s3-standard/firmware.elf
    python scripts/check_hcd_wrap.py .pio/build/esp32-p4-eth/firmware.elf

Xtensa (ESP32-S3): the objdump of the toolchain does not decode the instructions without the
Espressif dynconfig, so the script finds the L32R loads in hub_root_stop whose literal holds the
address of __wrap_hcd_port_command (long calls are L32R + CALLX8). RISC-V (ESP32-P4): objdump
decodes, so the script reads its disassembly. Exit code 0 when the call goes to the wrapper.
"""
import os
import re
import struct
import subprocess
import sys

PKG = os.path.expanduser("~/.platformio/packages")
XTENSA = os.path.join(PKG, "toolchain-xtensa-esp32s3", "bin", "xtensa-esp32s3-elf-")
RISCV = os.path.join(PKG, "toolchain-riscv32-esp", "bin", "riscv32-esp-elf-")


def tool(prefix, name):
    path = prefix + name
    return path + ".exe" if os.path.exists(path + ".exe") else path


def symbols(nm, elf):
    out = subprocess.run([nm, "-S", elf], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4:
            syms[parts[3]] = (int(parts[0], 16), int(parts[1], 16))
        elif len(parts) == 3:
            syms.setdefault(parts[2], (int(parts[0], 16), 0))
    return syms


def is_xtensa(elf):
    with open(elf, "rb") as f:
        head = f.read(20)
    return struct.unpack_from("<H", head, 18)[0] == 94  # EM_XTENSA


def segment_reader(elf):
    """Bytes at a virtual address, from the ELF program headers."""
    with open(elf, "rb") as f:
        data = f.read()
    phoff = struct.unpack_from("<I", data, 28)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 42)
    segs = []
    for i in range(phnum):
        p_type, p_offset, p_vaddr, _, p_filesz = struct.unpack_from("<IIIII", data, phoff + i * phentsize)
        if p_type == 1 and p_filesz:
            segs.append((p_vaddr, p_offset, p_filesz))

    def read(addr, n):
        for vaddr, off, size in segs:
            if vaddr <= addr and addr + n <= vaddr + size:
                return data[off + addr - vaddr: off + addr - vaddr + n]
        return None
    return read


def check_xtensa(elf):
    syms = symbols(tool(XTENSA, "nm"), elf)
    for name in ("hub_root_stop", "__wrap_hcd_port_command", "hcd_port_command"):
        if name not in syms:
            print("missing symbol: %s" % name)
            return False
    start, size = syms["hub_root_stop"]
    wrap = syms["__wrap_hcd_port_command"][0]
    real = syms["hcd_port_command"][0]
    read = segment_reader(elf)
    code = read(start, size or 0x80)
    calls = []
    for i in range(len(code) - 2):
        b0, b1, b2 = code[i], code[i + 1], code[i + 2]
        if b0 & 0x0F != 0x1:  # L32R: op0 = 1
            continue
        pc = start + i
        lit = ((pc + 3) & ~3) + (((b1 | (b2 << 8)) - 0x10000) << 2)
        word = read(lit, 4)
        if word is None:
            continue
        value = struct.unpack("<I", word)[0]
        if value == wrap:
            calls.append((pc, "__wrap_hcd_port_command"))
        elif value == real:
            calls.append((pc, "hcd_port_command"))
    for pc, name in calls:
        print("hub_root_stop+%#x: L32R of %s" % (pc - start, name))
    return any(n == "__wrap_hcd_port_command" for _, n in calls) and \
        not any(n == "hcd_port_command" for _, n in calls)


def check_riscv(elf):
    out = subprocess.run([tool(RISCV, "objdump"), "-d", elf], capture_output=True, text=True, check=True).stdout
    m = re.search(r"<hub_root_stop>:\n(.*?)\n\n", out, re.S)
    if not m:
        print("hub_root_stop not found")
        return False
    body = m.group(1)
    wrap = "<__wrap_hcd_port_command>" in body
    real = re.search(r"<hcd_port_command>", body) is not None
    print("hub_root_stop calls: %s" % ", ".join(sorted(set(re.findall(r"<(\w*hcd_port_command)>", body)))))
    return wrap and not real


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    elf = sys.argv[1]
    ok = check_xtensa(elf) if is_xtensa(elf) else check_riscv(elf)
    print("OK: hub_root_stop calls __wrap_hcd_port_command" if ok else "FAIL: the wrap is not active")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
