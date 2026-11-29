#!/usr/bin/env python3
"""Deterministic synthetic ELF64 fixture generator (see docs/testing.md).

Single source of truth for tests/fixtures/fixture_min.h and fixture_min.bin.
Run: python tests/fixtures/make_fixture_elf.py

Fixture layout (file offsets = vaddr - 0x10000 within segment 0):
  0x00-0x3F  ELF header
  0x40-0xAF  2 x program headers
  0xC0-0xE4  x86-64 entry code: capture the kernel-style entry contract
             (params, argc, [rsp], [rsp+8], exitFn) into stub[2], then
             call stub[0], stub[1] via [rip+rel] GOT slots; `add rsp,16; ret`
  0x100-0x177 .flimports: 3 records {u64 nid, char module[16], char library[16]}
  0x180-0x197 .flgot: 3 x 8-byte slots (patched by the loader)
  0x1A0-0x1BC .shstrtab
  0x1C0-0x2BF section headers (null, .shstrtab, .flimports, .flgot)
  0x2C0-0x2CF segment 1 file content ("SEGMENT1DATA!!!!")

Segment 0: vaddr 0x10000, file 0x2C0 bytes, mem 0x300 (exercises zero-fill).
Segment 1: vaddr 0x20000, file 0x10 bytes, mem 0x100 (zero-fill too).
"""
import struct
from pathlib import Path

OUT_DIR = Path(__file__).parent

SEG0_VADDR = 0x10000
SEG0_FILE_SIZE = 0x2C0
SEG0_MEM_SIZE = 0x300
SEG1_VADDR = 0x20000
SEG1_FILE_OFF = 0x2C0
SEG1_FILE_SIZE = 0x10
SEG1_MEM_SIZE = 0x100

ENTRY = SEG0_VADDR + 0xC0
CODE_OFF = 0xC0
GOT_VADDR = SEG0_VADDR + 0x180
IMPORTS_OFF = 0x100
IMPORT_REC_SIZE = 40
IMPORTS = [
    (0x1122334455667788, b"libA", b"libA"),
    (0xA1B2C3D4E5F60718, b"libB", b"libB"),
    (0x0F1E2D3C4B5A6978, b"libC", b"libC"),
]
SEG1_CONTENT = b"SEGMENT1DATA!!!!"

SHSTRTAB = b"\0.shstrtab\0.flimports\0.flgot\0"
SHSTR_OFF = 0x1A0
SHDR_OFF = 0x1C0
SHDR_SIZE = 64
SHNUM = 4  # null, .shstrtab, .flimports, .flgot
SHSTRTAB_IDX = 1
NAME_SHSTRTAB, NAME_FLIMPORTS, NAME_FLGOT = 1, 11, 22


def u16(v):
    return struct.pack("<H", v)


def u32(v):
    return struct.pack("<I", v)


def u64(v):
    return struct.pack("<Q", v)


