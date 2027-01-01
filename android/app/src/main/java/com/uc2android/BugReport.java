package com.uc2android;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashSet;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;

final class BugReport {
    static final String NEW_ISSUE = "https://github.com/soltros/uc2-android/issues/new";
    private BugReport() {}

    static String settings(Map<String, ?> prefs) {
        StringBuilder result = new StringBuilder();
        for (var entry : new TreeMap<>(prefs).entrySet()) {
            String key = entry.getKey();
            String value = String.valueOf(entry.getValue());
            if (key.matches("UC2_[A-Z0-9_]{1,32}") && value.matches("[a-zA-Z0-9.:_-]{1,24}"))
                result.append(key.substring(4)).append('=').append(value).append(' ');
        }
        return result.length() == 0 ? "Defaults" : result.toString().trim();
    }

    // Logs can contain paths, player names and arbitrary text. Only emit fixed event labels.
    static String events(File file) {
        Set<String> labels = new LinkedHashSet<>();
        try (RandomAccessFile in = new RandomAccessFile(file, "r")) {
            long size = in.length();
            byte[] tail = new byte[(int)Math.min(size, 65536)];
            in.seek(size - tail.length);
            in.readFully(tail);
            for (String line : new String(tail, StandardCharsets.UTF_8).split("\n")) {
                if (line.contains("cannot open the disc")) labels.add("Disc open failed");
                if (line.contains("cannot read default.xbe")) labels.add("XBE read failed");
                if (line.contains("Unsupported default.xbe")) labels.add("XBE revision mismatch");
                if (line.contains("boot: xbe base=")) labels.add("XBE loaded");
                if (line.contains("display: startup failed")) labels.add("Display startup failed");
                if (line.contains("vkCreateDevice failed")) labels.add("Vulkan device creation failed");
                if (line.contains("cannot create the swapchain")) labels.add("Swapchain creation failed");
                if (line.contains("uc2-run: fatal:")) labels.add("Fatal runtime error");
            }
        } catch (IOException | SecurityException unavailable) {
            return "Unavailable";
        }
        return labels.isEmpty() ? "No recognized events" : String.join(", ", labels);
    }

    static String draft(String version, String hardware, String gpu, String settings,
                        String exit, String events) {
        return "### What happened?\n\n\n### Steps to reproduce\n1. \n\n### Expected result\n\n"
            + "\n### Diagnostics\n- UC2 Android " + version + "\n- " + hardware
            + "\n- GPU / Vulkan: " + gpu + "\n- Last launch: " + exit
            + "\n- Settings: " + settings + "\n- Runtime log summary: " + events + "\n";
    }
}
