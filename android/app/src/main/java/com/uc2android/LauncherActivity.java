package com.uc2android;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileWriter;

public class LauncherActivity extends Activity {
    private static final int PICK_TREE = 1;
    private TextView status;
    private SharedPreferences prefs;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = getSharedPreferences("launcher", MODE_PRIVATE);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        root.setPadding(pad, pad, pad, pad);

        TextView title = new TextView(this);
        title.setText("Unreal Championship 2 v1.0.0");
        title.setTextSize(24);
        root.addView(title);

        status = new TextView(this);
        status.setTextSize(16);
        status.setPadding(0, pad / 2, 0, pad);
        root.addView(status);

        Button choose = new Button(this);
        choose.setText("Choose game folder (with the Xbox .iso)");
        choose.setOnClickListener(v -> chooseFolder());
        root.addView(choose, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        Button play = new Button(this);
        play.setText("Play");
        play.setOnClickListener(v -> play());
        root.addView(play, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        setContentView(root);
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
        if (folder == null) {
            status.setText("No folder chosen. Tap Choose game folder and pick the folder containing the game's .iso file.");
        } else if (iso == null) {
            status.setText("Folder: " + folder + "\nNo .iso found there. Put the Xbox disc image in that folder.");
        } else {
            status.setText("Folder: " + folder + "\nISO: " + iso);
        }
        boolean all = Build.VERSION.SDK_INT < 30 || Environment.isExternalStorageManager();
        if (!all)
            status.append("\nAll-files access is not granted: tap Choose game folder and allow it.");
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
        if (req != PICK_TREE || res != RESULT_OK || data == null || data.getData() == null) return;
        String path = treeToPath(data.getData());
        if (path == null) {
            status.setText("Could not resolve the chosen folder to a filesystem path.");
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
