package org.openid4.missiondisks;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.List;

/** Only a catalog match gets a permanent name. Provider paths are never used as file names. */
final class DiskFiles {
    static final class Disk {
        final int number;
        final String title, subtitle, name, sha256;
        final int bytes;

        Disk(int number, String title, String subtitle, String name, int bytes, String sha256) {
            if (!name.matches("[a-zA-Z0-9_]+\\.exe") || bytes <= 0 || bytes > 4 * 1024 * 1024
                    || !sha256.matches("[0-9a-f]{64}")) throw new IllegalArgumentException("Invalid catalog");
            this.number = number;
            this.title = title;
            this.subtitle = subtitle;
            this.name = name;
            this.bytes = bytes;
            this.sha256 = sha256;
        }
    }

    private final File directory;
    private final List<Disk> disks;
    private final int maxSize;

    DiskFiles(File directory, List<Disk> disks) {
        this.directory = directory;
        this.disks = disks;
        int max = 0;
        for (Disk d : disks) max = Math.max(max, d.bytes);
        maxSize = max;
    }

    File path(Disk d) { return new File(directory, d.name); }

    private static String digest(InputStream input, FileOutputStream copy, int max) throws IOException {
        MessageDigest hash;
        try {
            hash = MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException impossible) {
            throw new AssertionError(impossible);
        }
        byte[] block = new byte[32768];
        int left = max;
        for (;;) {
            int n = input.read(block, 0, Math.min(block.length, left + 1));
            if (n < 0) break;
            if (n == 0 || n > left) return "";
            left -= n;
            hash.update(block, 0, n);
            if (copy != null) copy.write(block, 0, n);
        }
        StringBuilder hex = new StringBuilder(64);
        for (byte b : hash.digest()) {
            hex.append(Character.forDigit((b & 255) >> 4, 16));
            hex.append(Character.forDigit(b & 15, 16));
        }
        return hex.toString();
    }

    boolean verified(Disk d) {
        File f = path(d);
        if (f.length() != d.bytes) return false;
        try (InputStream input = new FileInputStream(f)) {
            return digest(input, null, d.bytes).equals(d.sha256);
        } catch (IOException e) {
            return false;
        }
    }

    Disk save(InputStream input) throws IOException {
        if (!directory.isDirectory() && !directory.mkdirs()) throw new IOException("Cannot create library");
        File staged = File.createTempFile("import-", ".part", directory);
        try {
            String sum;
            try (FileOutputStream copy = new FileOutputStream(staged)) {
                sum = digest(input, copy, maxSize);
                copy.getFD().sync();
            }
            for (Disk d : disks) {
                if (d.bytes == staged.length() && d.sha256.equals(sum)) {
                    Files.move(staged.toPath(), path(d).toPath(),
                            StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
                    return d;
                }
            }
            return null;
        } finally {
            if (staged.exists()) Files.deleteIfExists(staged.toPath());
        }
    }
}
