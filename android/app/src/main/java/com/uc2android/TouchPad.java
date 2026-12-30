package com.uc2android;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;
import android.util.SparseIntArray;

/** Xbox button bits 0..7, analog buttons 8..15, then two stick zones. */
final class TouchPad extends View {
    private static final String[] LABEL = {"↑","↓","←","→","Start","Back","LS","RS",
            "A","B","X","Y","Blk","Wht","LT","RT","L","R"};
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final SparseIntArray pointers = new SparseIntArray();
    private final float[] x = new float[18], y = new float[18];
    private float radius;
    private int mask, lx, ly, rx, ry;

    TouchPad(GameActivity activity) {
        super(activity);
        paint.setTextAlign(Paint.Align.CENTER);
        setContentDescription("Virtual game controller");
    }

    private void place(int id, float cx, float cy) { x[id] = cx; y[id] = cy; }
    private void diamond(int id, float cx, float cy) {
        place(id, cx, cy - 1.55f * radius);
        place(id + 1, cx, cy + 1.55f * radius);
        place(id + 2, cx - 1.55f * radius, cy);
        place(id + 3, cx + 1.55f * radius, cy);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        reset();
        float r = radius = Math.min(w / 20f, h / 13f);
        float base = h - 2.6f * r;
        place(16, 3 * r, base);
        place(17, w - 3 * r, base);
        diamond(0, 3 * r, base - 5 * r);
        diamond(8, w - 3 * r, base - 5 * r);
        // Face buttons use the original Xbox layout.
        place(8, w - 3 * r, base - 3.45f * r);
        place(9, w - 1.45f * r, base - 5 * r);
        place(11, w - 3 * r, base - 6.55f * r);
        place(4, w / 2f + 1.4f * r, h - 1.4f * r);
        place(5, w / 2f - 1.4f * r, h - 1.4f * r);
        for (int i = 0; i < 2; i++) {
            place(6 + i, i == 0 ? 6 * r : w - 6 * r, h - 1.5f * r);
            place(12 + i, i == 0 ? w - 5 * r : 5 * r, base - 8.7f * r);
            place(14 + i, i == 0 ? 2 * r : w - 2 * r, base - 8.7f * r);
        }
    }

    @Override protected void onDraw(Canvas c) {
        for (int i = 0; i < 18; i++) {
            boolean stick = i >= 16;
            paint.setColor((mask & (1 << i)) != 0 ? 0xcc268cc7 : 0x68081120);
            c.drawCircle(x[i], y[i], radius * (stick ? 2.15f : 0.87f), paint);
            paint.setColor(0xccffffff);
            paint.setTextSize(radius * (LABEL[i].length() > 2 ? 0.54f : 0.8f));
            if (stick) c.drawCircle(x[i] + (i == 16 ? lx : rx) * radius / 22000,
                    y[i] - (i == 16 ? ly : ry) * radius / 22000, radius * 0.6f, paint);
            else c.drawText(LABEL[i], x[i], y[i] - (paint.ascent() + paint.descent()) / 2, paint);
        }
    }

    void reset() {
        pointers.clear();
        mask = lx = ly = rx = ry = 0;
        GameActivity.controls(0, 0, 0, 0, 0);
        invalidate();
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked(), at = e.getActionIndex();
        if (action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_UP) {
            reset();
            return true;
        }
        if (action == MotionEvent.ACTION_POINTER_UP) pointers.delete(e.getPointerId(at));
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            float best = Float.MAX_VALUE;
            for (int i = 0; i < 18; i++) {
                float dist = (float)Math.hypot(e.getX(at) - x[i], e.getY(at) - y[i]);
                if (dist < radius * (i >= 16 ? 2.45f : 1.1f) && dist < best) {
                    best = dist;
                    pointers.put(e.getPointerId(at), i);
                }
            }
        }
        mask = lx = ly = rx = ry = 0;
        for (int i = 0; i < e.getPointerCount(); i++) {
            int id = pointers.get(e.getPointerId(i), -1);
            if (id < 0) continue;
            if (id < 16) { mask |= 1 << id; continue; }
            float dx = e.getX(i) - x[id], dy = y[id] - e.getY(i);
            double factor = 32767 / Math.max(radius * 1.55, Math.hypot(dx,dy));
            if (id == 16) { lx = (int)(dx * factor); ly = (int)(dy * factor); }
            else { rx = (int)(dx * factor); ry = (int)(dy * factor); }
        }
        GameActivity.controls(mask, lx, ly, rx, ry);
        invalidate();
        return true;
    }
}
