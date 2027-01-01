package com.uc2android;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

final class DiscFiles {
    private DiscFiles() {}

    static File resolve(File root, String relative) throws IOException {
        File base = root.getCanonicalFile();
        File dir = new File(base, relative).getCanonicalFile();
        if (!dir.equals(base) && !dir.getPath().startsWith(base.getPath() + File.separator))
            throw new IOException("Folder is outside the selected volume.");
        if (!dir.isDirectory() || !dir.canRead()) throw new IOException("Cannot read this folder.");
        return dir;
    }

    static boolean readable(File f) {
        return f.getName().toLowerCase(Locale.ROOT).endsWith(".iso")
                && f.isFile() && f.canRead() && f.length() > 0;
    }

    static List<File> scan(File dir, int depth) throws IOException {
        File[] files = dir.listFiles();
        if (files == null) throw new IOException("Cannot list " + dir.getName());
        List<File> images = new ArrayList<>();
        for (File f : files) {
            if (Thread.currentThread().isInterrupted()) break;
            if (readable(f)) images.add(f);
            else if (depth > 0 && f.isDirectory() && f.canRead()) {
                try { images.addAll(scan(f, depth - 1)); }
                catch (IOException inaccessible) { /* Other subfolders can still be used. */ }
            }
        }
        images.sort(File::compareTo);
        return images;
    }

    static void prepare(File folder, File iso) throws IOException {
        if (!folder.isDirectory() || !readable(iso))
            throw new IOException("Disc missing or unreadable. Choose the game folder again.");
        File dir = new File(folder, "uc2-data");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot create uc2-data.");
        File probe = File.createTempFile("uc2", ".tmp", dir);
        if (!probe.delete()) throw new IOException("Cannot remove test file in uc2-data.");
    }
}
