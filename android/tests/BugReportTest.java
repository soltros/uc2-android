package com.uc2android;

import java.nio.file.Files;
import java.util.Map;

public class BugReportTest {
    public static void main(String[] args) throws Exception {
        var file = Files.createTempFile("uc2", ".log");
        try {
            Files.writeString(file, "uc2-run: fatal: older event\n" + "x".repeat(65536)
                + "\nuc2-run: cannot open the disc /storage/Personal/Private.iso\n"
                + "display: startup failed: cannot create the swapchain\nPlayer: Private");
            String events = BugReport.events(file.toFile());
            assert events.equals("Disc open failed, Display startup failed, Swapchain creation failed");
            String settings = BugReport.settings(Map.of("UC2_AA", "fxaa", "folder", "Private",
                    "UC2_LOCATION", "/storage/Private", "UC2_RES_SCALE", "1.5"));
            assert settings.equals("AA=fxaa RES_SCALE=1.5");
            String body = BugReport.draft("1.0.3", "Android 14", "GPU Vulkan 1.3", settings, "Code 76", events);
            assert body.contains("Code 76") && body.contains("Vulkan 1.3") && !body.contains("Private");
            assert BugReport.settings(Map.of()).equals("Defaults");
        } finally { Files.delete(file); }
        assert BugReport.events(file.toFile()).equals("Unavailable");
    }
}
