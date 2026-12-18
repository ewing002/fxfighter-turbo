package org.fxfighterport.turbo;

import android.graphics.*;
import android.view.*;
import java.util.*;
import org.portui.Ini;
import org.portui.Lang;

/** The on-screen buttons over the game: an eight-way ring on the left, PUNCH and KICK on the right (between the two: both), a small
 *  button at the top left that goes back, pauses or skips a video, and the menu button at the top right (PlayMenu). They are drawn
 *  here, translucent with icons, and can be moved and resized (edit mode); their places are kept in fxfighter.ini as touch_<name>=x,y,size
 *  (the centre as a share of the screen, the size as a factor). touchshow: 0 only the menu button, 1 hidden while a controller is used,
 *  2 always; touchalpha: how visible they are (percent). */
final class TouchPad extends View {
    private static final int L = 1, R = 2, U = 4, D = 8, PUNCH = 16, KICK = 32;
    private static final int INK = 0xFFECEEF5, ON = 0xFFFF9A2E, BACK = 0xFF0E1018;
    private static final int[] DIRS = {R, R | D, D, D | L, L, L | U, U, U | R};
    private static final String[] NAMES = {"pad", "punch", "kick", "esc", "menu"};
    private static final int PAD = 0, PU = 1, KI = 2, ESC = 3, MENU = 4;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final GameActivity activity;
    private final Ini ini;
    private final Map<Integer, Integer> hits = new HashMap<>();     // finger -> its punch / kick bits
    private final float[] cx = new float[5], cy = new float[5], size = new float[5], defX = new float[5], defY = new float[5];
    private float unit, base;                                        // base: the radius of PUNCH at size 1
    private int padPointer = -1, escPointer = -1, menuPointer = -1, dirs, sent, state, show = 1, alpha = 80;
    private boolean controls = true, buzz = true, edit, editOnly;
    private int picked = -1, dragPointer = -1;
    private float dragDx, dragDy;
    private final RectF[] editButtons = {new RectF(), new RectF(), new RectF(), new RectF()};
    private final RectF box = new RectF();

    TouchPad(GameActivity c, Ini settings) {
        super(c);
        activity = c;
        ini = settings;
        text.setTextAlign(Paint.Align.CENTER);
        text.setTypeface(Typeface.create("sans-serif", Typeface.BOLD));
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeCap(Paint.Cap.ROUND);
        line.setStrokeJoin(Paint.Join.ROUND);
        setFocusable(false);
        reload();
    }

    /** The visibility settings again (the menu changed them). */
    void reload() {
        ini.load();
        show = ini.get("touchshow", 1);
        alpha = Math.max(20, Math.min(100, ini.get("touchalpha", 80)));
        buzz = ini.get("touchbuzz", 1) != 0;
        if (show == 2) controls = true;
        if (getWidth() > 0) place();
        invalidate();
    }

    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { place(); }

    /** the default places, then the player's own */
    private void place() {
        int w = getWidth(), h = getHeight();
        if (w == 0) return;
        unit = h / 100f;
        float bar = Math.max((w - h * 4f / 3f) / 2, h * 0.42f);     // the strip beside the 4:3 menus
        float padR = Math.min(bar * 0.43f, 25 * unit), padX = Math.max(bar * 0.52f, padR + 4 * unit);
        base = Math.min(bar * 0.235f, 13 * unit);
        float off = base * 0.95f, kx = w - padX;
        defX[PAD] = padX; defY[PAD] = h - padR - 8 * unit;
        defX[PU] = kx - off; defY[PU] = defY[PAD] - off * 0.75f;
        defX[KI] = kx + off; defY[KI] = defY[PAD] + off * 0.75f;
        defX[ESC] = padX; defY[ESC] = 11 * unit;                     // high up in the side strips, like the DOS port
        defX[MENU] = w - padX; defY[MENU] = 11 * unit;
        for (int i = 0; i < 5; i++) {
            cx[i] = defX[i]; cy[i] = defY[i]; size[i] = 1;
            String[] v = ini.str("touch_" + NAMES[i], "").split(",");
            if (v.length == 3) try {
                cx[i] = Float.parseFloat(v[0]) * w; cy[i] = Float.parseFloat(v[1]) * h; size[i] = Math.max(0.5f, Math.min(2f, Float.parseFloat(v[2])));
            } catch (NumberFormatException ignored) { }
        }
        if (cy[MENU] - radius(MENU) < h * 0.15f) activity.osdRight((int) (w - cx[MENU] + radius(MENU) + 2 * unit));   // the FPS goes left of it
        else activity.osdRight(0);
    }

