package com.uc2android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.os.Build;
import android.system.Os;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.LinkedHashMap;
import java.util.Map;

/** A profile belongs to the device and is applied before SDL loads the runtime. */
final class Graphics {
    private final Activity owner;
    private final SharedPreferences prefs;
    private final Map<String, Button> buttons = new LinkedHashMap<>();
    private final Map<String, String> labels = new LinkedHashMap<>();
    private LinearLayout panel;
    private static final String[] PRESETS = {"Performance", "Balanced", "Quality", "Ultra", "Custom"};
    private static final String[] KEYS = {"RES_SCALE", "UPSCALER", "AA", "AF", "SHARPEN",
            "BLOOM", "BLOOM_STRENGTH", "SSAO", "HALF_AO", "FSR_PERCENT", "DYNAMIC", "FPS_LIMIT"};
    private static final String[][] VALUES = {
        {"1","bilinear","off","2","0","0","50","0","0","100","0","60"},
        {"1.5","fsr1","fxaa","4","25","1","50","0","0","80","0","60"},
        {"2","fsr1","smaa","8","30","1","100","1","1","100","0","60"},
        {"3","fsr1","smaa","16","35","1","100","1","0","100","0","60"}
    };

    Graphics(Activity activity) {
        owner = activity;
        prefs = owner.getSharedPreferences("graphics-" + Build.MODEL, Activity.MODE_PRIVATE);
    }

    void apply(boolean safe) throws android.system.ErrnoException {
        Os.setenv("XDG_CACHE_HOME", owner.getCacheDir().getAbsolutePath(), true);
        Os.setenv("LLVM_PROFILE_FILE", new java.io.File(owner.getFilesDir(), "uc2-%m.profraw").getPath(), true);
        // Clear temporary overrides when SDL starts again in the same process.
        for (String key : new String[]{"RES_SCALE","UPSCALER","AA","AF","BLOOM","SSAO",
                "DYNAMIC","OVERLAP","SHADER_CACHE","PACKS","FPS_LIMIT","VSYNC"})
            Os.unsetenv("UC2_" + key);
        for (Map.Entry<String, ?> e : prefs.getAll().entrySet()) {
            if (e.getKey().startsWith("UC2_"))
                Os.setenv(e.getKey(), e.getValue().toString(), true);
        }
        if (safe) {
            for (String key : new String[]{"BLOOM","SSAO","DYNAMIC","OVERLAP","SHADER_CACHE","PACKS"})
                Os.setenv("UC2_" + key, "0", true);
            Os.setenv("UC2_RES_SCALE", "1", true);
            Os.setenv("UC2_AF", "1", true);
            Os.setenv("UC2_AA", "off", true);
            Os.setenv("UC2_UPSCALER", "bilinear", true);
            Os.setenv("UC2_VSYNC", "on", true);
            Os.setenv("UC2_FPS_LIMIT", "30", true);
        } else if (enabled("BATTERY", false)) {
            Os.setenv("UC2_FPS_LIMIT", "30", true);
            Os.setenv("UC2_DYNAMIC", "1", true);
            Os.setenv("UC2_BLOOM", "0", true);
            Os.setenv("UC2_SSAO", "0", true);
        }
    }

    boolean enabled(String key, boolean fallback) {
        return prefs.getString("UC2_" + key, fallback ? "1" : "0").equals("1");
    }

    private void section(String name) {
        panel.addView(Ui.sectionLabel(owner, name));
    }

    private void setting(String key, String label, String initial, String... values) {
        String id = "UC2_" + key;
        Button b = Ui.rowButton(owner, "");
        panel.addView(b);
        labels.put(id, label);
        buttons.put(id, b);
        b.setTag(initial);
        String[] names = values.clone();
        for (int i = 0; i < names.length; i++) names[i] = describe(id, names[i]);
        b.setOnClickListener(v -> new AlertDialog.Builder(owner)
            .setTitle(label)
            .setSingleChoiceItems(names, java.util.Arrays.asList(values).indexOf(prefs.getString(id, initial)),
                (dialog, index) -> {
                    SharedPreferences.Editor edit = prefs.edit().putString(id, values[index]);
                    if (key.equals("PRESET") && index < VALUES.length) {
                        for (int j = 0; j < KEYS.length; j++) edit.putString("UC2_" + KEYS[j], VALUES[index][j]);
                    } else if (java.util.Arrays.asList(KEYS).contains(key)) {
                        edit.putString("UC2_PRESET", "Custom");
                    }
                    edit.apply();
                    refresh();
                    dialog.dismiss();
                }).show());
    }

