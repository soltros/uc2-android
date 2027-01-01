package com.uc2android;

import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

public class GameActivity extends SDLActivity {
    private static final String TAG = "uc2android";
    private String iso;
    private String dataDir;
    private static native String stats(int heat);
    static native void controls(int buttons, int lx, int ly, int rx, int ry);
    private static native void saveProfile();
    private TouchPad pad;
    private android.widget.TextView hud;
    private Graphics graphics;
    private long previous, frames;
    private boolean profile;

    private final Runnable update = new Runnable() {
        @Override public void run() {
            int heat = graphics.enabled("THERMAL", true)
                ? getSystemService(android.os.PowerManager.class).getCurrentThermalStatus() : 0;
            String[] f = stats(heat).split("[|]", 6);
            long now = android.os.SystemClock.elapsedRealtime(), count = Long.parseLong(f[0]);
            int percent = Integer.parseInt(f[3]);
            String msg = percent >= 0 ? "Loading shaders  " + percent + "%" : "";
            if (graphics.enabled("OVERLAY", false) && previous != 0 && now > previous) {
                double fps = 1000.0 * (count - frames) / (now - previous);
                msg += String.format(Locale.US, "%s%.1f FPS   %.1f ms   GPU %s   %s%%   %s dropped%s%n%s",
                    msg.isEmpty() ? "" : "\n", fps, fps > 0 ? 1000 / fps : 0,
                    f[1].equals("0") ? "—" : String.format(Locale.US, "%.1f ms", Integer.parseInt(f[1])/1000.0),
                    f[2], f[4], heat >= 3 ? "   Hot" : "", f[5]);
            }
            android.content.SharedPreferences prefs = getSharedPreferences("launcher", MODE_PRIVATE);
            if (!f[5].isEmpty() && !f[5].equals(prefs.getString("gpu", "")))
                prefs.edit().putString("gpu", f[5]).apply();
            hud.setText(msg);
            hud.setVisibility(msg.isEmpty() ? android.view.View.INVISIBLE : android.view.View.VISIBLE);
            previous = now;
            frames = count;
            hud.postDelayed(this, percent >= 0 ? 150 : 750);
        }
    };

    private void installHud() {
        try { stats(0); }
        catch (UnsatisfiedLinkError e) { logStack("Rebuild libuc2rt.so", e); return; }
        if (graphics.enabled("TOUCH", false)) {
            pad = new TouchPad(this);
            addContentView(pad, new android.widget.FrameLayout.LayoutParams(-1, -1));
        }
        hud = new android.widget.TextView(this);
        hud.setTextColor(0xffffffff);
        hud.setBackgroundColor(0x99000000);
        hud.setPadding(16, 6, 16, 6);
        hud.setTextSize(12);
        addContentView(hud, new android.widget.FrameLayout.LayoutParams(-2, -2,
                android.view.Gravity.TOP | android.view.Gravity.CENTER_HORIZONTAL));
        profile = true;
    }

    @Override
    protected void onPause() {
        if (hud != null) hud.removeCallbacks(update);
        if (pad != null) pad.reset();
        super.onPause();
        if (profile) {
            try { saveProfile(); } catch (UnsatisfiedLinkError absent) { profile = false; }
        }
    }

    private void log(String msg) {
        Log.i(TAG, msg);
        if (dataDir == null) return;
        try {
            File dir = new File(dataDir);
            dir.mkdirs();
            FileWriter fw = new FileWriter(new File(dir, "launch.log"), true);
            String ts = new SimpleDateFormat("HH:mm:ss.SSS", Locale.US).format(new Date());
            fw.write(ts + " " + msg + "\n");
            fw.close();
        } catch (Throwable ignored) {
        }
    }

    private void logStack(String what, Throwable t) {
        StringWriter sw = new StringWriter();
        t.printStackTrace(new PrintWriter(sw));
        log(what + ": " + sw);
    }

    @Override
    protected void onCreate(Bundle b) {
        Intent i = getIntent();
        iso = i.getStringExtra("iso");
        dataDir = i.getStringExtra("data_dir");
        log("onCreate sdk=" + Build.VERSION.SDK_INT + " iso=" + iso + " dataDir=" + dataDir);
        try {
            graphics = new Graphics(this);
            try { graphics.apply(i.getBooleanExtra("safe", false)); }
            catch (android.system.ErrnoException e) { logStack("settings", e); }
            super.onCreate(b);
            if (!mBrokenLibraries) installHud();
            log("onCreate super returned");
        } catch (Throwable t) {
            logStack("onCreate threw", t);
            throw t;
        }
    }

    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR);
        log("orientation follows sensor (SDL asked " + w + "x" + h + ")");
    }

    @Override
    protected String[] getLibraries() {
        String[] libs = new String[] {"SDL3", "uc2rt", "uc2_game", "main"};
        log("getLibraries " + Arrays.toString(libs));
        return libs;
    }

    @Override
    protected String[] getArguments() {
        String game = getApplicationInfo().nativeLibraryDir + "/libuc2_game.so";
        String[] args = new String[] {"--iso", iso, "--game", game, "--data-dir", dataDir, "--log", dataDir + "/uc2.log"};
        log("getArguments " + Arrays.toString(args));
        return args;
    }

    @Override
    protected void main() {
        android.content.SharedPreferences prefs = getSharedPreferences("launcher", MODE_PRIVATE);
        String settings = BugReport.settings(getSharedPreferences("graphics-" + Build.MODEL, MODE_PRIVATE).getAll());
        if (getIntent().getBooleanExtra("safe", false)) settings = "Safe mode over saved settings: " + settings;
        prefs.edit().putString("launchGraphics", settings).putString("reportExit", "No failure recorded")
                .putLong("started", System.currentTimeMillis())
                .putInt("pid", android.os.Process.myPid()).remove("failure").commit();
        log("main: start");
        try {
            String library = getMainSharedObject();
            String function = getMainFunction();
            String[] arguments = getArguments();
            log("main: nativeRunMain library=" + library + " function=" + function);
            int r = SDLActivity.nativeRunMain(library, function, arguments);
            log("main: nativeRunMain returned " + r);
            String error = switch (r) {
                case 0 -> null;
                case 2 -> "Could not open the game, disc or log. Check storage access and export diagnostics.";
                case 3 -> "Missing, unreadable or unsupported default.xbe. Use the USA/Europe UC2 release listed in the README.";
                case 4 -> "Cannot read the Xbox disc. Check that the ISO is complete and uncompressed.";
                case 76 -> "Could not start SDL or Vulkan. Check Vulkan 1.3 support and export diagnostics.";
                case 74 -> "Could not initialize guest memory or threads.";
                default -> "Game exited with code " + r + ".";
            };
            prefs.edit().remove("started").putString("failure", error)
                    .putString("reportExit", "Code " + r + (error == null ? "" : " — " + error)).apply();
        } catch (Throwable t) {
            logStack("main threw", t);
            prefs.edit().remove("started").putString("failure", "Game startup failed. " + t)
                    .putString("reportExit", "Startup exception: " + t.getClass().getSimpleName()).apply();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (hud != null) { previous = 0; hud.post(update); }
        log("onResume");
    }

    @Override
    protected void onStop() {
        log("onStop");
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        log("onDestroy");
        super.onDestroy();
    }
}
