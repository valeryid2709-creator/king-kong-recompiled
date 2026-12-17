package com.kingkong.android;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * PC-edition Android bootstrap.
 *
 * This deliberately contains no Xbox/ReXGlue native library loading. It lets
 * the user select their own PC game folder and verifies the main Windows EXE.
 * It is a data/bootstrap milestone, not yet a playable game runtime.
 */
public final class KingKongActivity extends Activity {
    private static final int PICK_GAME_FOLDER = 41;
    private static final String PREFS = "pc_game";
    private static final String KEY_TREE = "tree_uri";
    private TextView status;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().getDecorView().setSystemUiVisibility(
            0x00000400 | 0x00000200 | 0x00000100 | 0x00000002
        );
        buildUi();
        String saved = getPreferences(MODE_PRIVATE).getString(KEY_TREE, null);
        if (saved != null) {
            status.setText("Сохранена папка игры. Проверяю доступ...");
            inspectFolder(Uri.parse(saved));
        }
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setPadding(28, 24, 28, 24);
        root.setBackgroundColor(0xff101820);

        TextView title = new TextView(this);
        title.setText("KING KONG · PC 2005");
        title.setTextColor(0xffffffff);
        title.setTextSize(25);
        title.setGravity(Gravity.CENTER);
        root.addView(title, new LinearLayout.LayoutParams(-1, -2));

        TextView subtitle = new TextView(this);
        subtitle.setText("Android ARM64 · PC edition bootstrap");
        subtitle.setTextColor(0xffb7c8d8);
        subtitle.setTextSize(14);
        subtitle.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams sp = new LinearLayout.LayoutParams(-1, -2);
        sp.topMargin = 10;
        root.addView(subtitle, sp);

        Button choose = new Button(this);
        choose.setText("Выбрать папку PC-версии");
        choose.setOnClickListener(v -> chooseFolder());
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2);
        bp.topMargin = 28;
        root.addView(choose, bp);

        status = new TextView(this);
        status.setText("Выбери папку установленной PC-версии игры. Файлы останутся на устройстве.");
        status.setTextColor(0xffe6edf3);
        status.setTextSize(15);
        status.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(-1, -2);
        tp.topMargin = 24;
        root.addView(status, tp);

        TextView note = new TextView(this);
        note.setText("Сейчас приложение проверяет игровые файлы. Сам игровой движок для Android ещё не подключён.");
        note.setTextColor(0xffffcc80);
        note.setTextSize(13);
        note.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams np = new LinearLayout.LayoutParams(-1, -2);
        np.topMargin = 24;
        root.addView(note, np);
        setContentView(root);
    }

    private void chooseFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
            | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        startActivityForResult(intent, PICK_GAME_FOLDER);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_GAME_FOLDER || resultCode != RESULT_OK || data == null) return;
        Uri tree = data.getData();
        if (tree == null) return;
        int flags = data.getFlags() & (Intent.FLAG_GRANT_READ_URI_PERMISSION
            | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        try { getContentResolver().takePersistableUriPermission(tree, flags); }
        catch (SecurityException ignored) { }
        getPreferences(MODE_PRIVATE).edit().putString(KEY_TREE, tree.toString()).apply();
        inspectFolder(tree);
    }

    private void inspectFolder(Uri tree) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(
            tree, DocumentsContract.getTreeDocumentId(tree));
        String found = null;
        try (Cursor c = getContentResolver().query(children,
                new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                    DocumentsContract.Document.COLUMN_MIME_TYPE},
                null, null, null)) {
            if (c != null) while (c.moveToNext()) {
                String name = c.getString(1);
                if (name != null && name.equalsIgnoreCase("KingKong.exe")) {
                    found = c.getString(0);
                    break;
                }
            }
        } catch (Exception e) {
            status.setText("Не удалось прочитать папку: " + e.getMessage());
            return;
        }
        if (found == null) {
            status.setText("Папка доступна, но KingKong.exe в её корне не найден. Выбери именно папку игры.");
            return;
        }
        Uri exe = DocumentsContract.buildDocumentUriUsingTree(tree, found);
        verifyExe(exe);
    }

    private void verifyExe(Uri exe) {
        try (InputStream in = getContentResolver().openInputStream(exe)) {
            if (in == null) throw new Exception("Файл недоступен");
            byte[] head = new byte[4096];
            int n = in.read(head);
            if (n < 64 || head[0] != 'M' || head[1] != 'Z')
                throw new Exception("Это не Windows EXE (нет сигнатуры MZ)");
            int pe = le32(head, 0x3c);
            if (pe < 0 || pe + 6 >= n || head[pe] != 'P' || head[pe+1] != 'E'
                    || head[pe+2] != 0 || head[pe+3] != 0)
                throw new Exception("Не удалось прочитать PE-заголовок");
            int machine = le16(head, pe + 4);
            int optionalMagic = le16(head, pe + 24);
            String arch = machine == 0x14c ? "x86 (32-bit)" :
                machine == 0x8664 ? "x86-64" : "неизвестная архитектура";
            String format = optionalMagic == 0x10b ? "PE32" :
                optionalMagic == 0x20b ? "PE32+" : "неизвестный PE-формат";
            status.setText("EXE найден и прочитан.\nАрхитектура: " + arch +
                "\nФормат: " + format +
                "\n\nДанные игры обнаружены. Следующий этап — подключение совместимого PC runtime.");
        } catch (Exception e) {
            status.setText("EXE найден, но проверка не прошла: " + e.getMessage());
        }
    }

    private static int le16(byte[] b, int p) {
        return (b[p] & 255) | ((b[p+1] & 255) << 8);
    }
    private static int le32(byte[] b, int p) {
        return (b[p] & 255) | ((b[p+1] & 255) << 8) |
            ((b[p+2] & 255) << 16) | ((b[p+3] & 255) << 24);
    }
}