def build() -> bytes:
    img = bytearray(SEG1_FILE_OFF + SEG1_FILE_SIZE)

    # --- ELF header (64 bytes) ---
    img[0:16] = b"\x7fELF" + bytes([2, 1, 1, 0]) + b"\0" * 8  # 64-bit LE
    img[16:18] = u16(2)          # ET_EXEC
    img[18:20] = u16(0x3E)       # EM_X86_64
    img[20:24] = u32(1)          # version
    img[24:32] = u64(ENTRY)      # e_entry
    img[32:40] = u64(0x40)       # e_phoff
    img[40:48] = u64(SHDR_OFF)   # e_shoff
    img[48:52] = u32(0)          # e_flags
    img[52:54] = u16(64)         # e_ehsize
    img[54:56] = u16(56)         # e_phentsize
    img[56:58] = u16(2)          # e_phnum
    img[58:60] = u16(SHDR_SIZE)  # e_shentsize
    img[60:62] = u16(SHNUM)      # e_shnum
    img[62:64] = u16(SHSTRTAB_IDX)  # e_shstrndx

    # --- program headers ---
    def phdr(off, ptype, vaddr, file_off, file_size, mem_size, flags):
        img[off:off + 4] = u32(ptype)     # p_type
        img[off + 4:off + 8] = u32(flags)  # p_flags
        img[off + 8:off + 16] = u64(file_off)
        img[off + 16:off + 24] = u64(vaddr)
        img[off + 24:off + 32] = u64(0)    # p_paddr
        img[off + 32:off + 40] = u64(file_size)
        img[off + 40:off + 48] = u64(mem_size)
        img[off + 48:off + 56] = u64(0x1000)  # p_align

    phdr(0x40, 1, SEG0_VADDR, 0, SEG0_FILE_SIZE, SEG0_MEM_SIZE, 5)  # R+X
    phdr(0x78, 1, SEG1_VADDR, SEG1_FILE_OFF, SEG1_FILE_SIZE, SEG1_MEM_SIZE, 6)  # R+W

    # --- x86-64 entry code ---
    # Captures the kernel-style entry contract into stub[2]:
    #   void stub2(void* params, uint32_t argc, u64 stack_q0, u64 stack_q1, void* exitFn)
    # then calls stub[0], stub[1] through [rip+rel] GOT slots and returns
    # across the kernel-style stack (`add rsp, 16; ret`).
    def call_rel(code_off, target_vaddr):
        next_rip = SEG0_VADDR + code_off + 6
        disp = target_vaddr - next_rip
        return b"\xff\x15" + struct.pack("<i", disp)

    code = b"\x48\x8b\x14\x24"          # mov rdx, [rsp]      ; stack qword0 (argc)
    code += b"\x48\x8b\x4c\x24\x08"     # mov rcx, [rsp+8]    ; stack qword1 (argv[0])
    code += b"\x49\x89\xf0"             # mov r8, rsi         ; exit function
    code += b"\x8b\x37"                 # mov esi, [rdi]      ; params->argc
    code += call_rel(CODE_OFF + 14, GOT_VADDR + 16)  # -> got[2] (contract stub)
    code += call_rel(CODE_OFF + 20, GOT_VADDR)       # -> got[0]
    code += call_rel(CODE_OFF + 26, GOT_VADDR + 8)   # -> got[1]
    code += b"\x48\x83\xc4\x10"         # add rsp, 16         ; drop the pushed qwords
    code += b"\xc3"                     # ret
    img[CODE_OFF:CODE_OFF + len(code)] = code

    # --- .flimports records ---
    for i, (nid, module, library) in enumerate(IMPORTS):
        rec = u64(nid) + module.ljust(16, b"\0") + library.ljust(16, b"\0")
        assert len(rec) == IMPORT_REC_SIZE
        off = IMPORTS_OFF + i * IMPORT_REC_SIZE
        img[off:off + IMPORT_REC_SIZE] = rec

    # --- .shstrtab ---
    img[SHSTR_OFF:SHSTR_OFF + len(SHSTRTAB)] = SHSTRTAB

    # --- section headers ---
    def shdr(idx, name_off, stype, addr, off, size):
        base = SHDR_OFF + idx * SHDR_SIZE
        img[base:base + 4] = u32(name_off)   # sh_name
        img[base + 4:base + 8] = u32(stype)  # sh_type
        img[base + 8:base + 16] = u64(0)     # sh_flags
        img[base + 16:base + 24] = u64(addr)  # sh_addr (guest vaddr)
        img[base + 24:base + 32] = u64(off)  # sh_offset
        img[base + 32:base + 40] = u64(size)

    shdr(1, NAME_SHSTRTAB, 3, 0, SHSTR_OFF, len(SHSTRTAB))            # SHT_STRTAB
    shdr(2, NAME_FLIMPORTS, 1, SEG0_VADDR + IMPORTS_OFF, IMPORTS_OFF,
         len(IMPORTS) * IMPORT_REC_SIZE)                            # SHT_PROGBITS
    shdr(3, NAME_FLGOT, 1, GOT_VADDR, 0x180, len(IMPORTS) * 8)      # SHT_PROGBITS

    # --- segment 1 content ---
    img[SEG1_FILE_OFF:SEG1_FILE_OFF + SEG1_FILE_SIZE] = SEG1_CONTENT

    return bytes(img)


def write_outputs():
    data = build()
    (OUT_DIR / "fixture_min.bin").write_bytes(data)

    lines = [
        "// GENERATED by tests/fixtures/make_fixture_elf.py — do not edit.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        f"inline constexpr uint64_t kFixtureEntry = {ENTRY:#x};",
        f"inline constexpr size_t kFixtureSegCount = 2;",
        f"inline constexpr uint64_t kFixtureSeg0Vaddr = {SEG0_VADDR:#x};",
        f"inline constexpr uint64_t kFixtureSeg0FileSize = {SEG0_FILE_SIZE:#x};",
        f"inline constexpr uint64_t kFixtureSeg0MemSize = {SEG0_MEM_SIZE:#x};",
        f"inline constexpr uint64_t kFixtureSeg1Vaddr = {SEG1_VADDR:#x};",
        f"inline constexpr uint64_t kFixtureSeg1MemSize = {SEG1_MEM_SIZE:#x};",
        f"inline constexpr uint64_t kFixtureGotVaddr = {GOT_VADDR:#x};",
        f"inline constexpr uint64_t kFixtureImportsVaddr = {SEG0_VADDR + IMPORTS_OFF:#x};",
        f"inline constexpr size_t kFixtureImportRecSize = {IMPORT_REC_SIZE};",
        f"inline constexpr size_t kFixtureImportCount = {len(IMPORTS)};",
    ]
    for i, (nid, module, library) in enumerate(IMPORTS):
        lines.append(f"inline constexpr uint64_t kFixtureNid{i} = {nid:#x};")
        lines.append(
            f'inline constexpr const char* kFixtureModule{i} = "{module.decode()}";'
        )
        lines.append(
            f'inline constexpr const char* kFixtureLibrary{i} = "{library.decode()}";'
        )
    hex_rows = ",\n    ".join(
        ", ".join(f"0x{b:02x}" for b in data[i:i + 12]) for i in range(0, len(data), 12)
    )
    lines += [
        "",
        f"inline constexpr uint8_t kFixtureElf[] = {{",
        f"    {hex_rows}",
        "};",
        f"inline constexpr size_t kFixtureElfSize = sizeof(kFixtureElf);",
        "",
    ]
    (OUT_DIR / "fixture_min.h").write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote fixture_min.bin ({len(data)} bytes) and fixture_min.h")


if __name__ == "__main__":
    write_outputs()
