# PC 2005 → Android ARM64

This is the **PC-edition** workstream for Peter Jackson's King Kong (2005). It is deliberately separate from the Xbox 360 recompilation path in the parent project.

## Target facts

- Target executable: Windows PE32, x86 (the retail PC release is a 32-bit game).
- Graphics API: Direct3D 8.1 / 9.0c, depending on release/build.
- Android target: ARM64-v8a (initially Mali-G57 / Helio G100).
- Game assets and executable are not stored in this repository. Use files from the user's own PC copy.

## What carries over from the Android bring-up

Reusable as infrastructure, subject to validation:
- Android Gradle project, manifest, landscape activity and app-private data directories.
- NDK 28 / ARM64 build setup and GitHub Actions patterns.
- SDL Android activity integration (currently sourced through the old ReXGlue checkout; this dependency must be detached before it can become a clean PC port).
- Generic POSIX utility code only after checking it is not coupled to the Xbox guest ABI.

Not reusable as the PC game's implementation:
- `king-kong-decomp` / `king-kong-recompiled` guest code: that code targets Xbox 360 PowerPC and its executable/data layout.
- XEX parsing, Xbox global-address initialization, PPC register/context bridge, ReXGlue game entry point, Xbox-specific renderer hooks and Xbox asset assumptions.

## Immediate engineering route

1. Inspect the user's own PC executable and installation files; record PE architecture, imported Windows APIs, graphics/audio/input libraries, and file layout. The helper `../tools/inspect_pc_exe.py` performs a read-only PE32 import scan without modifying the executable.
2. Establish the exact PC build and identify its engine/runtime boundaries. Do not feed PC assets to the Xbox executable path.
3. Choose between:
   - a native ARM64 reimplementation/translation of the PC game code and a compatible renderer, or
   - a compatibility runtime route if the PC build's Windows/D3D dependencies can be supported acceptably on the target device.
4. Keep the existing Android shell and storage layout while replacing the Xbox-specific native library chain with a PC-specific runtime.

## Current status

This branch is a **PC-specific foundation and analysis scaffold**, not a playable port or APK. No PC executable has yet been analysed in CI because the user's game files are intentionally not committed. The first meaningful milestone is a report from the actual PC executable, followed by a minimal boot to the title screen.
