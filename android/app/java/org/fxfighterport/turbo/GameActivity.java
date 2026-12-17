package org.fxfighterport.turbo;

import android.app.AlertDialog;
import android.os.*;
import android.view.*;
import java.io.*;
import java.util.*;
import org.libsdl.app.SDLActivity;

/** SDL runs the game (libmain.so) on a thread of its own; the on-screen buttons lie over its picture. */
public class GameActivity extends SDLActivity {
    /** Bits of nativeState(): a match is on; it is paused; a video, the credits or the demo is on. */
    static final int FIGHT = 1, PAUSED = 4, CINEMA = 8;

    private TouchPad pad;
    private AlertDialog menu;
    private final Handler handler = new Handler(Looper.getMainLooper());

    /** Buttons of player 1: left, right, up, down, punch, kick (bits 0..5). */
    static native void nativeTouch(int bits);
    static native int nativeState();

    static void touch(int bits) { if (!mBrokenLibraries) nativeTouch(bits); }
    static int state() { return mBrokenLibraries ? 0 : nativeState(); }

    static void tap(int keycode) {
        if (mBrokenLibraries) return;
        onNativeKeyDown(keycode);
        onNativeKeyUp(keycode);
    }

    @Override protected String[] getLibraries() { return new String[]{"SDL2", "main"}; }

    /** FIGHT.PAC, and for tests the lines of args.txt next to it (options and FX_NAME=value). */
    @Override protected String[] getArguments() {
        File dir = LauncherActivity.gameDir(this);
        List<String> a = new ArrayList<>(Collections.singletonList(new File(dir, "FIGHT.PAC").getPath()));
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
        pad = new TouchPad(this);
        addContentView(pad, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        handler.postDelayed(poll, 300);
    }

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
            if (!isFinishing() && (state() & FIGHT) != 0) escape();        // coming back, the pause menu is waiting
        }
        super.onPause();
    }

    @Override protected void onDestroy() {
        handler.removeCallbacks(poll);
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

    /** Esc: one step back in the menus, skips the videos; during a match it pauses and asks. */
    void escape() {
        int s = state();
        if ((s & FIGHT) == 0) { tap(KeyEvent.KEYCODE_ESCAPE); return; }
        if (menu != null && menu.isShowing()) return;
        pad.releaseAll();
        if ((s & PAUSED) == 0) tap(KeyEvent.KEYCODE_BREAK);         // the Pause key
        final boolean[] left = {false};
        menu = new AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle("Paused")
            .setItems(new CharSequence[]{"Continue", "Leave the match", "Exit game"}, (d, i) -> {
                if (i == 1) { left[0] = true; tap(KeyEvent.KEYCODE_ESCAPE); }
                if (i == 2) { left[0] = true; finishAndRemoveTask(); }
            }).create();
        menu.setOnDismissListener(d -> { if (!left[0]) tap(KeyEvent.KEYCODE_BREAK); });
        menu.show();
    }
}
