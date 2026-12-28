package org.openid4.missiondisks;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.util.zip.CRC32;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;

import static org.openid4.missiondisks.PlayerSession.*;

/** Plain JVM checks. No dependency on an Android system image or test framework. */
public final class PlayerTest implements PlayerSession.Listener {
    private static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }

    private static String sha256(byte[] data) throws Exception {
        StringBuilder result = new StringBuilder(64);
        for (byte b : MessageDigest.getInstance("SHA-256").digest(data)) {
            result.append(Character.forDigit((b & 255) >>> 4, 16));
            result.append(Character.forDigit(b & 15, 16));
        }
        return result.toString();
    }

    private static void storage(File dir) throws Exception {
        byte[] data = {1, 7, 22, 48};
        DiskFiles.Disk spec = new DiskFiles.Disk(1, "A", "B", "one.exe", data.length, sha256(data));
        DiskFiles files = new DiskFiles(dir, Collections.singletonList(spec));
        check(!files.verified(spec), "absent disk");
        for (int i = 0; i < 2; ++i)
            check(files.save(new ByteArrayInputStream(data)) == spec && files.verified(spec), "import or replace");
        for (byte[] bad : new byte[][]{{}, {1, 7, 22}, {2, 7, 22, 48}, {1, 7, 22, 48, 0}}) {
            check(files.save(new ByteArrayInputStream(bad)) == null, "invalid input");
            check(files.verified(spec), "kept original");
        }
        try {
            files.save(new InputStream() {
                @Override public int read() throws IOException { throw new IOException("disconnect"); }
            });
            throw new AssertionError("stream failure ignored");
        } catch (IOException expected) {
            check(files.verified(spec), "failed copy destroyed disk");
        }
        check(Arrays.equals(dir.list(), new String[]{spec.name}), "orphaned import");
        Files.write(files.path(spec).toPath(), new byte[]{0, 7, 22, 48});
        check(!files.verified(spec), "recheck cached file");
    }

    private static void controls() {
        Viewport p = new Viewport(320, 500), l = new Viewport(1000, 480);
        check(p.left == 0 && p.top == 130 && p.contains(0, 130) && !p.contains(0, 370), "portrait");
        check(l.left == 180 && l.top == 0 && l.contains(819, 479) && !l.contains(179, 0), "landscape");
        check(l.x(417) == 237 && l.y(357) == 357 && p.x(118.5f) == 237 && p.y(308.5f) == 357, "inverse scale");
        check(l.x(0) == 0 && l.y(501) == 479 && p.x(345) == 639 && p.y(0) == 0, "drag bounds");
        check(!new Viewport(0, 0).contains(0, 0), "unmeasured view");

        PlayerSession s = new PlayerSession("", 0, null);
        Pointer cursor = new Pointer(s, 6, 300);
        cursor.begin(20, 40);
        cursor.move(p, 14, 50);
        cursor.hold();
        cursor.end();
        check(cursor.x() == 308 && cursor.y() == 260 && s.poll(0, false) >>> ACTION_SHIFT == MOVE
                && s.poll(0, false) == 0, "sliding aims without a click");
        cursor.prepare(1000, false);
        cursor.begin(72, 20);
        cursor.move(p, 71, 19);
        cursor.end();
        check(s.poll(0, false) == (DOWN << ACTION_SHIFT | 308 << SHIFT | 260)
                && s.poll(0, false) >>> ACTION_SHIFT == UP, "tap keeps the aimed position");
        cursor.prepare(1600, false);
        cursor.begin(0, 0);
        cursor.hold();
        check(s.poll(0, false) >>> ACTION_SHIFT == DOWN, "hold presses immediately");
        cursor.move(l, 12, -20);
        cursor.end();
        check(s.poll(0, true) == (MOVE << ACTION_SHIFT | 320 << SHIFT | 240)
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "drag after a hold");
        cursor.begin(6, 6);
        cursor.cancel();
        cursor.hold();
        cursor.end();
        check(s.poll(0, true) >>> ACTION_SHIFT == CANCEL && s.poll(0, false) == 0, "cancelled long press");
        cursor.prepare(2000, true);
        cursor.absolute(l, 420, 180, DOWN);
        cursor.absolute(l, 420, 180, UP);
        check(s.poll(0, true) == 0 && s.poll(0, false) >>> ACTION_SHIFT == (DOWN | OPTION)
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "hardware Alt and nested edge");
        cursor.prepare(2199, false);
        cursor.absolute(l, 423, 181, DOWN);
        cursor.absolute(l, 423, 181, UP);
        check(s.poll(0, false) >>> ACTION_SHIFT == (DOWN | DOUBLE)
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "nearby double tap");
        check(cursor.toggleOption(), "arm Option");
        cursor.prepare(2250, false);
        cursor.begin(50, 50);
        cursor.end();
        check(s.poll(0, false) >>> ACTION_SHIFT == (DOWN | OPTION)
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "one-shot Option in pointer mode");
        cursor.prepare(2299, false);
        cursor.absolute(l, 433, 181, DOWN);
        cursor.absolute(l, 433, 181, UP);
        check(s.poll(0, false) >>> ACTION_SHIFT == DOWN
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "different targets and Option consumed");
        cursor.toggleOption();
        cursor.reset();
        cursor.prepare(2350, false);
        cursor.absolute(l, 433, 181, DOWN);
        cursor.absolute(l, 433, 181, UP);
        check(s.poll(0, false) >>> ACTION_SHIFT == DOWN
                && s.poll(0, true) >>> ACTION_SHIFT == UP, "reset clears modifiers and tap history");

        s.input(DOWN, 185, 241);
        s.input(MOVE, 190, 245);
        s.input(MOVE, 320, 200);
        s.input(UP, 320, 200);
        s.input(DOWN, 237, 357);
        check(s.poll(0, true) == 0, "nested press");
        check(s.poll(0, false) == (DOWN << ACTION_SHIFT | 185 << SHIFT | 241), "button edge");
        check(s.poll(0, true) == (MOVE << ACTION_SHIFT | 320 << SHIFT | 200), "coalesced move");
        check(s.poll(0, true) >>> ACTION_SHIFT == UP && s.poll(0, true) == 0, "nested release");
        s.pause(true);
        s.input(UP, 0, 0);
        check(s.poll(0, true) >>> ACTION_SHIFT == PAUSE && s.poll(0, true) == 0, "suspend");
        s.pause(false);
        check(s.poll(0, false) >>> ACTION_SHIFT == RESUME && s.poll(0, false) >>> ACTION_SHIFT == CANCEL,
                "resume clears capture");
        s.mute(true);
        check(s.poll(0, false) >>> ACTION_SHIFT == MUTE, "mute");
        s.mute(false);
        check(s.poll(0, false) >>> ACTION_SHIFT == SOUND, "unmute");
        s.input(DOWN, 5, 5);
        s.input(UP, 5, 5);
        s.input(CANCEL, 0, 0);
        check(s.poll(0, true) >>> ACTION_SHIFT == CANCEL && s.poll(0, false) == 0, "cancel stale clicks");
        for (int i = 0; i < 129; ++i) s.input(ADVANCE, 0, 0);
        check(s.poll(0, true) >>> ACTION_SHIFT == CANCEL, "bounded queue");
        s.pause(true);
        s.stop();
        check(s.poll(0, true) >>> ACTION_SHIFT == STOP, "stop wins over pause");
    }

    private static void pack(File directory) throws Exception {
        // One 2x2 RGB tile. Have native code validate the exact bytes the
        // importer copied, then try a corrupt replacement and a short read.
        byte[] bytes = new byte[84];
        ByteBuffer data = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
        data.put("ID4HD01\n".getBytes("US-ASCII")).putInt(1);
        // No game files here. Test recognition of a catalog key before import.
        data.put("98818b041dd108c7e46a9a97bce537fc6e0ebd3a".getBytes("US-ASCII"));
        data.putInt(1).putInt(1).putInt(2).putInt(2);
        CRC32 crc = new CRC32();
        crc.update(bytes, 12, 56);
        crc.update(bytes, 72, 12);
        data.putInt((int) crc.getValue());
        HdPack pack = new HdPack(directory);
        check(pack.save(new ByteArrayInputStream(bytes)).equals("custom"), "custom pack type");
        byte[] original = bytes.clone();
        for (String choice : new String[]{"Textures", "Sound", "Complete"}) {
            byte[] recipe = Files.readAllBytes(new File("packs", "HD-" + choice + ".id4recipe").toPath());
            check(pack.save(new ByteArrayInputStream(recipe)).equals(choice.toLowerCase(java.util.Locale.ROOT)),
                    "recipe identity");
            recipe[0] ^= 1;
            try {
                pack.save(new ByteArrayInputStream(recipe));
                throw new AssertionError("changed recipe accepted");
            } catch (IOException expected) {
                check(Arrays.equals(original, Files.readAllBytes(pack.file.toPath())), "recipe replaced custom pack");
            }
        }
        check(!prepareDisk(directory.getAbsolutePath(), 5, true, true), "prepared without original");
        byte[] unknown = bytes.clone();
        unknown[12] = (byte) '0';
        crc.reset();
        crc.update(unknown, 12, 56);
        crc.update(unknown, 72, 12);
        ByteBuffer.wrap(unknown).order(ByteOrder.LITTLE_ENDIAN).putInt(68, (int) crc.getValue());
        try {
            pack.save(new ByteArrayInputStream(unknown));
            throw new AssertionError("accepted an unknown projector");
        } catch (IOException expected) {
            check(Arrays.equals(original, Files.readAllBytes(pack.file.toPath())), "lost valid pack");
        }
        bytes[81] ^= 1;
        for (int length : new int[]{bytes.length, 20, 0}) {
            try {
                pack.save(new ByteArrayInputStream(bytes, 0, length));
                throw new AssertionError("accepted invalid pack");
            } catch (IOException expected) {
                check(Arrays.equals(original, Files.readAllBytes(pack.file.toPath())), "lost prior pack");
            }
        }
    }

    private int[] pixels;
    private boolean waiting, done;
    private String error;
    private int seq;
    private String[] turns;
    private int turnIndex;

    @Override public synchronized void frame(PlayerSession s, int[] rgb, boolean wait) {
        check(rgb.length == 640 * 480 * s.scale * s.scale, "dimensions");
        if (pixels == null) pixels = new int[rgb.length];
        System.arraycopy(rgb, 0, pixels, 0, rgb.length);
        waiting = wait;
        ++seq;
        // Observe each orientation on the engine thread. A slower test
        // thread could miss a view, or release the button one view too late.
        if (turns != null && turnIndex < turns.length) {
            try {
                if (turns[turnIndex].equals(rgb(pixels, 1, 1, 639, 479))) {
                    if (++turnIndex == turns.length) s.input(UP, 160, 390);
                }
            } catch (Exception e) {
                throw new AssertionError(e);
            }
        }
        notifyAll();
    }

    @Override public synchronized void finished(PlayerSession s, String problem) {
        error = problem;
        done = true;
        notifyAll();
    }

    private static String rgb(int[] pixels, int x0, int y0, int x1, int y1) throws Exception {
        byte[] bytes = new byte[(x1 - x0) * (y1 - y0) * 3];
        int p = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                int c = pixels[y * 640 + x];
                bytes[p++] = (byte) (c >> 16);
                bytes[p++] = (byte) (c >> 8);
                bytes[p++] = (byte) c;
            }
        }
        return sha256(bytes);
    }

    private synchronized int mark() { return seq; }

    private void await(int after, String phase, List<String> expected, boolean note, boolean card) throws Exception {
        // Hashing a full stage can be slow under software CPU emulation.
        long end = System.nanoTime() + Long.getLong("id4.test.waitSeconds", 20L) * 1_000_000_000L;
        String sum = "";
        while (System.nanoTime() < end) {
            int[] copy;
            synchronized (this) {
                check(!done, phase + " ended early " + error);
                if (seq <= after || (card && !waiting)) { wait(50); continue; }
                after = seq;
                copy = pixels.clone();
            }
            if (expected == null) {
                for (int pixel : copy) if (pixel != copy[0]) return;
            } else {
                sum = note ? rgb(copy, 112, 163, 283, 334) : rgb(copy, 1, 1, 639, 479);
                if (expected.contains(sum)) {
                    System.out.println(phase + " " + sum);
                    return;
                }
            }
        }
        throw new AssertionError(phase + " timeout, last sample " + sum);
    }

    private void cockpit(PlayerSession s, String[] args) throws Exception {
        int last = 0;
        for (int i = 0; i < 3; i++) {
            await(last, "card" + i, Collections.singletonList(args[3 + i]), false, true);
            last = mark();
            s.input(DOWN, 320, 240);
            s.input(UP, 320, 240);
        }
        List<String> closed = Arrays.asList(args[6].split(","));
        await(last, "cockpit", closed, false, false);
        last = mark();
        s.input(DOWN, 185, 241);
        await(last, "held", Collections.singletonList(args[7]), true, false);
        s.input(MOVE, 320, 200);
        s.pause(true);
        Thread.sleep(120);
        last = mark();
        Thread.sleep(90);
        check(mark() == last, "frames while paused");
        s.pause(false);
        await(last, "cancelled hold", closed, false, false);
        s.input(DOWN, 237, 357);
        await(mark(), "pressed", closed, false, false);
        s.input(CANCEL, 0, 0);
        await(mark(), "cancelled press", closed, false, false);
        last = mark();
        s.input(DOWN, 237, 357);
        s.input(UP, 237, 357);
        await(last, "panel", Arrays.asList(args[8].split(",")), false, false);
    }

    private void rotation(PlayerSession s, String[] args) throws Exception {
        s.input(MOVE, 606, 179);
        await(0, "menu", Collections.singletonList(args[3]), false, false);
        int last = mark();
        s.input(DOWN, 580, 263);
        s.input(UP, 580, 263);
        await(last, "viewer", Collections.singletonList(args[4]), false, false);
        // Let the frame script remove the menu highlight before pressing,
        // as in the reference. A down by itself leaves it on until release.
        last = mark();
        s.input(MOVE, 160, 390);
        await(last, "over arrow", Collections.singletonList(args[5]), false, false);
        synchronized (this) {
            turns = new String[]{args[6], args[7]};
            last = seq;
        }
        s.input(DOWN, 160, 390);
        await(last, "held rotation", Collections.singletonList(args[7]), false, false);
        synchronized (this) {
            check(turnIndex == turns.length, "missed intermediate view");
        }
        await(mark(), "released rotation", Collections.singletonList(args[7]), false, false);
    }

    private void nativeTest(String[] args) throws Exception {
        int number = Integer.parseInt(args[2]);
        boolean hd = args.length > 3 && args[3].equals("--hd");
        if (hd && number > 0) {
            System.loadLibrary("mission");
            check(prepareDisk(args[0], number, true, true), "disk setup failed");
        }
        PlayerSession s = new PlayerSession(args[1], Math.abs(number), this, hd, hd, null);
        s.mute(true);
        Thread thread = new Thread(s);
        thread.setDaemon(true);
        thread.start();
        try {
            if (number == 5 && !hd) cockpit(s, args);
            else if ((number == 8 || number == 9) && !hd) rotation(s, args);
            else if (number > 0) await(0, "first visible image", null, false, false);
            else {
                thread.join(5000);
                check(done && error != null && seq == 0, "invalid file reached the stage");
                return;
            }
        } finally {
            s.stop();
            thread.join(4000);
            check(!thread.isAlive(), "worker did not exit");
        }
        check(done && error == null, "native worker " + error);
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 1) {
            controls();
            File dir = new File(args[0], "library");
            storage(dir);
            pack(dir);
            new PlayerTest().nativeTest(new String[]{"", new File(dir, "one.exe").getPath(), "-1"});
            System.out.println("Android storage, input and invalid load passed");
        } else {
            new PlayerTest().nativeTest(args);
        }
    }
}