    private String describe(String id, String value) {
        if (id.equals("UC2_RES_SCALE")) return value.equals("0") ? "Match display (up to 4×)" : value + "×";
        if (id.equals("UC2_FPS_LIMIT") && value.equals("0")) return "Unlimited";
        if (id.matches("UC2_(OVERLAP|DYNAMIC|SSAO|HALF_AO|BLOOM|PACKS|OVERLAY|THERMAL|BATTERY|REFRESH|TOUCH|SWAP|INVERT|SHADER_CACHE)"))
            return value.equals("1") ? "On" : "Off";
        return value;
    }

    private void refresh() {
        buttons.forEach((id, b) -> b.setText(labels.get(id) + "    " +
            describe(id, prefs.getString(id, (String)b.getTag()))));
    }

    private void toggle(String key, String label, boolean value) {
        setting(key, label, value ? "1" : "0", "0", "1");
    }

    void refreshPanel() {
        refresh();
    }

    public android.view.View build() {
        buttons.clear();
        labels.clear();
        ScrollView scroll = new ScrollView(owner);
        panel = new LinearLayout(owner);
        panel.setOrientation(LinearLayout.VERTICAL);
        int side = Ui.dp(owner, 16);
        panel.setPadding(side, 0, side, Ui.dp(owner, 24));
        scroll.addView(panel);
        section("Picture");
        setting("PRESET", "Preset", "Custom", PRESETS);
        setting("RES_SCALE", "Internal resolution", "1", "0","1","1.25","1.5","1.75","2","2.5","3","3.5","4");
        toggle("DYNAMIC", "Dynamic resolution · 1× to chosen scale", false);
        setting("ASPECT", "Aspect ratio", "auto", "auto","4:3","3:2","16:10","16:9","18:9","19.5:9","20:9","21:9","32:9","stretch");
        setting("FOV", "Horizontal FOV at 4:3 (degrees)", "90", "70","80","85","90","95","100","105","110","120");
        setting("UPSCALER","Scaling filter","fsr1","bilinear","nearest","integer","bicubic","lanczos","fsr1");
        setting("FSR_PERCENT","FSR output (%)","100","60","70","80","90","100");
        setting("SHARPEN","Sharpening (%)","30","0","10","20","25","30","35","40","50","75","100");
        setting("AA","Anti-aliasing","off","off","fxaa","smaa");
        setting("FILTER","Texture filter","default","default","bilinear","trilinear");
        setting("AF","Anisotropic filtering (×)","16","1","2","4","8","16");
        toggle("PACKS","HD texture packs",true);
        section("Lighting and color");
        toggle("BLOOM","Bloom",true);
        setting("BLOOM_STRENGTH","Bloom intensity (%)","100","25","50","75","100","125","150","200");
        setting("BLOOM_THRESHOLD","Bloom threshold (%)","60","20","40","50","60","70","80","90");
        toggle("SSAO","Ambient occlusion",false);
        toggle("HALF_AO","Half-resolution occlusion",false);
        for (String key : new String[]{"Contrast","Saturation","Gamma"})
            setting(key.toUpperCase(java.util.Locale.ROOT),key + " (%)","100","50","75","90","95","100","105","110","125","150");
        section("Pacing and power");
        setting("FPS_LIMIT","Frame limit","60","30","40","45","50","60","0");
        setting("VSYNC","VSync","on","on","mailbox","off");
        toggle("OVERLAP","Overlap CPU recording · experimental",false);
        toggle("REFRESH","Align frame limit to display refresh",false);
        toggle("BATTERY","Battery saver · 30 FPS, effects off",false);
        toggle("THERMAL","Reduce load when hot",true);
        toggle("OVERLAY","FPS, frame time and GPU information",false);
        toggle("SHADER_CACHE","Shader cache",true);
        section("Controls");
        toggle("TOUCH","On-screen controller",false);
        toggle("INVERT","Invert controller look Y",false);
        toggle("SWAP","Swap controller A and B",false);
        setting("DEADZONE","Controller dead zone (%)","15","0","5","10","15","20","25","30","35","40");
        refresh();
        return scroll;
    }
}
