#!/usr/bin/env python3
"""Read-only PE executable inspector for the user's own King Kong PC executable.

Reports PE architecture, image metadata and imported DLLs. It never patches files.
"""
from __future__ import annotations
import argparse
import json
import struct
import sys
from pathlib import Path

MACHINE = {0x014C: "x86", 0x8664: "x86-64", 0x01C0: "ARM", 0x01C4: "ARMv7", 0xAA64: "ARM64"}
SUBSYSTEM = {2: "Windows GUI", 3: "Windows console"}
KNOWN = {
    "d3d8.dll": "Direct3D 8",
    "d3d9.dll": "Direct3D 9",
    "ddraw.dll": "DirectDraw",
    "dsound.dll": "DirectSound",
    "dinput.dll": "DirectInput",
    "dinput8.dll": "DirectInput 8",
    "winmm.dll": "Windows multimedia",
    "xaudio2_0.dll": "XAudio2",
    "openal32.dll": "OpenAL",
}


class PEError(ValueError):
    pass


def u16(data: bytes, off: int) -> int:
    if off < 0 or off + 2 > len(data):
        raise PEError("truncated PE structure")
    return struct.unpack_from("<H", data, off)[0]


def u32(data: bytes, off: int) -> int:
    if off < 0 or off + 4 > len(data):
        raise PEError("truncated PE structure")
    return struct.unpack_from("<I", data, off)[0]


def cstring(data: bytes, off: int, limit: int = 512) -> str:
    if off < 0 or off >= len(data):
        raise PEError("string offset outside file")
    end = data.find(b"\\0", off, min(len(data), off + limit))
    if end < 0:
        raise PEError("unterminated PE string")
    return data[off:end].decode("ascii", "replace")


def inspect(data: bytes) -> dict:
    if len(data) < 64 or data[:2] != b"MZ":
        raise PEError("not a DOS/Windows PE executable (missing MZ header)")
    pe = u32(data, 0x3C)
    if data[pe:pe + 4] != b"PE\\0\\0":
        raise PEError("missing PE signature")
    coff = pe + 4
    machine = u16(data, coff)
    sections_count = u16(data, coff + 2)
    optional_size = u16(data, coff + 16)
    optional = coff + 20
    magic = u16(data, optional)
    if magic not in (0x10B, 0x20B):
        raise PEError(f"unsupported PE optional-header magic 0x{magic:04x}")
    is_pe32 = magic == 0x10B
    image_base = u32(data, optional + 28) if is_pe32 else struct.unpack_from("<Q", data, optional + 24)[0]
    subsystem = u16(data, optional + 68)
    directory_offset = optional + (96 if is_pe32 else 112)
    import_rva = u32(data, directory_offset + 8) if optional_size >= (directory_offset - optional + 12) else 0
    section_table = optional + optional_size
    sections = []
    for i in range(sections_count):
        off = section_table + i * 40
        if off + 40 > len(data):
            raise PEError("truncated section table")
        name = data[off:off + 8].split(b"\\0", 1)[0].decode("ascii", "replace")
        virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from("<IIII", data, off + 8)
        sections.append((name, virtual_address, max(virtual_size, raw_size), raw_offset, raw_size))

    def rva_to_offset(rva: int) -> int:
        for _, va, span, raw, raw_size in sections:
            if va <= rva < va + span:
                delta = rva - va
                if delta >= raw_size:
                    raise PEError("RVA points into uninitialised section data")
                return raw + delta
        if rva < len(data):
            return rva
        raise PEError(f"cannot map RVA 0x{rva:x} to file offset")

    imports = []
    if import_rva:
        off = rva_to_offset(import_rva)
        for _ in range(512):
            if off + 20 > len(data):
                raise PEError("truncated import directory")
            original, timestamp, chain, name_rva, first = struct.unpack_from("<IIIII", data, off)
            if not any((original, timestamp, chain, name_rva, first)):
                break
            name = cstring(data, rva_to_offset(name_rva)).lower()
            imports.append({"dll": name, "purpose": KNOWN.get(name, "other")})
            off += 20
        else:
            raise PEError("import directory has no terminator")
    return {
        "format": "PE32" if is_pe32 else "PE32+",
        "machine": MACHINE.get(machine, f"unknown (0x{machine:04x})"),
        "machine_code": f"0x{machine:04x}",
        "subsystem": SUBSYSTEM.get(subsystem, f"unknown ({subsystem})"),
        "image_base": f"0x{image_base:x}",
        "sections": [s[0] for s in sections],
        "imports": imports,
        "graphics": sorted({x["purpose"] for x in imports if x["purpose"].startswith("Direct")}),
        "file_size": len(data),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, help="path to the user's own game EXE")
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    args = parser.parse_args()
    try:
        report = inspect(args.executable.read_bytes())
    except (OSError, PEError) as exc:
        print(f"inspect_pc_exe: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(f"File size: {report['file_size']:,} bytes")
        print(f"Format: {report['format']} / {report['machine']}")
        print(f"Subsystem: {report['subsystem']}")
        print(f"Image base: {report['image_base']}")
        print("Sections: " + ", ".join(report["sections"]))
        print("Imported DLLs:")
        for item in report["imports"]:
            print(f"  {item['dll']:<24} {item['purpose']}")
        print("Detected graphics APIs: " + (", ".join(report["graphics"]) or "not identified from imports"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
