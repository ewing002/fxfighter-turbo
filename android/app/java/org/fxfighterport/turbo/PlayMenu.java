package org.fxfighterport.turbo;

import android.view.*;
import java.util.*;
import org.portui.*;

/** The drop-down menu during the game (the small button at the top right): render resolution, FPS, volumes, touch buttons. The game stands
 *  still behind it and shows every change at once; the game's own settings are saved by the game (main.c setting()), the touch buttons'
 *  ones here. */
class PlayMenu extends Ui.Panel {
    private static final List<String> TOUCH = Arrays.asList("touchshow", "touchalpha", "touchbuzz");
    private final GameActivity game;
    private boolean edit, leave;

    static PlayMenu open(GameActivity a, Ini ini, boolean fight) {
        ini.load();
        Map<String, Integer> now = new HashMap<>();
        Ui ui = new Ui(a, new Ui.Store() {
            @Override public int get(String k, int d) { Integer v = now.get(k); return v == null ? ini.get(k, d) : v; }
            @Override public String str(String k, String d) { return ini.str(k, d); }
            @Override public void set(String k, String v) {
                int n = Integer.parseInt(v);
                now.put(k, n);
                if (TOUCH.contains(k)) { ini.load(); ini.set(k, v); a.touchChanged(); }
                else GameActivity.setting(k, n);
            }
        }, 0xFFFF9A2E);
        return new PlayMenu(a, ui, fight);
    }

    private PlayMenu(GameActivity a, Ui ui, boolean fight) {
        super(ui, null);
        game = a;
        LauncherActivity.pictureSettings(ui, body, false);
        ui.toggle(body, "Antialiasing", null, "msaa", 1, null);
        LauncherActivity.soundSettings(ui, body, false);
        LauncherActivity.touchSettings(ui, body, false);
        ui.button(body, "Move and resize the buttons", () -> { edit = true; dismiss(); });
        ui.button(body, "Back to the game", this::dismiss).requestFocus();
        if (fight) ui.button(body, "Leave the match", () -> { leave = true; dismiss(); });
        ui.button(body, "Quit to the launcher", () -> { dismiss(); a.finish(); });
        place(Gravity.TOP | Gravity.END, ui.dp(390), 0, ui.dp(8));
        setOnDismissListener(d -> {
            game.menuClosed(edit);
            if (leave) GameActivity.tap(KeyEvent.KEYCODE_ESCAPE);
        });
    }

    @Override public void show() {
        super.show();
        scroll.setTranslationY(-scroll.getResources().getDisplayMetrics().heightPixels * 0.4f);      // drops down from the button
        scroll.setAlpha(0);
        scroll.animate().translationY(0).alpha(1).setDuration(160).start();
    }
}
