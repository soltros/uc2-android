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
            super.onCreate(b);
            log("onCreate super returned");
        } catch (Throwable t) {
            logStack("onCreate threw", t);
            throw t;
        }
    }

    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_NOSENSOR);
        log("orientation locked to nosensor landscape (SDL asked " + w + "x" + h + ")");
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
        log("main: start");
        try {
            String library = getMainSharedObject();
            String function = getMainFunction();
            String[] arguments = getArguments();
            log("main: nativeRunMain library=" + library + " function=" + function);
            int r = SDLActivity.nativeRunMain(library, function, arguments);
            log("main: nativeRunMain returned " + r);
        } catch (Throwable t) {
            logStack("main threw", t);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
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
