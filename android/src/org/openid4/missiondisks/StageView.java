package org.openid4.missiondisks;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.InputDevice;
import android.view.KeyEvent;

/** All Android drawing happens on the UI thread. Playback can submit another
 * frame without waiting for a display refresh during an updateStage loop. */
final class StageView extends View {
    private final PlayerSession player;
    private final int[] pending;
    private final Bitmap bitmap;
    private final Rect destination = new Rect();
    private final Paint paint = new Paint();
    private Viewport viewport = new Viewport(0, 0);
    private final Pointer pointer;
    private final Runnable longPress;
    private final Paint cursor = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float density;
    private int finger = -1;
    private boolean pad, relative;
    private boolean dirty;

    StageView(Context context, PlayerSession player) {
        super(context);
        this.player = player;
        int width = player.scale * Viewport.WIDTH, height = player.scale * Viewport.HEIGHT;
        pending = new int[width * height];
        bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        pointer = new Pointer(player, ViewConfiguration.get(context).getScaledTouchSlop(),
                ViewConfiguration.getDoubleTapTimeout());
        longPress = pointer::hold;
        density = getResources().getDisplayMetrics().density;
        cursor.setStyle(Paint.Style.STROKE);
        setBackgroundColor(0xff03070a);
        setPadMode(false);
        setClickable(true);
        setFocusable(true);
        paint.setFilterBitmap(false);
    }

    void submit(int[] pixels) {
        synchronized (pending) {
            System.arraycopy(pixels, 0, pending, 0, pending.length);
            dirty = true;
        }
        postInvalidateOnAnimation();
    }

    @Override protected void onDraw(Canvas canvas) {
        synchronized (pending) {
            if (dirty) {
                bitmap.setPixels(pending, 0, bitmap.getWidth(), 0, 0, bitmap.getWidth(), bitmap.getHeight());
                dirty = false;
            }
        }
        canvas.drawBitmap(bitmap, null, destination, paint);
        if (pad) {
            // Draw above the game. The movie and its saved pixels never contain this overlay.
            float cx = viewport.left + (pointer.x() + .5f) * viewport.width / Viewport.WIDTH;
            float cy = viewport.top + (pointer.y() + .5f) * viewport.height / Viewport.HEIGHT;
            cursor.setColor(0xff060e14);
            cursor.setStrokeWidth(4 * density);
            canvas.drawCircle(cx, cy, 8 * density, cursor);
            cursor.setColor(0xff6ce9be);
            cursor.setStrokeWidth(2 * density);
            canvas.drawCircle(cx, cy, 8 * density, cursor);
            canvas.drawPoint(cx, cy, cursor);
        }
    }

    @Override protected void onSizeChanged(int w, int h, int oldWidth, int oldHeight) {
        cancelTouch();
        viewport = new Viewport(w, h);
        paint.setFilterBitmap(player.scale > 1 && (viewport.width % bitmap.getWidth() != 0
                || viewport.height % bitmap.getHeight() != 0));
        destination.set(viewport.left, viewport.top, viewport.left + viewport.width,
                viewport.top + viewport.height);
    }

    boolean toggleOption() { return pointer.toggleOption(); }

    void setPadMode(boolean enabled) {
        cancelTouch();
        pad = enabled;
        setContentDescription(pad
                ? "Slide to aim. Tap to click. Hold still, then drag to move objects."
                : "Mission screen. Tap to advance a card. Hold and drag to operate controls.");
        invalidate();
    }

    void cancelTouch() {
        removeCallbacks(longPress);
        if (finger != -1) pointer.cancel();
        else pointer.reset();
        finger = -1;
    }

    private void absolute(int action, MotionEvent event, int index) {
        pointer.absolute(viewport, event.getX(index), event.getY(index), action);
        if (pad) invalidate();
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            if (viewport.width == 0 || viewport.height == 0) return false;
            relative = pad && !e.isFromSource(InputDevice.SOURCE_MOUSE);
            if (!relative && !viewport.contains(e.getX(), e.getY())) return false;
            if (finger != -1) cancelTouch();
            finger = e.getPointerId(0);
            pointer.prepare(e.getEventTime(), (e.getMetaState() & KeyEvent.META_ALT_ON) != 0);
            if (relative) {
                pointer.begin(e.getX(), e.getY());
                postDelayed(longPress, ViewConfiguration.getLongPressTimeout());
            } else {
                absolute(PlayerSession.DOWN, e, 0);
            }
            return true;
        }
        if (action == MotionEvent.ACTION_CANCEL) {
            cancelTouch();
            return true;
        }
        if (finger == -1) return false;
        int i = e.findPointerIndex(finger);
        if (i < 0) {
            cancelTouch();
        } else if (action == MotionEvent.ACTION_MOVE) {
            if (relative) {
                pointer.move(viewport, e.getX(i), e.getY(i));
                invalidate();
            } else {
                absolute(PlayerSession.MOVE, e, i);
            }
        } else if ((action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_UP)
                && i == e.getActionIndex()) {
            if (relative) {
                removeCallbacks(longPress);
                pointer.move(viewport, e.getX(i), e.getY(i));
                pointer.end();
                invalidate();
            } else {
                absolute(PlayerSession.UP, e, i);
            }
            finger = -1;
            super.performClick();
        }
        return true;
    }

    @Override public boolean performClick() {
        super.performClick();
        if (pad) {
            pointer.prepare(android.os.SystemClock.uptimeMillis(), false);
            pointer.begin(0, 0);
            pointer.end();
        } else {
            player.input(PlayerSession.ADVANCE, 0, 0);
        }
        return true;
    }

    @Override public boolean onHoverEvent(MotionEvent e) {
        if (finger == -1 && e.getActionMasked() == MotionEvent.ACTION_HOVER_MOVE
                && viewport.contains(e.getX(), e.getY())) {
            absolute(PlayerSession.MOVE, e, 0);
            return true;
        }
        return super.onHoverEvent(e);
    }
}
