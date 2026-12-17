# Peter Jackson's King Kong (2005) PC → Android ARM64

This branch targets the original Windows PC release, not the Xbox 360 release.

## Current implementation

The Android app is now a Java-only PC bootstrap:
- It no longer loads `rexruntime` or `king_kong` Xbox-native libraries.
- It does not require Vulkan 1.3 or an Xbox executable.
- It lets the user select their own installed PC game folder with Android's Storage Access Framework.
- It locates `KingKong.exe` in the selected folder and checks the DOS/PE signature, PE machine type and PE32 format.
- GitHub Actions builds a debug APK without fetching ReXGlue.

This is a real Android app milestone, **not yet a playable port**.

## What remains before gameplay

The PC executable is Windows x86 code. Android ARM64 cannot execute it directly. The project still needs a compatible execution path and game-specific integration:

1. Inspect the exact retail PC executable and imported APIs.
2. Determine whether a Wine/Box86/Box64 compatibility stack can run this title on the target Android device, or whether a native translation/reimplementation is required.
3. Provide Direct3D-to-supported-Android-graphics translation, audio, input, filesystem and timing compatibility.
4. Integrate the game's original data files from the user's own copy.
5. Test boot, title screen, level loading, save/load and full campaign.

Do not assume the Xbox 360 PowerPC decompilation is interchangeable with the PC executable. It is not.

## Reused from the earlier work

The Android project structure, Gradle setup, NDK/CI patterns, app identity, landscape configuration and some generic POSIX experiments remain available. The old Xbox/ReXGlue workflows and source are retained as a separate experiment and are not loaded by the current Android Activity.

## Local game data

The application requests access to the user's own PC game folder. Game binaries and assets are not committed to this repository.
