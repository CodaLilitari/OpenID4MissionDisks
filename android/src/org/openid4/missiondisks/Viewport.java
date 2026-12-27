package org.openid4.missiondisks;

/** The image and its input coordinates share one letterboxed rectangle. */
final class Viewport {
    static final int WIDTH = 640, HEIGHT = 480;
    final int left, top, width, height;

    Viewport(int w, int h) {
        width = Math.min(w, h * WIDTH / HEIGHT);
        height = Math.min(h, w * HEIGHT / WIDTH);
        left = (w - width) / 2;
        top = (h - height) / 2;
    }

    boolean contains(float x, float y) {
        return x >= left && x < left + width && y >= top && y < top + height;
    }

    int x(float px) { return map(px - left, width, WIDTH); }
    int y(float py) { return map(py - top, height, HEIGHT); }

    private static int map(float offset, int span, int units) {
        return Math.min(units - 1, Math.max(0, (int) (offset * units / Math.max(1, span))));
    }
}
