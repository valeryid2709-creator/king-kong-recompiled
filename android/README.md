# Android app — PC 2005 bootstrap

This branch now has a clean Java-only Android bootstrap for the original Windows PC edition.

- No Xbox XEX, PowerPC guest code, ReXGlue runtime or Vulkan renderer is loaded by the app.
- User selects their own installed PC game folder through Android's Storage Access Framework.
- The app locates `KingKong.exe` in the selected folder and verifies its PE signature, machine architecture and PE32/PE32+ format.
- Access to the selected folder is persisted using Android's document-provider permission model.
- The Android app can be built without the old ReXGlue SDK checkout.

**Important:** this is not yet a playable port. It establishes a PC-specific Android shell and verifies the user's local game executable. The Windows x86 game runtime, Direct3D translation, audio/input bridge and game-specific integration remain to be implemented. The old Xbox code and Android bring-up remain in the repository as a separate experiment, but are not loaded by this app.
