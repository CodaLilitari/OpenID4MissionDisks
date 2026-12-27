package org.openid4.missiondisks;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** An imported recipe selects a built-in profile and leaves any custom pack intact. */
final class HdPack {
    private static final int LIMIT = 512 * 1024 * 1024;
    final File file;

    HdPack(File directory) {
        file = new File(directory, "media.id4hd");
    }

    String save(InputStream input) throws IOException {
        if (input == null) throw new IOException("Could not open the pack");
        File part = File.createTempFile("hd-", ".part", file.getParentFile());
        try {
            byte[] block = new byte[65536];
            try (FileOutputStream out = new FileOutputStream(part)) {
                int total = 0, n;
                while ((n = input.read(block)) != -1) {
                    total += n;
                    if (n == 0 || total > LIMIT) throw new IOException("Invalid HD pack size");
                    out.write(block, 0, n);
                }
                out.getFD().sync();
            }
            System.loadLibrary("mission");
            if (part.length() <= 4096) {
                String recipe = PlayerSession.recipeProfile(part.getAbsolutePath());
                if (recipe != null) return recipe;
            }
            if (!PlayerSession.checkPack(part.getAbsolutePath())) throw new IOException("Invalid HD pack");
            Files.move(part.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING,
                    StandardCopyOption.ATOMIC_MOVE);
            return "custom";
        } finally {
            Files.deleteIfExists(part.toPath());
        }
    }
}
