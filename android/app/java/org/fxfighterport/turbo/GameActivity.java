package org.fxfighterport.turbo;

import android.os.*;
import android.view.*;
import java.io.*;
import java.util.*;
import org.libsdl.app.SDLActivity;
import org.portui.*;

/** SDL runs the game (libmain.so) on a thread of its own; the on-screen buttons lie over its picture. A process of its own (":game"), so
 *  that every start is a clean one. The arguments come from the launcher: --benchmark, --tune <fps>, --touch-edit (only the buttons'
 *  editor, then back). */
public class GameActivity extends SDLActivity {
    /** Bits of nativeState(): a match is on; it is paused; a video, the credits or the demo is on. */
    static final int FIGHT = 1, PAUSED = 4, CINEMA = 8;

    private TouchPad pad;
    private PlayMenu menu;
    private Ini ini;
    private boolean editOnly;
    private final Handler handler = new Handler(Looper.getMainLooper());

    /** Buttons of player 1: left, right, up, down, punch, kick (bits 0..5). */
    static native void nativeTouch(int bits);
    static native int nativeState();
    /** A setting of the drop-down menu, for the game (main.c setting()): "menu" 1 / 0 stops and starts the game. */
    static native void nativeSetting(String key, int value);

    static void touch(int bits) { if (!mBrokenLibraries) nativeTouch(bits); }
    static int state() { return mBrokenLibraries ? 0 : nativeState(); }
    static void setting(String k, int v) { if (!mBrokenLibraries) nativeSetting(k, v); }

    static void tap(int keycode) {
        if (mBrokenLibraries) return;
        onNativeKeyDown(keycode);
        onNativeKeyUp(keycode);
    }

    @Override protected String[] getLibraries() { return new String[]{"SDL2", "main"}; }

    /** FIGHT.PAC, the launcher's options, and for tests the lines of args.txt next to it (options and FX_NAME=value). */
    @Override protected String[] getArguments() {
        File dir = LauncherActivity.gameDir(this);
        List<String> a = new ArrayList<>(Collections.singletonList(new File(dir, "FIGHT.PAC").getPath()));
        String[] extra = getIntent().getStringArrayExtra("args");
        if (extra != null) for (String s : extra) if (!s.equals("--touch-edit")) a.add(s);
        File f = new File(dir, "args.txt");
        if (f.isFile())
            try (BufferedReader r = new BufferedReader(new FileReader(f))) {
                for (String s; (s = r.readLine()) != null; ) if (!s.trim().isEmpty()) a.add(s.trim());
            } catch (IOException ignored) { }
        return a.toArray(new String[0]);
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mBrokenLibraries) return;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        ini = new Ini(new File(getFilesDir(), "fxfighter.ini"));
        Lang.load(this, ini.str("language", ""));
        pad = new TouchPad(this, ini);
        addContentView(pad, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        String[] extra = getIntent().getStringArrayExtra("args");
        editOnly = extra != null && Arrays.asList(extra).contains("--touch-edit");
        if (editOnly) handler.postDelayed(() -> { setting("menu", 1); pad.startEdit(true); }, 600);
        handler.postDelayed(poll, 300);
    }

    @Override public void onWindowFocusChanged(boolean on) { super.onWindowFocusChanged(on); if (on) Ui.hideBars(getWindow()); }

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            if (isFinishing() || pad == null) return;
            pad.setState(state());
            handler.postDelayed(this, 150);
        }
    };

    @Override protected void onPause() {
        if (pad != null) {
            pad.releaseAll();
            if (!isFinishing() && (state() & FIGHT) != 0 && menu == null && !pad.editing()) openMenu();    // coming back, the menu is waiting
        }
        super.onPause();
    }

    @Override protected void onDestroy() {
        handler.removeCallbacks(poll);
        if (menu != null) menu.dismiss();
        super.onDestroy();
        System.exit(0);                                     // its own process: the next start must be a clean one
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        boolean gamepad = e.isFromSource(InputDevice.SOURCE_GAMEPAD);
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && !gamepad) {      // SDL's surface would swallow it
            if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled()) escape();
            return true;
        }
        if (pad != null && gamepad && e.getAction() == KeyEvent.ACTION_DOWN) pad.setControls(false);
        return super.dispatchKeyEvent(e);
    }

    @Override public void onBackPressed() { escape(); }

    /** Esc: one step back in the menus, skips the videos; during a match the menu opens (the game stands still behind it). */
    void escape() {
        if (pad != null && pad.editing()) return;
        if ((state() & FIGHT) == 0) { tap(KeyEvent.KEYCODE_ESCAPE); return; }
        openMenu();
    }

    /** The drop-down menu: the small button at the top right, the Back key in a match, or the controller's menu button (android.c). */
    public void openMenu() {
        runOnUiThread(() -> {
            if (isFinishing() || menu != null || pad == null || pad.editing()) return;
            pad.releaseAll();
            setting("menu", 1);
            menu = PlayMenu.open(this, ini, (state() & FIGHT) != 0);
            menu.show();
        });
    }
    void menuClosed(boolean edit) {
        menu = null;
        pad.reload();
        if (edit) pad.startEdit(false); else setting("menu", 0);
    }
    void touchChanged() { if (pad != null) pad.reload(); }
    void editDone(boolean only) {
        if (only) { finish(); return; }
        setting("menu", 0);
    }
    /** pixels to leave free right of the FPS counter (the menu button is there) */
    void osdRight(int px) { setting("osdright", px); }

    /** Text for the game's picture (FPS, messages) in the system's typeface, Roboto: {width, height, ARGB pixels ...}. Called from the game's thread. */
    public int[] renderText(String s, int size) {
        android.graphics.Paint p = new android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG | android.graphics.Paint.SUBPIXEL_TEXT_FLAG);
        p.setTypeface(android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL));
        p.setTextSize(size);
        p.setColor(0xFFFFFFFF);
        android.graphics.Paint.FontMetrics m = p.getFontMetrics();
        int w = (int) Math.ceil(p.measureText(s)) + 4, h = (int) Math.ceil(m.descent - m.ascent) + 4;
        android.graphics.Bitmap b = android.graphics.Bitmap.createBitmap(w, h, android.graphics.Bitmap.Config.ARGB_8888);
        new android.graphics.Canvas(b).drawText(s, 2, 2 - m.ascent, p);
        int[] r = new int[2 + w * h];
        r[0] = w; r[1] = h;
        b.getPixels(r, 2, w, 0, 0, w, h);
        b.recycle();
        return r;
    }
}
