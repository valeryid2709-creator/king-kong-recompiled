# Android ARM64 app

This directory contains the SDL3 Android application shell. It packages native
libraries built from this repository and the pinned ReXGlue SDK; it does not
contain the game executable data or any copyrighted game assets.

## Runtime requirements

- Android 10 (API 29) or newer
- ARM64 (arm64-v8a)
- Vulkan 1.3 device support for the current native renderer
- ReXGlue SDK v0.10.0 with the Android patch series applied
- The Android NDK 28.2.13676358

The app passes these paths to the game:

- Game data: `Android/data/com.kingkong.android/files/game/`
- User data: `Android/data/com.kingkong.android/files/user/`
- Cache: `Android/data/com.kingkong.android/files/cache/`

The game data folder must contain the files expected by
`kk/king_kong_manifest.toml`, including `assets/default.xex`. The app and
repository do not provide those files.

## Native libraries

Place the ARM64 shared libraries in
`app/src/main/jniLibs/arm64-v8a/` before assembling the APK:

- `libc++_shared.so`
- `librexruntime.so`
- `librexgpu-native.so`
- `libdxcompiler.so`
- `libking_kong.so`

The last library is produced by building the actual game target after ReXGlue
code generation has been run against the user's own game data. The GPU plugin
and DXC are loaded by the runtime when needed.

## Gradle

The SDL3 Java sources and resources are taken from the ReXGlue SDK checkout.
Set `REXSDK_DIR` to that checkout, then run:

```sh
gradle -p android :app:assembleDebug
```

This app shell currently starts SDL directly. Touchscreen controller overlays
and a game-data import screen have not yet been implemented.
