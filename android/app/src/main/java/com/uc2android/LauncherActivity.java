package com.uc2android;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.util.TypedValue;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileWriter;

public class LauncherActivity extends Activity {
    private static final int PICK_TREE = 1;
    private TextView folderRow;
    private TextView discRow;
    private TextView gpuRow;
    private TextView accessRow;
    private Button playButton;
    private SharedPreferences prefs;

    private void clearShaders() {
        File cache = new File(getCacheDir(), "uc2-native");
        new Thread(() -> {
            boolean success = true;
            File[] dirs = cache.listFiles();
            if (dirs != null) for (File dir : dirs) {
                if (!dir.getName().matches("(shaders|shader-sources)-[a-f0-9]{16}")) continue;
                File[] files = dir.listFiles();
                if (files != null) for (File f : files) success &= f.delete();
                success &= dir.delete();
            }
            String note = success ? "Shader cache cleared" : "Some cached files could not be deleted";
            runOnUiThread(() -> android.widget.Toast.makeText(this, note, 0).show());
        }).start();
    }

    private void export(Uri uri) {
        String folder = prefs.getString("folder", null);
        new Thread(() -> {
            String result;
            try (java.io.OutputStream out = getContentResolver().openOutputStream(uri)) {
                String header = Build.MODEL + "  Android " + Build.VERSION.RELEASE + "\n" +
                        prefs.getString("gpu", "GPU unknown") + "\n";
                out.write(header.getBytes(java.nio.charset.StandardCharsets.UTF_8));
                for (String name : new String[]{"launch.log", "uc2.log"}) {
                    File log = new File(folder, "uc2-data/" + name);
                    if (folder == null || !log.isFile()) continue;
                    out.write(("\n--- " + name + " ---\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
                    try (java.io.RandomAccessFile in = new java.io.RandomAccessFile(log, "r")) {
                        int size = (int)Math.min(524288, in.length());
                        in.seek(in.length() - size);
                        byte[] data = new byte[size];
                        in.readFully(data);
                        out.write(data);
                    }
                }
                result = "Diagnostics exported";
            } catch (Exception e) { result = "Export failed: " + e.getMessage(); }
            String note = result;
            runOnUiThread(() -> android.widget.Toast.makeText(this, note, 0).show());
        }).start();
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = getSharedPreferences("launcher", MODE_PRIVATE);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = Ui.dp(this, 20);
        root.setPadding(pad, pad, pad, pad);

        TextView title = new TextView(this);
        title.setText("Unreal Championship 2");
        title.setTextColor(getColor(R.color.uc2_text));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(title);

        String version = "";
        try {
            version = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException ignored) {
        }
        if (!version.isEmpty()) {
            TextView ver = new TextView(this);
            ver.setText("v" + version);
            ver.setTextColor(getColor(R.color.uc2_text_dim));
            ver.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
            ver.setPadding(0, Ui.dp(this, 4), 0, Ui.dp(this, 16));
            root.addView(ver);
        }

        LinearLayout statusCard = Ui.card(this);
        folderRow = Ui.body(this, "");
        discRow = Ui.body(this, "");
        gpuRow = Ui.body(this, "");
        accessRow = Ui.body(this, "");
        statusCard.addView(folderRow);
        statusCard.addView(discRow);
        statusCard.addView(gpuRow);
        statusCard.addView(accessRow);
        root.addView(statusCard);

        playButton = Ui.primaryButton(this, "Play");
        playButton.setOnClickListener(v -> play());
        ((LinearLayout.LayoutParams) playButton.getLayoutParams()).bottomMargin = Ui.dp(this, 14);
        root.addView(playButton);

        LinearLayout actions = Ui.card(this);
        Button choose = Ui.rowButton(this, "Choose folder");
        choose.setOnClickListener(v -> chooseFolder());
        actions.addView(choose);
        Button graphics = Ui.rowButton(this, "Graphics and controls");
        graphics.setOnClickListener(v -> startActivity(new Intent(LauncherActivity.this, GraphicsActivity.class)));
        actions.addView(graphics);
        Button exportBtn = Ui.rowButton(this, "Export diagnostics");
        exportBtn.setOnClickListener(v -> startActivityForResult(
                new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain")
                    .putExtra(Intent.EXTRA_TITLE, "uc2-diagnostics.txt"), 2));
        actions.addView(exportBtn);
        Button clearBtn = Ui.rowButton(this, "Clear shader cache");
        clearBtn.setOnClickListener(v -> new android.app.AlertDialog.Builder(this)
                .setMessage("Delete cached shaders? The next launch may take longer.")
                .setPositiveButton("Clear", (d, which) -> clearShaders())
                .setNegativeButton("Cancel", null).show());
        actions.addView(clearBtn);
        root.addView(actions);

        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.setFillViewport(true);
        scroll.addView(root);
        setContentView(scroll);
        refresh();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    private void refresh() {
        String folder = prefs.getString("folder", null);
        String iso = prefs.getString("iso", null);
        boolean all = Build.VERSION.SDK_INT < 30 || Environment.isExternalStorageManager();
        if (folder != null) {
            folderRow.setText("✓ Game folder: " + new File(folder).getName());
            folderRow.setTextColor(getColor(R.color.uc2_ok));
        } else {
            folderRow.setText("✗ Game folder: not chosen");
            folderRow.setTextColor(getColor(R.color.uc2_warn));
        }
        if (iso != null) {
            discRow.setText("✓ Disc image: " + new File(iso).getName());
            discRow.setTextColor(getColor(R.color.uc2_ok));
        } else {
            discRow.setText("✗ Disc image: not found");
            discRow.setTextColor(getColor(R.color.uc2_warn));
        }
        gpuRow.setText("Graphics API: " + (prefs.contains("gpu") ? prefs.getString("gpu", "") : "—"));
        gpuRow.setTextColor(getColor(R.color.uc2_text_dim));
        if (all) {
            accessRow.setText("✓ All-files access granted");
            accessRow.setTextColor(getColor(R.color.uc2_ok));
        } else {
            accessRow.setText("⚠ All-files access needed (grants file access)");
            accessRow.setTextColor(getColor(R.color.uc2_warn));
        }
        playButton.setEnabled(folder != null && iso != null && all);
    }

    private void chooseFolder() {
        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
            try {
                Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(i);
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
            return;
        }
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        startActivityForResult(i, PICK_TREE);
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == 2 && res == RESULT_OK && data != null && data.getData() != null) {
            export(data.getData());
            return;
        }
        if (req != PICK_TREE || res != RESULT_OK || data == null || data.getData() == null) return;
        String path = treeToPath(data.getData());
        if (path == null) {
            folderRow.setText("⚠ Could not resolve the chosen folder to a filesystem path.");
            folderRow.setTextColor(getColor(R.color.uc2_warn));
            return;
        }
        File dir = new File(path);
        File iso = findIso(dir, 2);
        prefs.edit().putString("folder", path).putString("iso", iso != null ? iso.getAbsolutePath() : null).apply();
        refresh();
    }

    private static String treeToPath(Uri tree) {
        try {
            String id = DocumentsContract.getTreeDocumentId(tree);
            int c = id.indexOf(':');
            String vol = c >= 0 ? id.substring(0, c) : id;
            String rel = c >= 0 ? id.substring(c + 1) : "";
            String base;
            if (vol.equalsIgnoreCase("primary"))
                base = Environment.getExternalStorageDirectory().getAbsolutePath();
            else
                base = "/storage/" + vol;
            while (rel.startsWith("/")) rel = rel.substring(1);
            return rel.isEmpty() ? base : base + "/" + rel;
        } catch (Exception e) {
            return null;
        }
    }

    private static File findIso(File dir, int depth) {
        if (dir == null || !dir.isDirectory()) return null;
        File[] files = dir.listFiles();
        if (files == null) return null;
        for (File f : files)
            if (f.isFile() && f.getName().toLowerCase().endsWith(".iso")) return f;
        if (depth > 0)
            for (File f : files)
                if (f.isDirectory()) {
                    File r = findIso(f, depth - 1);
                    if (r != null) return r;
                }
        return null;
    }

    private void play() {
        String folder = prefs.getString("folder", null);
        String iso = prefs.getString("iso", null);
        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
            refresh();
            return;
        }
        if (folder == null || iso == null) {
            refresh();
            return;
        }
        appendLaunchLog(folder, "Launcher: starting game iso=" + iso + " dataDir=" + folder + "/uc2-data");
        Intent i = new Intent(this, GameActivity.class);
        i.putExtra("iso", iso);
        i.putExtra("data_dir", folder + "/uc2-data");
        startActivity(i);
    }

    private static void appendLaunchLog(String folder, String line) {
        try {
            File dir = new File(folder, "uc2-data");
            dir.mkdirs();
            try (FileWriter w = new FileWriter(new File(dir, "launch.log"), true)) {
                w.write(line + "\n");
            }
        } catch (Exception ignored) {
        }
    }
}
