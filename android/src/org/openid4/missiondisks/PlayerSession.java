package org.openid4.missiondisks;

import java.util.ArrayDeque;

/** One movie, one engine thread. The UI never waits for a Lingo handler. */
final class PlayerSession implements Runnable {
    static final int MOVE = 1, DOWN = 2, UP = 3, CANCEL = 4, ADVANCE = 5;
    static final int PAUSE = 6, RESUME = 7, MUTE = 8, SOUND = 9, STOP = 10;
    // Flags on DOWN only. Use the low nibble to decide which edges can be nested.
    static final int KIND = 15, DOUBLE = 16, OPTION = 32;
    static final int SHIFT = 10, ACTION_SHIFT = 2 * SHIFT;
    static final int MASK = (1 << SHIFT) - 1;
    private static final int LIMIT = 128;

    interface Listener {
        // Pixels are valid only for this call. Consume them before returning.
        void frame(PlayerSession source, int[] pixels, boolean waiting);
        void finished(PlayerSession source, String problem);
    }

    private final Listener listener;
    private final String file, pack;
    private final boolean hdAudio;
    final int scale;
    private final int disk;
    private final ArrayDeque<Integer> queue = new ArrayDeque<>();
    private volatile boolean stopped;
    private boolean paused, muted, sentPause, sentMute;

    PlayerSession(String file, int disk, Listener listener) {
        this(file, disk, listener, false, false, null);
    }

    PlayerSession(String file, int disk, Listener listener, boolean textures, boolean audio, String pack) {
        scale = textures ? 2 : 1;
        hdAudio = audio;
        this.pack = pack;
        this.file = file;
        this.disk = disk;
        this.listener = listener;
    }

    synchronized void input(int action, int x, int y) {
        if (paused || stopped) return;
        if (action == CANCEL || queue.size() >= LIMIT) {
            queue.clear();
            queue.add(CANCEL << ACTION_SHIFT);
            if ((action & KIND) != DOWN) {
                notifyAll();
                return;
            }
        }
        // Never coalesce across the edges of a press.
        if (action == MOVE && !queue.isEmpty() && (queue.peekLast() >>> ACTION_SHIFT) == MOVE) {
            queue.removeLast();
        }
        queue.add((action << ACTION_SHIFT) | ((x & MASK) << SHIFT) | (y & MASK));
        notifyAll();
    }

    synchronized void pause(boolean value) {
        if (paused == value) return;
        if (value) {
            queue.clear();
            queue.add(CANCEL << ACTION_SHIFT);
        }
        paused = value;
        notifyAll();
    }

    synchronized void mute(boolean value) {
        muted = value;
        notifyAll();
    }

    synchronized void stop() {
        stopped = true;
        queue.clear();
        notifyAll();
    }

    // Called from the native event loop and also from inside a synchronous
    // handler. A new press may only start on the outer loop.
    synchronized int poll(int timeoutMs, boolean nested) {
        for (;;) {
            if (stopped) return STOP << ACTION_SHIFT;
            if (sentPause != paused) {
                sentPause = paused;
                return (paused ? PAUSE : RESUME) << ACTION_SHIFT;
            }
            if (sentMute != muted) {
                sentMute = muted;
                return (muted ? MUTE : SOUND) << ACTION_SHIFT;
            }
            if (!paused && !queue.isEmpty()) {
                int kind = (queue.getFirst() >>> ACTION_SHIFT) & KIND;
                if (!nested || (kind != DOWN && kind != ADVANCE)) return queue.removeFirst();
            }
            if (timeoutMs <= 0) return 0;
            try {
                wait(timeoutMs);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                stopped = true;
            }
            timeoutMs = 0;
        }
    }

    private void present(int[] pixels, boolean waiting) {
        if (!stopped) listener.frame(this, pixels, waiting);
    }

    // No native pointer crosses threads or survives run().
    static native boolean checkPack(String path);
    static native String recipeProfile(String path);
    static native boolean prepareDisk(String root, int disk, boolean textures, boolean audio);
    private native String play(String file, int disk, boolean textures, boolean audio, String pack);

    @Override public void run() {
        if (stopped) return;
        String problem;
        try {
            System.loadLibrary("mission");
            problem = play(file, disk, scale == 2, hdAudio, pack);
        } catch (LinkageError | RuntimeException e) {
            problem = "Could not start the native player on this device.";
        }
        listener.finished(this, problem);
    }
}
