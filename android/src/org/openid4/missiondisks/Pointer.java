package org.openid4.missiondisks;

/** Direct touch follows the finger. A trackpad gesture moves an independent
 * pointer, leaving it over a small target after the finger has lifted. */
final class Pointer {
    private final PlayerSession player;
    private final float slopSquared;
    private final int doubleTapMs;
    private long downTime, previousTime = -1;
    private int previousX, previousY;
    private boolean physicalAlt, nextOption;
    private float x = 320, y = 240, originX, originY, fingerX, fingerY;
    private boolean gesture, moved, pressed;

    Pointer(PlayerSession player, int slop, int doubleTapMs) {
        this.doubleTapMs = doubleTapMs;
        this.player = player;
        slopSquared = (float) slop * slop;
    }

    int x() { return (int) x; }
    int y() { return (int) y; }

    void prepare(long uptime, boolean alt) {
        downTime = uptime;
        physicalAlt = alt;
    }

    boolean toggleOption() {
        nextOption = !nextOption;
        return nextOption;
    }

    private void send(int action) {
        if (action == PlayerSession.DOWN) {
            // Keep nearby separate controls independent, even on a small screen.
            boolean twice = previousTime >= 0 && downTime >= previousTime
                    && downTime - previousTime <= doubleTapMs
                    && Math.abs(x() - previousX) <= 8 && Math.abs(y() - previousY) <= 8;
            if (twice) action |= PlayerSession.DOUBLE;
            if (physicalAlt || nextOption) action |= PlayerSession.OPTION;
            nextOption = false;
            previousTime = twice ? -1 : downTime;
            previousX = x();
            previousY = y();
        }
        player.input(action, x(), y());
    }

    void absolute(Viewport view, float px, float py, int action) {
        x = view.x(px);
        y = view.y(py);
        send(action);
    }

    void begin(float px, float py) {
        gesture = true;
        moved = pressed = false;
        originX = x;
        originY = y;
        fingerX = px;
        fingerY = py;
    }

    void move(Viewport view, float px, float py) {
        if (!gesture) return;
        float dx = px - fingerX, dy = py - fingerY;
        if (!moved && !pressed && dx * dx + dy * dy <= slopSquared) return;
        moved = true;
        x = Math.max(0, Math.min(Viewport.WIDTH - 1, originX + dx * Viewport.WIDTH / view.width));
        y = Math.max(0, Math.min(Viewport.HEIGHT - 1, originY + dy * Viewport.HEIGHT / view.height));
        send(PlayerSession.MOVE);
    }

    void hold() {
        if (!gesture || moved || pressed) return;
        pressed = true;
        send(PlayerSession.DOWN);
    }

    void end() {
        if (!gesture) return;
        hold(); // A short stationary tap is a click at the current pointer.
        if (pressed) send(PlayerSession.UP);
        gesture = false;
    }

    void reset() {
        gesture = false;
        previousTime = -1;
        nextOption = false;
    }

    void cancel() {
        reset();
        send(PlayerSession.CANCEL);
    }
}
