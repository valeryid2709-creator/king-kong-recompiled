package com.kingkong.android;

import android.os.Bundle;

import org.libsdl.app.SDLActivity;

import java.io.File;

/** Android entry point. The game data is kept outside the APK. */
public final class KingKongActivity extends SDLActivity {
    private File appFiles(String child) {
        File root = getExternalFilesDir(null);
        if (root == null) root = getFilesDir();
        File result = new File(root, child);
        result.mkdirs();
        return result;
    }

    @Override
    protected String[] getLibraries() {
        // Load dependencies before the game shared library.
        return new String[] {
            "c++_shared",
            "rexruntime",
            "rexgpu-native",
            "king_kong"
        };
    }

    @Override
    protected String[] getArguments() {
        File game = appFiles("game");
        File user = appFiles("user");
        File cache = appFiles("cache");
        return new String[] {
            "--gpu_plugin=native",
            "--game_data_root=" + game.getAbsolutePath(),
            "--user_data_root=" + user.getAbsolutePath(),
            "--cache_root=" + cache.getAbsolutePath()
        };
    }
}
