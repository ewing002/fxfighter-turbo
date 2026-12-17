package org.fxfighterport.turbo;

import android.content.Context;
import android.graphics.*;
import android.view.*;
import java.util.*;

/** On-screen buttons: an eight-way ring on the left, PUNCH and KICK on the right (between the two: both), and one small button
 *  at the top that goes back, opens the pause menu or skips a video. During a video a touch anywhere else skips it too. */
final class TouchPad extends View {
    private static final int L = 1, R = 2, U = 4, D = 8, PUNCH = 16, KICK = 32;
    private static final int INK = 0xFFD8E4F0, ON = 0xFFFF9A2E, BACK = 0xFF101828;
    private static final int[] DIRS = {R, R | D, D, D | L, L, L | U, U, U | R};

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final RectF esc = new RectF(), tmp = new RectF();
    private final GameActivity activity;
    private final Map<Integer, Integer> hits = new HashMap<>();     // finger -> its punch / kick bits
    private float unit, padX, padY, padR, px, py, kx, ky, br;
    private int padPointer = -1, escPointer = -1, dirs, sent, state;
    private boolean controls = true;

    TouchPad(GameActivity c) {
        super(c);
        activity = c;
        text.setTextAlign(Paint.Align.CENTER);
        text.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
        line.setStyle(Paint.Style.STROKE);
        setFocusable(false);
    }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
        unit = h / 100f;
        float bar = Math.max((w - h * 4f / 3f) / 2, h * 0.42f);     // the strip beside the 4:3 menus
        padR = Math.min(bar * 0.43f, 25 * unit);
        padX = Math.max(bar * 0.52f, padR + 4 * unit);
        padY = h - padR - 8 * unit;
        br = Math.min(bar * 0.235f, 13 * unit);
        float cx = w - padX, off = br * 0.95f;
        px = cx - off; py = padY - off * 0.75f;                     // PUNCH top left, KICK bottom right
        kx = cx + off; ky = padY + off * 0.75f;
        float sw = Math.min(bar * 0.4f, 20 * unit), sh = 10 * unit, top = 22 * unit;     // below the health bars
        esc.set(padX - sw / 2, top, padX + sw / 2, top + sh);
    }

    void setState(int s) {
        if (s == state) return;
        if (((s ^ state) & GameActivity.CINEMA) != 0) releaseAll();
        state = s;
        invalidate();
    }

    /** The buttons disappear when a controller is used; the first touch brings them back. */
    void setControls(boolean on) { if (on != controls) { if (!on) releaseAll(); controls = on; invalidate(); } }

    void releaseAll() {
        padPointer = escPointer = -1; dirs = 0; hits.clear();
        send();
        invalidate();
    }

    private void send() {
        int b = dirs;
        for (int h : hits.values()) b |= h;
        if (b == sent) return;
        if ((b & ~sent & (PUNCH | KICK)) != 0) buzz();
        sent = b;
        GameActivity.touch(b);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int i = e.getActionIndex(), id = e.getPointerId(i);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: case MotionEvent.ACTION_POINTER_DOWN:
                if (!controls) { setControls(true); break; }
                press(id, e.getX(i), e.getY(i));
                break;
            case MotionEvent.ACTION_MOVE:
                for (int p = 0; p < e.getPointerCount(); p++) {
                    int q = e.getPointerId(p);
                    if (q == padPointer) dirs = direction(e.getX(p), e.getY(p));
                    else if (hits.containsKey(q)) hits.put(q, action(e.getX(p), e.getY(p)));     // a finger can slide from one to the other
                }
                break;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_POINTER_UP:
                if (id == padPointer) { padPointer = -1; dirs = 0; }
                if (id == escPointer) escPointer = -1;
                hits.remove(id);
                break;
            case MotionEvent.ACTION_CANCEL: releaseAll(); break;
        }
        send();
        invalidate();
        return true;
    }

    private void press(int id, float x, float y) {
        tmp.set(esc); tmp.inset(-2 * unit, -2 * unit);
        if (tmp.contains(x, y)) { escPointer = id; buzz(); activity.escape(); return; }
        if ((GameActivity.state() & GameActivity.CINEMA) != 0) { GameActivity.tap(KeyEvent.KEYCODE_SPACE); return; }
        if (x < getWidth() / 2f) {
            if (padPointer < 0 && Math.hypot(x - padX, y - padY) < padR * 1.5f) { padPointer = id; dirs = direction(x, y); }
        } else {
            int a = action(x, y);
            if (a != 0) hits.put(id, a);
        }
    }

    private void buzz() { performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP); }

    private int action(float x, float y) {
        double p = Math.hypot(x - px, y - py) / br, k = Math.hypot(x - kx, y - ky) / br;
        if (Math.min(p, k) > 1.6) return 0;
        if (Math.abs(p - k) < 0.35) return PUNCH | KICK;            // between the two: both
        return p < k ? PUNCH : KICK;
    }

    private int direction(float x, float y) {
        float dx = x - padX, dy = y - padY;
        if (Math.hypot(dx, dy) < padR * 0.22f) return 0;
        return DIRS[(int) Math.round(Math.atan2(dy, dx) / (Math.PI / 4)) & 7];
    }

    @Override protected void onDraw(Canvas c) {
        if (!controls) return;
        line.setStrokeWidth(0.4f * unit);
        boolean cinema = (state & GameActivity.CINEMA) != 0, on = escPointer >= 0;
        fill.setColor(on ? ON : BACK);
        fill.setAlpha(on ? 120 : 80);
        c.drawRoundRect(esc, 2 * unit, 2 * unit, fill);
        line.setColor(on ? ON : INK);
        line.setAlpha(on ? 255 : cinema ? 60 : 120);
        c.drawRoundRect(esc, 2 * unit, 2 * unit, line);
        label(c, cinema ? "SKIP" : (state & GameActivity.FIGHT) != 0 ? "PAUSE" : "BACK", esc.centerX(), esc.centerY(), 4.4f * unit, INK, cinema ? 110 : 220);
        if (cinema) return;
        circle(c, padX, padY, padR, padPointer >= 0);
        for (int i = 0; i < 8; i++) {
            double a = i * Math.PI / 4;
            boolean d = dirs == DIRS[i];
            float ax = padX + (float) Math.cos(a) * padR * 0.72f, ay = padY + (float) Math.sin(a) * padR * 0.72f;
            fill.setColor(d ? ON : INK);
            fill.setAlpha(d ? 255 : 140);
            if (i % 2 == 1) { c.drawCircle(ax, ay, padR * (d ? 0.09f : 0.04f), fill); continue; }
            c.save();
            c.translate(ax, ay);
            c.rotate(i * 45);
            float s = padR * 0.15f;
            path.rewind();
            path.moveTo(s, 0); path.lineTo(-s * 0.8f, s); path.lineTo(-s * 0.8f, -s); path.close();
            c.drawPath(path, fill);
            c.restore();
        }
        button(c, px, py, "PUNCH", (sent & PUNCH) != 0);
        button(c, kx, ky, "KICK", (sent & KICK) != 0);
    }

    private void button(Canvas c, float x, float y, String s, boolean on) {
        circle(c, x, y, br, on);
        label(c, s, x, y, br * 0.5f, on ? ON : INK, 220);
    }

    private void label(Canvas c, String s, float x, float y, float size, int color, int alpha) {
        text.setColor(color);
        text.setAlpha(alpha);
        text.setTextSize(size);
        c.drawText(s, x, y - (text.ascent() + text.descent()) / 2, text);
    }

    private void circle(Canvas c, float x, float y, float r, boolean on) {
        fill.setColor(on ? ON : BACK);
        fill.setAlpha(on ? 70 : 80);
        c.drawCircle(x, y, r, fill);
        line.setColor(on ? ON : INK);
        line.setAlpha(on ? 255 : 120);
        c.drawCircle(x, y, r, line);
    }
}