    private float radius(int i) { return (i == PAD ? base * 1.9f : i >= ESC ? base * 0.62f : base) * size[i]; }

    void setState(int s) {
        if (s == state) return;
        if (((s ^ state) & GameActivity.CINEMA) != 0) releaseAll();
        state = s;
        invalidate();
    }

    /** The buttons disappear when a controller is used (touchshow 1); the first touch brings them back. */
    void setControls(boolean on) {
        if (show == 2) on = true;
        if (on != controls) { if (!on) releaseAll(); controls = on; invalidate(); }
    }

    void releaseAll() {
        padPointer = escPointer = menuPointer = -1; dirs = 0; hits.clear();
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

    private boolean fighting() { return controls && show != 0 && !edit; }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (edit) return editTouch(e);
        int i = e.getActionIndex(), id = e.getPointerId(i);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: case MotionEvent.ACTION_POINTER_DOWN:
                if (!controls && show == 1 && !near(MENU, e.getX(i), e.getY(i), 1.5f)) { setControls(true); break; }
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
                if (id == menuPointer) { menuPointer = -1; activity.openMenu(); }
                hits.remove(id);
                break;
            case MotionEvent.ACTION_CANCEL: releaseAll(); break;
        }
        send();
        invalidate();
        return true;
    }

    private boolean near(int k, float x, float y, float more) { return Math.hypot(x - cx[k], y - cy[k]) < radius(k) * more; }

    private void press(int id, float x, float y) {
        if (near(MENU, x, y, 1.5f)) { menuPointer = id; buzz(); return; }
        if (fighting() && near(ESC, x, y, 1.5f)) { escPointer = id; buzz(); activity.escape(); return; }
        if ((GameActivity.state() & GameActivity.CINEMA) != 0) { GameActivity.tap(KeyEvent.KEYCODE_SPACE); return; }
        if (!fighting()) return;
        if (padPointer < 0 && near(PAD, x, y, 1.4f)) { padPointer = id; dirs = direction(x, y); return; }
        int a = action(x, y);
        if (a != 0) hits.put(id, a);
    }

    private void buzz() { if (buzz) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP); }

    private int action(float x, float y) {
        double p = Math.hypot(x - cx[PU], y - cy[PU]) / radius(PU), k = Math.hypot(x - cx[KI], y - cy[KI]) / radius(KI);
        if (Math.min(p, k) > 1.6) return 0;
        boolean close = Math.hypot(cx[PU] - cx[KI], cy[PU] - cy[KI]) < (radius(PU) + radius(KI)) * 1.3;
        if (close && Math.abs(p - k) < 0.35) return PUNCH | KICK;          // between the two: both
        return p < k ? PUNCH : KICK;
    }

    private int direction(float x, float y) {
        float dx = x - cx[PAD], dy = y - cy[PAD];
        if (Math.hypot(dx, dy) < radius(PAD) * 0.22f) return 0;
        return DIRS[(int) Math.round(Math.atan2(dy, dx) / (Math.PI / 4)) & 7];
    }

    // ---------------------------------------------------------------- moving and resizing
    /** only: opened from the launcher, Done goes back to it */
    void startEdit(boolean only) { releaseAll(); edit = true; editOnly = only; picked = -1; invalidate(); }
    boolean editing() { return edit; }

    private boolean editTouch(MotionEvent e) {
        int i = e.getActionIndex(), id = e.getPointerId(i);
        float x = e.getX(i), y = e.getY(i);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: case MotionEvent.ACTION_POINTER_DOWN:
                for (int b = 0; b < 4; b++) if (editButtons[b].contains(x, y)) { editButton(b); return true; }
                for (int k = 0; k < 5; k++) if (near(k, x, y, 1.1f)) { picked = k; dragPointer = id; dragDx = cx[k] - x; dragDy = cy[k] - y; buzz(); break; }
                break;
            case MotionEvent.ACTION_MOVE:
                int p = e.findPointerIndex(dragPointer);
                if (p >= 0 && picked >= 0) {
                    cx[picked] = Math.max(0, Math.min(getWidth(), e.getX(p) + dragDx));
                    cy[picked] = Math.max(0, Math.min(getHeight(), e.getY(p) + dragDy));
                }
                break;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_POINTER_UP: case MotionEvent.ACTION_CANCEL:
                if (id == dragPointer) dragPointer = -1;
                break;
        }
        invalidate();
        return true;
    }

    private void editButton(int b) {
        buzz();
        if (b <= 1 && picked >= 0) size[picked] = Math.max(0.5f, Math.min(2f, size[picked] + (b == 0 ? -0.1f : 0.1f)));
        if (b == 2) for (int k = 0; k < 5; k++) { cx[k] = defX[k]; cy[k] = defY[k]; size[k] = 1; }
        if (b == 3) {                                                 // Done: kept in fxfighter.ini
            ini.load();
            for (int k = 0; k < 5; k++)
                ini.set("touch_" + NAMES[k], String.format(Locale.ROOT, "%.4f,%.4f,%.2f", cx[k] / getWidth(), cy[k] / getHeight(), size[k]));
            edit = false;
            place();
            activity.editDone(editOnly);
        }
        invalidate();
    }

    // ---------------------------------------------------------------- drawing
    private int a(int v) { return v * alpha / 100; }

    @Override protected void onDraw(Canvas c) {
        boolean cinema = (state & GameActivity.CINEMA) != 0;
        line.setStrokeWidth(0.45f * unit);
        if (edit) { drawEdit(c); return; }
        plate(c, MENU, menuPointer >= 0);
        menuIcon(c, cx[MENU], cy[MENU], radius(MENU) * 0.5f, menuPointer >= 0);
        if (!fighting()) return;
        plate(c, ESC, escPointer >= 0);
        if (cinema) skipIcon(c, cx[ESC], cy[ESC], radius(ESC) * 0.45f, escPointer >= 0);
        else if ((state & GameActivity.FIGHT) != 0) pauseIcon(c, cx[ESC], cy[ESC], radius(ESC) * 0.45f, escPointer >= 0);
        else backIcon(c, cx[ESC], cy[ESC], radius(ESC) * 0.45f, escPointer >= 0);
        if (cinema) return;
        drawPad(c);
        boolean p = (sent & PUNCH) != 0, k = (sent & KICK) != 0;
        circle(c, cx[PU], cy[PU], radius(PU), p);
        fist(c, cx[PU], cy[PU] - radius(PU) * 0.14f, radius(PU) * 0.4f, p);
        label(c, Lang.t("PUNCH"), cx[PU], cy[PU] + radius(PU) * 0.58f, radius(PU) * 0.22f, p);
        circle(c, cx[KI], cy[KI], radius(KI), k);
        boot(c, cx[KI], cy[KI] - radius(KI) * 0.14f, radius(KI) * 0.4f, k);
        label(c, Lang.t("KICK"), cx[KI], cy[KI] + radius(KI) * 0.58f, radius(KI) * 0.22f, k);
    }

    private void drawPad(Canvas c) {
        float r = radius(PAD);
        circle(c, cx[PAD], cy[PAD], r, padPointer >= 0);
        fill.setColor(INK); fill.setAlpha(a(40));
        c.drawCircle(cx[PAD], cy[PAD], r * 0.2f, fill);
        for (int i = 0; i < 8; i++) {
            double an = i * Math.PI / 4;
            boolean d = dirs == DIRS[i];
            float ax = cx[PAD] + (float) Math.cos(an) * r * 0.7f, ay = cy[PAD] + (float) Math.sin(an) * r * 0.7f;
            fill.setColor(d ? ON : INK);
            fill.setAlpha(a(d ? 255 : 150));
            if (i % 2 == 1) { c.drawCircle(ax, ay, r * (d ? 0.08f : 0.035f), fill); continue; }
            c.save();
            c.translate(ax, ay);
            c.rotate(i * 45);
            float s = r * 0.15f;
            path.rewind();
            path.moveTo(s, 0); path.lineTo(-s * 0.7f, s * 0.95f); path.quadTo(-s * 0.35f, 0, -s * 0.7f, -s * 0.95f); path.close();
            c.drawPath(path, fill);
            c.restore();
        }
    }

    private void circle(Canvas c, float x, float y, float r, boolean on) {
        fill.setShader(new RadialGradient(x, y - r * 0.3f, r * 1.2f, on ? 0xFF6A3A10 : 0xFF2A3048, BACK, Shader.TileMode.CLAMP));
        fill.setAlpha(a(on ? 200 : 120));
        c.drawCircle(x, y, r, fill);
        fill.setShader(null);
        line.setColor(on ? ON : INK);
        line.setAlpha(a(on ? 255 : 110));
        c.drawCircle(x, y, r, line);
    }

    /** the small rounded plate of the top buttons */
    private void plate(Canvas c, int k, boolean on) {
        float r = radius(k);
        box.set(cx[k] - r, cy[k] - r * 0.8f, cx[k] + r, cy[k] + r * 0.8f);
        fill.setColor(on ? 0xFF6A3A10 : BACK);
        fill.setAlpha(a(on ? 200 : 120));
        c.drawRoundRect(box, r * 0.35f, r * 0.35f, fill);
        line.setColor(on ? ON : INK);
        line.setAlpha(a(on ? 255 : 110));
        c.drawRoundRect(box, r * 0.35f, r * 0.35f, line);
    }

    private void ink(boolean on) { fill.setColor(on ? ON : INK); fill.setAlpha(a(on ? 255 : 220)); line.setColor(on ? ON : INK); line.setAlpha(a(on ? 255 : 220)); }

    private void label(Canvas c, String s, float x, float y, float sz, boolean on) {
        text.setColor(on ? ON : INK);
        text.setAlpha(a(on ? 255 : 200));
        text.setTextSize(sz);
        c.drawText(s, x, y - (text.ascent() + text.descent()) / 2, text);
    }

    /** a fist seen from the front: four fingers, the thumb across them */
    private void fist(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        float w = s * 0.42f;
        for (int i = 0; i < 4; i++) { box.set(x - s + i * w * 1.18f, y - s * 0.8f, x - s + i * w * 1.18f + w, y + s * 0.15f); c.drawRoundRect(box, w * 0.5f, w * 0.5f, fill); }
        box.set(x - s * 0.95f, y - s * 0.05f, x + s * 0.95f, y + s * 0.75f);
        c.drawRoundRect(box, s * 0.3f, s * 0.3f, fill);
        fill.setColor(BACK); fill.setAlpha(a(180));
        box.set(x - s * 0.7f, y + s * 0.05f, x + s * 0.25f, y + s * 0.32f);
        c.drawRoundRect(box, s * 0.14f, s * 0.14f, fill);
    }

    /** a boot with its toe forward */
    private void boot(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        path.rewind();
        path.moveTo(x - s * 0.7f, y - s * 0.95f);
        path.lineTo(x + s * 0.05f, y - s * 0.95f);
        path.lineTo(x + s * 0.05f, y + s * 0.05f);
        path.quadTo(x + s * 1.05f, y + s * 0.1f, x + s * 1.05f, y + s * 0.55f);
        path.lineTo(x + s * 1.05f, y + s * 0.8f);
        path.lineTo(x - s * 0.8f, y + s * 0.8f);
        path.close();
        c.drawPath(path, fill);
        fill.setColor(BACK); fill.setAlpha(a(180));
        c.drawRect(x - s * 0.8f, y + s * 0.5f, x + s * 1.05f, y + s * 0.6f, fill);
    }

    private void pauseIcon(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        box.set(x - s * 0.7f, y - s, x - s * 0.15f, y + s); c.drawRoundRect(box, s * 0.15f, s * 0.15f, fill);
        box.set(x + s * 0.15f, y - s, x + s * 0.7f, y + s); c.drawRoundRect(box, s * 0.15f, s * 0.15f, fill);
    }
    private void backIcon(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        line.setStrokeWidth(s * 0.3f);
        c.drawLine(x - s, y, x + s, y, line);
        c.drawLine(x - s, y, x - s * 0.3f, y - s * 0.7f, line);
        c.drawLine(x - s, y, x - s * 0.3f, y + s * 0.7f, line);
        line.setStrokeWidth(0.45f * unit);
    }
    private void skipIcon(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        for (int i = 0; i < 2; i++) {
            float o = i * s * 0.9f - s * 0.9f;
            path.rewind(); path.moveTo(x + o, y - s * 0.75f); path.lineTo(x + o + s * 0.9f, y); path.lineTo(x + o, y + s * 0.75f); path.close();
            c.drawPath(path, fill);
        }
    }
    private void menuIcon(Canvas c, float x, float y, float s, boolean on) {
        ink(on);
        for (int i = -1; i <= 1; i++) {                               // three sliders: the settings
            float yy = y + i * s * 0.7f, k = i == -1 ? 0.35f : i == 0 ? -0.3f : 0.1f;
            line.setStrokeWidth(s * 0.18f);
            c.drawLine(x - s, yy, x + s, yy, line);
            c.drawCircle(x + k * s * 2, yy, s * 0.25f, fill);
        }
        line.setStrokeWidth(0.45f * unit);
    }

    private void drawEdit(Canvas c) {
        c.drawColor(0x66000000);
        for (int k = 0; k < 5; k++) {
            if (k == PAD) drawPad(c);
            else if (k == PU || k == KI) {
                circle(c, cx[k], cy[k], radius(k), k == picked);
                if (k == PU) fist(c, cx[k], cy[k], radius(k) * 0.42f, k == picked); else boot(c, cx[k], cy[k], radius(k) * 0.42f, k == picked);
            } else {
                plate(c, k, k == picked);
                if (k == MENU) menuIcon(c, cx[k], cy[k], radius(k) * 0.5f, k == picked); else pauseIcon(c, cx[k], cy[k], radius(k) * 0.45f, k == picked);
            }
            if (k == picked) { line.setColor(ON); line.setAlpha(255); c.drawCircle(cx[k], cy[k], radius(k) * 1.12f, line); }
        }
        int w = getWidth(), h = getHeight();
        text.setColor(INK); text.setAlpha(255);
        text.setTextSize(4.2f * unit);
        c.drawText(Lang.t("DRAG THE BUTTONS WHERE YOU WANT THEM"), w / 2f, h * 0.42f, text);
        text.setTextSize(3.4f * unit);
        c.drawText(Lang.t("- AND +: THE SIZE OF THE ONE TOUCHED LAST"), w / 2f, h * 0.49f, text);
        String[] b = {"-", "+", Lang.t("DEFAULT"), Lang.t("DONE")};
        float bw = 18 * unit, bh = 10 * unit, gap = 3 * unit, x0 = w / 2f - (bw * 4 + gap * 3) / 2, y0 = h * 0.56f;
        for (int i = 0; i < 4; i++) {
            editButtons[i].set(x0 + i * (bw + gap), y0, x0 + i * (bw + gap) + bw, y0 + bh);
            fill.setColor(i == 3 ? ON : BACK); fill.setAlpha(i == 3 ? 255 : 210);
            c.drawRoundRect(editButtons[i], 2 * unit, 2 * unit, fill);
            line.setColor(INK); line.setAlpha(160);
            c.drawRoundRect(editButtons[i], 2 * unit, 2 * unit, line);
            text.setColor(i == 3 ? 0xFF181008 : INK); text.setAlpha(255); text.setTextSize(i < 2 ? 6 * unit : 3.6f * unit);
            c.drawText(b[i], editButtons[i].centerX(), editButtons[i].centerY() - (text.ascent() + text.descent()) / 2, text);
        }
    }
}
