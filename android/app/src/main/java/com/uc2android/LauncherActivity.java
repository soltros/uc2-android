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
    private Button playButton, safeButton, choose, exportButton;
    private boolean busy, isResumedForLaunch;
    private final java.util.concurrent.ExecutorService io = java.util.concurrent.Executors.newSingleThreadExecutor();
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
                String header = "UC2 " + getPackageManager().getPackageInfo(getPackageName(), 0).versionName
                        + "  page size " + android.system.Os.sysconf(android.system.OsConstants._SC_PAGESIZE)
                        + "\n" + Build.MODEL + "  Android " + Build.VERSION.RELEASE + "\n" +
                        prefs.getString("gpu", "GPU unknown") + "\n" + prefs.getString("lastExit", "") + "\n";
                out.write(header.getBytes(java.nio.charset.StandardCharsets.UTF_8));
                for (String name : new String[]{"launch.log", "uc2.log", "uc2.log.previous"}) {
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
        playButton.setOnClickListener(v -> play(false));
        ((LinearLayout.LayoutParams) playButton.getLayoutParams()).bottomMargin = Ui.dp(this, 14);
        root.addView(playButton);

        LinearLayout actions = Ui.card(this);
        safeButton = Ui.rowButton(this, "Play in safe mode");
        safeButton.setOnClickListener(v -> play(true));
        actions.addView(safeButton);
        choose = Ui.rowButton(this, "Choose folder");
        choose.setOnClickListener(v -> chooseFolder());
        actions.addView(choose);
        Button graphics = Ui.rowButton(this, "Graphics and controls");
        graphics.setOnClickListener(v -> startActivity(new Intent(LauncherActivity.this, GraphicsActivity.class)));
        actions.addView(graphics);
        exportButton = Ui.rowButton(this, "Export diagnostics");
        exportButton.setOnClickListener(v -> startActivityForResult(
                new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("text/plain")
                    .putExtra(Intent.EXTRA_TITLE, "uc2-diagnostics.txt"), 2));
        actions.addView(exportButton);
        Button report = Ui.rowButton(this, "Report a bug");
        report.setOnClickListener(v -> reportBug());
        actions.addView(report);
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
        isResumedForLaunch = true;
        checkExit();
        refresh();
    }

    @Override protected void onPause() {
        isResumedForLaunch = false;
        super.onPause();
    }

    private void refresh() {
        String folder = prefs.getString("folder", null);
        String iso = prefs.getString("iso", null);
        boolean all = Build.VERSION.SDK_INT < 30 || Environment.isExternalStorageManager();
        boolean valid = all && folder != null && new File(folder).isDirectory();
        if (valid) {
            folderRow.setText("✓ Game folder: " + new File(folder).getName());
            folderRow.setTextColor(getColor(R.color.uc2_ok));
        } else {
            folderRow.setText("✗ Game folder: not chosen");
            folderRow.setTextColor(getColor(R.color.uc2_warn));
        }
        valid = valid && iso != null && DiscFiles.readable(new File(iso));
        if (valid) {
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
        playButton.setEnabled(valid && !busy);
        safeButton.setEnabled(valid && !busy);
        choose.setEnabled(!busy);
        choose.setText(busy ? "Checking files…" : "Choose folder");
    }

    private void chooseFolder() {
        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
            try {
                Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(i);
            } catch (Exception e) {
                try { startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)); }
                catch (android.content.ActivityNotFoundException missing) {
                    problem("Open Android settings and allow all-files access for UC2.");
                }
            }
            return;
        }
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        try { startActivityForResult(i, PICK_TREE); }
        catch (android.content.ActivityNotFoundException missing) {
            problem("Enable the system Files app to choose a game folder.");
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == 2 && res == RESULT_OK && data != null && data.getData() != null) {
            export(data.getData());
            return;
        }
        if (req != PICK_TREE || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        work(() -> {
            File dir = treeFolder(tree);
            java.util.List<File> images = DiscFiles.scan(dir, 2);
            return () -> showImages(dir, images);
        });
    }

    private File treeFolder(Uri tree) throws java.io.IOException {
        if (!"com.android.externalstorage.documents".equals(tree.getAuthority()))
            throw new java.io.IOException("Choose a folder on internal storage or an SD card.");
        String[] parts = DocumentsContract.getTreeDocumentId(tree).split(":", 2);
        if (parts.length == 2) {
            android.os.storage.StorageManager storage = getSystemService(android.os.storage.StorageManager.class);
            for (android.os.storage.StorageVolume volume : storage.getStorageVolumes()) {
                String id = volume.isPrimary() ? "primary" : volume.getUuid();
                File base = volume.getDirectory();
                if (base != null && parts[0].equalsIgnoreCase(id))
                    return DiscFiles.resolve(base, parts[1]);
            }
        }
        throw new java.io.IOException("Storage volume unavailable. Reconnect it and choose again.");
    }

    private void select(File dir, File iso) {
        prefs.edit().putString("folder", dir.getPath()).putString("iso", iso.getPath()).apply();
        refresh();
    }

    private void showImages(File dir, java.util.List<File> images) {
        if (images.isEmpty()) {
            problem("No readable, non-empty ISO found. Choose the folder containing your disc.");
        } else if (images.size() == 1) {
            select(dir, images.get(0));
        } else {
            String[] names = new String[images.size()];
            for (int n = 0; n < names.length; ++n)
                names[n] = images.get(n).getPath().substring(dir.getPath().length() + 1);
            new android.app.AlertDialog.Builder(this).setTitle("Choose the UC2 disc")
                .setItems(names, (dialog, n) -> select(dir, images.get(n)))
                .setNegativeButton("Cancel", null).show();
        }
    }

    private void problem(String message) {
        new android.app.AlertDialog.Builder(this).setTitle("UC2 launcher")
            .setMessage(message).setPositiveButton("OK", null).show();
    }

    private void reportBug() {
        if (busy) return;
        String folder = prefs.getString("folder", null);
        String graphics = prefs.getString("launchGraphics", null);
        String settings = graphics != null ? graphics : BugReport.settings(
                getSharedPreferences("graphics-" + Build.MODEL, MODE_PRIVATE).getAll());
        work(() -> {
            String version = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
            String hardware = Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE
                    + " (API " + Build.VERSION.SDK_INT + "), page size "
                    + android.system.Os.sysconf(android.system.OsConstants._SC_PAGESIZE) + " bytes";
            String events = folder == null ? "Unavailable"
                    : BugReport.events(new File(folder, "uc2-data/uc2.log"));
            String draft = BugReport.draft(version, hardware, prefs.getString("gpu", "Unknown"),
                    settings, prefs.getString("reportExit", "Unknown"), events);
            return () -> previewReport(draft);
        });
    }

    private void previewReport(String draft) {
        android.widget.EditText body = new android.widget.EditText(this);
        body.setText(draft);
        body.setMinLines(3);
        body.setMaxLines(10);
        body.setGravity(android.view.Gravity.TOP);
        body.setSelection(draft.indexOf('\n') + 1);
        android.app.AlertDialog dialog = new android.app.AlertDialog.Builder(this)
            .setTitle("Review bug report")
            .setMessage("Add steps and remove private details. Open GitHub sends this draft in the URL. "
                    + "It may appear in browser history. Submitting on GitHub makes it public.")
            .setView(body).setPositiveButton("Open GitHub", null)
            .setNegativeButton("Cancel", null).show();
        dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            Uri url = Uri.parse(BugReport.NEW_ISSUE).buildUpon()
                    .appendQueryParameter("title", "[Android] " + Build.MODEL + " – ")
                    .appendQueryParameter("body", body.getText().toString()).build();
            if (url.toString().length() > 7500) {
                body.setError("Shorten the draft and add more details on GitHub.");
                return;
            }
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, url));
                dialog.dismiss();
            } catch (android.content.ActivityNotFoundException missing) {
                body.setError("No browser available. Copy your text to " + BugReport.NEW_ISSUE);
            }
        });
    }

    private void reportFailure(String reason) {
        new android.app.AlertDialog.Builder(this).setTitle("Game stopped")
            .setMessage(reason + "\n\nReview a GitHub report or export logs locally. Exported files may contain private paths.")
            .setPositiveButton("Report a bug", (dialog, n) -> reportBug())
            .setNeutralButton("Export", (dialog, n) -> exportButton.performClick())
            .setNegativeButton("Close", null).show();
    }

    private void checkExit() {
        String failure = prefs.getString("failure", null);
        long started = prefs.getLong("started", 0);
        if (failure != null) {
            prefs.edit().remove("failure").remove("started").putString("lastExit", failure).apply();
            reportFailure(failure);
        } else if (started > 0 && prefs.getInt("pid", 0) != android.os.Process.myPid()) {
            prefs.edit().remove("started").apply();
            int pid = prefs.getInt("pid", 0);
            io.execute(() -> {
                android.app.ActivityManager am = getSystemService(android.app.ActivityManager.class);
                for (android.app.ApplicationExitInfo exit : am.getHistoricalProcessExitReasons(null, pid, 1)) {
                    if (exit.getTimestamp() < started) return;
                    int reason = exit.getReason();
                    if (reason == android.app.ApplicationExitInfo.REASON_CRASH
                            || reason == android.app.ApplicationExitInfo.REASON_CRASH_NATIVE
                            || reason == android.app.ApplicationExitInfo.REASON_ANR
                            || reason == android.app.ApplicationExitInfo.REASON_LOW_MEMORY
                            || reason == android.app.ApplicationExitInfo.REASON_SIGNALED
                            || (reason == android.app.ApplicationExitInfo.REASON_EXIT_SELF && exit.getStatus() != 0)) {
                        String msg = "Previous game ended unexpectedly. Android reason " + reason
                                + ", status " + exit.getStatus() + ". " + exit.getDescription();
                        prefs.edit().putString("lastExit", msg)
                                .putString("reportExit", "Android exit reason " + reason + ", status " + exit.getStatus()).apply();
                        runOnUiThread(() -> { if (alive()) reportFailure(msg); });
                    }
                }
            });
        }
    }

    private boolean alive() { return !isFinishing() && !isDestroyed(); }

    private void work(java.util.concurrent.Callable<Runnable> task) {
        busy = true;
        refresh();
        io.execute(() -> {
            Runnable result;
            try { result = task.call(); }
            catch (Exception e) { result = () -> problem("Storage check failed. " + e.getMessage()); }
            Runnable finish = result;
            runOnUiThread(() -> {
                if (!alive()) return;
                busy = false;
                refresh();
                finish.run();
            });
        });
    }

    @Override protected void onDestroy() {
        io.shutdownNow();
        super.onDestroy();
    }

    private void play(boolean safe) {
        String folder = prefs.getString("folder", null);
        String iso = prefs.getString("iso", null);
        if (!Environment.isExternalStorageManager() || folder == null || iso == null) {
            refresh();
            return;
        }
        if (!getPackageManager().hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION, 0x00403000)) {
            problem("This device must report Vulkan 1.3 or newer to run UC2.");
            return;
        }
        work(() -> {
            DiscFiles.prepare(new File(folder), new File(iso));
            appendLaunchLog(folder, "Launcher: starting game iso=" + iso + " safe=" + safe);
            return () -> {
                if (!isResumedForLaunch) return;
                Intent i = new Intent(this, GameActivity.class);
                i.putExtra("iso", iso);
                i.putExtra("data_dir", folder + "/uc2-data");
                i.putExtra("safe", safe);
                startActivity(i);
            };
        });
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
