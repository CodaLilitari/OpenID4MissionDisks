package org.openid4.missiondisks;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.View;

/** The setup chart is drawn without accessing the player's movie files. */
final class OrbitView extends View {
    private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF oval = new RectF();
    private final Path globe = new Path();
    private final Shader atmosphere = new RadialGradient(0, 0, 90,
            new int[]{0xff081a2a, 0xff104054, 0xff217c80}, new float[]{0, .92f, 1},
            Shader.TileMode.CLAMP);

    OrbitView(Context context) {
        super(context);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        globe.addCircle(0, 0, 90, Path.Direction.CW);
    }

    @Override protected void onDraw(Canvas c) {
        float unit = getHeight() / 106f;
        c.translate(getWidth() * .66f, getHeight() + unit);
        c.scale(unit, unit);
        ink.setStyle(Paint.Style.FILL);
        ink.setColor(0xff7cabc2);
        for (int i = 1; i <= 95; ++i)
            c.drawCircle((97 * i) % 418 - 280, -((31 * i) % 109), i % 4 == 0 ? .9f : .45f, ink);
        c.save();
        c.rotate(-20);
        ink.setShader(atmosphere);
        c.drawCircle(0, 0, 90, ink);
        ink.setShader(null);
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth(.8f);
        ink.setColor(0xff4fbbb1);
        for (int i = 0; i < 180; ++i) {
            c.rotate(2);
            c.drawLine(0, -94, 0, i % 6 == 0 ? -100 : -96, ink);
        }
        c.clipPath(globe);
        ink.setColor(0xaa49aba9);
        for (int i = 1; i < 9; i++) {
            float w = (float)(90 * Math.sin(i * Math.PI / 18));
            oval.set(-w, -90, w, 90);
            c.drawOval(oval, ink);
            c.drawLine(-90, -w, 90, -w, ink);
            c.drawLine(-90, w, 90, w, ink);
        }
        c.drawLine(0, -90, 0, 90, ink);
        c.restore();
        c.rotate(18);
        ink.setColor(0xff70d4c9);
        oval.set(-169, -41, 169, 41);
        c.drawOval(oval, ink);
        ink.setColor(0xffffc56f);
        ink.setStrokeWidth(2);
        c.drawCircle(-119.5f, -29, 4, ink);
    }
}
