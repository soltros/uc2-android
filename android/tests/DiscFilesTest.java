package com.uc2android;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

public final class DiscFilesTest {
    interface Check { void run() throws IOException; }

    private static void rejects(Check check) throws IOException {
        try { check.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError("Expected storage error");
    }

    public static void main(String[] args) throws IOException {
        Locale.setDefault(Locale.forLanguageTag("tr-TR"));
        Path root = Files.createTempDirectory("uc2-test");
        try {
            File dir = root.toFile();
            Path sub = Files.createDirectories(root.resolve("one/two"));
            File a = Files.writeString(root.resolve("A.ISO"), "dummy").toFile();
            File b = Files.writeString(sub.resolve("B.iso"), "dummy").toFile();
            Files.createFile(root.resolve("empty.iso"));
            Files.writeString(Files.createDirectory(sub.resolve("three")).resolve("C.iso"), "dummy");
            assert DiscFiles.resolve(dir, "one/two").equals(sub.toFile());
            rejects(() -> DiscFiles.resolve(dir, "../"));
            assert DiscFiles.scan(dir, 2).equals(List.of(a, b));
            assert DiscFiles.scan(dir, 1).equals(List.of(a));
            Files.delete(a.toPath());
            rejects(() -> DiscFiles.prepare(dir, a));
            Files.createFile(root.resolve("uc2-data"));
            rejects(() -> DiscFiles.prepare(dir, b));
            Files.delete(root.resolve("uc2-data"));
            DiscFiles.prepare(dir, b);
            assert Files.isDirectory(root.resolve("uc2-data"));
        } finally {
            try (var entries = Files.walk(root)) {
                for (Path p : entries.sorted(Comparator.reverseOrder()).toList()) Files.delete(p);
            }
        }
    }
}
