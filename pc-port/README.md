# Peter Jackson's King Kong (2005) PC → Android ARM64

This branch targets the original Windows PC release, not the Xbox 360 release.

## Current implementation

The Android app is a Java-only PC bootstrap:
- It does not load `rexruntime` or Xbox-native libraries.
- It does not require an Xbox executable.
- It lets the user select their own PC game folder with Android's Storage Access Framework.
- It locates `KingKong.exe` and checks its DOS/PE signature, machine type and PE32 format.
- GitHub Actions builds a debug APK without fetching ReXGlue.

This is a working Android bootstrap milestone, **not yet a playable port**.

## Findings: possible execution route

The PC executable is Windows x86, so Android ARM64 cannot execute it directly. A practical route to investigate before attempting a full native rewrite is a Wine + x86 translation stack.

Relevant upstream/community projects demonstrate these building blocks:
- Wine provides Windows API compatibility.
- Box86 is intended for 32-bit x86 applications on ARM.
- Winlator combines Wine and x86 translation for Android.
- Community Mali-focused Winlator builds document WineD3D/VirGL/Vortek configurations for Mali GPUs.
- D8VK is a Direct3D 8-to-Vulkan translation layer; DXVK covers later Direct3D versions.

These projects are **research dependencies, not integrated components**. Their existence does not prove that this particular game works on Helio G100. The phone's Mali driver, the game's actual imported APIs, copy protection, video playback, audio and input still need testing.

## Next technical milestones

1. Obtain a legitimate PC executable and inspect its PE imports and resources. Until then, do not claim a confirmed Direct3D version or exact dependency list.
2. Build a minimal compatibility test harness for 32-bit x86 Windows programs on ARM64.
3. Validate graphics translation against the API actually imported by the game.
4. Only then decide whether to embed/adapt a compatibility runtime or pursue a native reimplementation.
5. Integrate the user's own game data and test boot, title screen, level loading, save/load and campaign progression.

Do not assume the Xbox 360 PowerPC decompilation is interchangeable with the PC executable. It is not.

## Reused from the earlier work

The Android project structure, Gradle setup, NDK/CI patterns, app identity and landscape configuration remain available. The old Xbox/ReXGlue workflows and source are retained as a separate experiment and are not loaded by the current Android Activity.

## Local game data

The application requests access to the user's own PC game folder. Game binaries and assets are not committed to this repository.
