package org.fxfighterport.turbo;

import android.app.*;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.os.*;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.zip.*;

/** Launcher: the settings of the Windows launcher (options.cfg), auto start with a countdown, and import of the game files from
 *  a folder or a ZIP file when they are not in the APK. */
public class LauncherActivity extends Activity {
    private static final int ACCENT = 0xFFFF9A2E, INK = 0xFFD8E4F0, DIM = 0xFF8FA0B4;
    private static final String[] TEN = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
    private static final int[] TEN_V = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, AUTO = {0, 3, 5, 10, 15, 20, 30, 60};
    private static final int[][] RES = {{0, 0}, {1280, 720}, {960, 540}, {640, 480}, {640, 400}, {320, 240}, {320, 200}};

    private final Map<String, Integer> cfg = new LinkedHashMap<>();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private File dir;
    private Button play;
    private TextView status;
    private int left;                                       // seconds of the countdown, 0 = not running
    private boolean busy, started;

    static File gameDir(Context c) {
        File d = c.getExternalFilesDir(null);               // seen over USB too: Android/data/org.fxfighterport.turbo/files
        return d != null ? d : c.getFilesDir();
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        dir = gameDir(this);
        load();
        build();
        if (bundled() && !stamp().equals(read(new File(dir, "unpacked.txt")))) unpack();
        else if (b == null) countdown();
    }

    @Override protected void onResume() {
        super.onResume();
        if (started) { started = false; load(); build(); }  // the game's own menus change the settings too
    }

    @Override protected void onPause() { stop(); super.onPause(); }

    // ---- options.cfg: lines this launcher does not know are kept
    private File cfgFile() { return new File(getFilesDir(), "options.cfg"); }

    private void load() {
        cfg.clear();
        for (String s : read(cfgFile()).split("\n")) {
            int i = s.indexOf('=');
            try { if (i > 0) cfg.put(s.substring(0, i).trim(), Integer.parseInt(s.substring(i + 1).trim())); } catch (NumberFormatException ignored) { }
        }
    }

    private void set(String k, int v) {
        cfg.put(k, v);
        StringBuilder s = new StringBuilder();
        for (Map.Entry<String, Integer> e : cfg.entrySet()) s.append(e.getKey()).append('=').append(e.getValue()).append('\n');
        write(cfgFile(), s.toString());
    }

    private int get(String k, int def) { Integer v = cfg.get(k); return v == null ? def : v; }

    // ---- the screen
    private int dp(float v) { return Math.round(v * getResources().getDisplayMetrics().density); }
    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_LONG).show(); }

    private TextView text(String s, float sp, int color) {
        TextView t = new TextView(this);
        t.setText(s); t.setTextSize(sp); t.setTextColor(color);
        return t;
    }

    private Button button(String s, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(s); b.setAllCaps(false); b.setOnClickListener(l);
        return b;
    }

    private void build() {
        LinearLayout root = new LinearLayout(this), side = new LinearLayout(this), cols = new LinearLayout(this);
        root.setBackgroundColor(0xFF0B101A);
        root.setFitsSystemWindows(true);
        side.setOrientation(LinearLayout.VERTICAL);
        side.setGravity(Gravity.CENTER_HORIZONTAL);
        side.setPadding(dp(24), dp(12), dp(16), dp(8));
        ImageView icon = new ImageView(this);
        icon.setImageResource(R.mipmap.ic_launcher);
        side.addView(icon, new LinearLayout.LayoutParams(dp(64), dp(64)));
        side.addView(text("FX Fighter Turbo", 20, INK));
        status = text("", 13, DIM);
        status.setGravity(Gravity.CENTER);
        side.addView(status, new LinearLayout.LayoutParams(-1, 0, 1));
        play = button("Play", v -> play());
        play.setTextSize(20);
        side.addView(play, new LinearLayout.LayoutParams(-1, dp(56)));
        side.addView(button("Import game files", v -> importMenu(false)), new LinearLayout.LayoutParams(-1, -2));
        side.addView(button("Import HD textures", v -> importMenu(true)), new LinearLayout.LayoutParams(-1, -2));
        root.addView(side, new LinearLayout.LayoutParams(dp(230), -1));

        LinearLayout a = column("Game"), b = column("Display and controls");
        list(a, "CPU difficulty", "difficulty", 4, new String[]{"0 (easiest)", "1", "2", "3", "4", "5", "6", "7 (hardest)"}, TEN_V);
        list(a, "Game speed", "speed", 1, new String[]{"1 (original)", "2", "3 (fastest)"}, new int[]{1, 2, 3});
        list(a, "Rounds per match", "rounds", 3, new String[]{"1", "3", "5"}, new int[]{1, 3, 5});
        list(a, "Round time", "round_time", 60, new String[]{"30 s", "60 s", "90 s", "99 s", "No limit"}, new int[]{30, 60, 90, 99, -1});
        String[] eight = {"1", "2", "3", "4", "5", "6", "7", "8"};
        int[] eightV = {1, 2, 3, 4, 5, 6, 7, 8};
        list(a, "Handicap, player 1", "handicap1", 4, eight, eightV);
        list(a, "Handicap, player 2", "handicap2", 4, eight, eightV);
        list(a, "Music", "music", 6, TEN, TEN_V);
        list(a, "Sound effects", "sfx", 9, TEN, TEN_V);
        String[] auto = new String[AUTO.length];
        int now = 3;
        for (int i = 0; i < AUTO.length; i++) { auto[i] = AUTO[i] == 0 ? "Off" : AUTO[i] + " s"; if (AUTO[i] == autostart()) now = i; }
        spin(a, "Auto start", auto, now, i -> prefs().edit().putInt("autostart", AUTO[i]).apply());
        check(a, "Ring-outs", "ringouts", 1);
        check(a, "Ring guard (own moves stay in the ring)", "ring_guard", 1);
        check(a, "Challenger can join a 1P ladder", "challenger", 1);
        check(a, "Quick CONTINUE (instant rematch)", "quick_continue", 0);

        String[] res = new String[RES.length];
        int cur = 0;
        for (int i = 0; i < RES.length; i++) {
            res[i] = i == 0 ? "Full" : RES[i][0] + " x " + RES[i][1];
            if (RES[i][0] == get("fullscreen_w", 0) && RES[i][1] == get("fullscreen_h", 0)) cur = i;
        }
        spin(b, "Resolution", res, cur, i -> { set("fullscreen_w", RES[i][0]); set("fullscreen_h", RES[i][1]); });
        list(b, "Input buffer (ticks)", "input_buffer", 4, new String[]{"Off", "2", "4", "6", "8", "12"}, new int[]{0, 2, 4, 6, 8, 12});
        check(b, "First controller is player 2", "pad_player2", 0);
        check(b, "Controller rumble", "rumble", 1);
        check(b, "Player 1 textures", "detail1", 1);
        check(b, "Player 1 smooth shading", "detail2", 1);
        check(b, "Player 2 textures", "detail3", 1);
        check(b, "Player 2 smooth shading", "detail4", 1);
        list(b, "Floor texture", "detail5", 2, new String[]{"Off", "On", "Perspective"}, new int[]{0, 1, 2});
        list(b, "Floor detail", "detail6", 2, new String[]{"None", "Medium", "High"}, new int[]{0, 1, 2});
        check(b, "Background", "detail7", 1);
        check(b, "Use HD textures", "tex_hd", 1);
        check(b, "Export the textures as PNG at every start", "tex_dump", 0);
        cols.addView(a, new LinearLayout.LayoutParams(0, -2, 1));
        cols.addView(b, new LinearLayout.LayoutParams(0, -2, 1));
        ScrollView sc = new ScrollView(this);
        sc.addView(cols);
        root.addView(sc, new LinearLayout.LayoutParams(0, -1, 1));
        setContentView(root);
        refresh();
    }

    private LinearLayout column(String title) {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(dp(12), dp(16), dp(12), dp(16));
        TextView t = text(title, 16, ACCENT);
        t.setPadding(0, 0, 0, dp(6));
        l.addView(t);
        return l;
    }

    private interface Pick { void pick(int i); }

    private void spin(LinearLayout l, String name, String[] values, int sel, Pick p) {
        LinearLayout r = new LinearLayout(this);
        r.setGravity(Gravity.CENTER_VERTICAL);
        Spinner s = new Spinner(this);
        s.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item, values));
        s.setSelection(sel, false);
        s.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            int last = sel;
            @Override public void onItemSelected(AdapterView<?> v, View w, int i, long id) { if (i != last) { last = i; p.pick(i); } }
            @Override public void onNothingSelected(AdapterView<?> v) { }
        });
        r.addView(text(name, 15, INK), new LinearLayout.LayoutParams(0, -2, 1));
        r.addView(s, new LinearLayout.LayoutParams(dp(140), -2));
        l.addView(r, new LinearLayout.LayoutParams(-1, dp(44)));
    }

    /** A setting whose i-th choice is written as values[i]. */
    private void list(LinearLayout l, String name, String key, int def, String[] names, int[] values) {
        int sel = 0, v = get(key, def);
        for (int i = 0; i < names.length; i++) { if (values[i] == def) sel = i; }
        for (int i = 0; i < names.length; i++) { if (values[i] == v) sel = i; }
        spin(l, name, names, sel, i -> set(key, values[i]));
    }

    private void check(LinearLayout l, String name, String key, int def) {
        CheckBox c = new CheckBox(this);
        c.setText(name); c.setTextSize(15); c.setTextColor(INK);
        c.setChecked(get(key, def) != 0);
        c.setOnCheckedChangeListener((v, on) -> set(key, on ? 1 : 0));
        l.addView(c, new LinearLayout.LayoutParams(-1, dp(44)));
    }

    private boolean ready() { return new File(dir, "FIGHT.PAC").isFile() && new File(dir, "FIGHT.EXE").isFile(); }

    private int count(String sub, String pattern) {
        int n = 0;
        String[] l = new File(dir, sub).list();
        if (l != null) for (String s : l) if (s.matches(pattern)) n++;
        return n;
    }

    private void refresh() {
        boolean ok = ready() && !busy;
        play.setEnabled(ok);
        play.setText(left > 0 ? "Play (" + left + ")" : "Play");
        if (busy) return;
        int hd = count("textures", ".*\\.(png|tga)");
        status.setText(ok ? "Game found\nMusic: " + (count("music", "track_?\\d\\d\\.(ogg|mp3)") > 0 ? "yes" : "no")
                + ", videos: " + (count("video", ".*\\.brp") > 0 ? "yes" : "no") + (hd > 0 ? "\nHD textures: " + hd : "")
            : "Game files not found.\nImport the folder (or a ZIP) that holds FIGHT.PAC and FIGHT.EXE.");
    }

    // ---- auto start; any input stops it
    private SharedPreferences prefs() { return getSharedPreferences("launcher", MODE_PRIVATE); }
    private int autostart() { return prefs().getInt("autostart", 10); }

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (left <= 0) return;
            if (--left == 0) { play(); return; }
            refresh();
            handler.postDelayed(this, 1000);
        }
    };

    private void countdown() {
        if (!ready() || autostart() == 0) return;
        left = autostart();
        refresh();
        handler.postDelayed(tick, 1000);
    }

    private void stop() {
        handler.removeCallbacks(tick);
        if (left > 0) { left = 0; refresh(); }
    }

    @Override public boolean dispatchTouchEvent(MotionEvent e) { stop(); return super.dispatchTouchEvent(e); }
    @Override public boolean dispatchKeyEvent(KeyEvent e) { stop(); return super.dispatchKeyEvent(e); }

    private void play() {
        stop();
        if (!ready() || busy) return;
        started = true;
        startActivity(new Intent(this, GameActivity.class));
    }

    // ---- copies the game out of the APK (assets/files.txt: size<TAB>name per line)
    private boolean bundled() {
        try (InputStream i = getAssets().open("files.txt")) { return true; } catch (IOException e) { return false; }
    }

    private String list() {
        try (InputStream i = getAssets().open("files.txt")) { return new String(all(i), StandardCharsets.UTF_8); } catch (IOException e) { return ""; }
    }

    private String stamp() { return Integer.toHexString(list().hashCode()); }

    private void unpack() {
        work("Copying the game files", () -> {
            String[] names = list().split("\n");
            for (int n = 0; n < names.length; n++) {
                int tab = names[n].indexOf('\t');
                if (tab < 0) continue;
                File f = new File(dir, names[n].substring(tab + 1));
                if (f.length() == Long.parseLong(names[n].substring(0, tab))) continue;
                progress("Copying the game files\n" + (n + 1) + " / " + names.length);
                try (InputStream i = getAssets().open("game/" + names[n].substring(tab + 1))) { copy(i, f); }
            }
            write(new File(dir, "unpacked.txt"), stamp());
            return "";
        });
    }

    private interface Job { String run() throws IOException; }

    private void work(String what, Job j) {
        stop();
        busy = true;
        status.setText(what);
        play.setEnabled(false);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        new Thread(() -> {
            String m;
            try { m = j.run(); } catch (IOException | RuntimeException e) { m = "Failed: " + e; }
            final String msg = m;
            runOnUiThread(() -> {
                busy = false;
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                refresh();
                if (!msg.isEmpty()) toast(msg);
            });
        }).start();
    }

    private void progress(String s) { runOnUiThread(() -> status.setText(s)); }

    // ---- import
    private void importMenu(boolean textures) {
        if (busy) return;
        new AlertDialog.Builder(this).setTitle(textures ? "Import HD textures" : "Import game files").setItems(new CharSequence[]{
            textures ? "From a folder (PNG or TGA files)" : "From a folder (with FIGHT.PAC and FIGHT.EXE)", "From a ZIP file"}, (d, i) -> {
                Intent in = i == 0 ? new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                    : new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE);
                try { startActivityForResult(in, (textures ? 3 : 1) + i); } catch (ActivityNotFoundException e) { toast(e.toString()); }
            }).show();
    }

    @Override protected void onActivityResult(int req, int res, Intent in) {
        if (res != RESULT_OK || in == null || in.getData() == null) return;
        Uri uri = in.getData();
        final boolean tex = req > 2;
        work("Importing", () -> {
            int[] n = {0};
            if (req == 1 || req == 3) scan(uri, DocumentsContract.getTreeDocumentId(uri), "", 0, n, tex); else zip(uri, n, tex);
            if (tex) return n[0] > 0 ? "Imported " + n[0] + " textures" : "No PNG or TGA files were found there";
            return ready() ? "Imported " + n[0] + " files" : "FIGHT.PAC and FIGHT.EXE were not found there";
        });
    }

    /** Where a file goes in the game's folder, or null if it is not needed. Only its base name is used, so a ZIP cannot write elsewhere. */
    private static String target(String path, boolean textures) {
        String l = "/" + path.replace('\\', '/').toLowerCase(Locale.ROOT), base = l.substring(l.lastIndexOf('/') + 1);
        boolean image = base.matches("[^/]+\\.(png|tga)");
        if (textures) return image ? "textures/" + base : null;     // from any folder
        if (base.equals("fight.pac")) return "FIGHT.PAC";
        if (base.equals("fight.exe")) return "FIGHT.EXE";
        if (base.matches("track_?\\d\\d\\.(ogg|mp3)")) return "music/" + base;
        if (base.matches("[a-z0-9_]+\\.(brp|clt|pal)")) return "video/" + base;
        if (image && l.contains("/textures/")) return "textures/" + base;
        return null;
    }

    private void zip(Uri uri, int[] n, boolean tex) throws IOException {
        InputStream in = new BufferedInputStream(getContentResolver().openInputStream(uri), 1 << 16);
        // names in old ZIP files are not UTF-8, which stops the default reader; the names needed here are all ASCII
        try (ZipInputStream z = Build.VERSION.SDK_INT >= 24 ? new ZipInputStream(in, StandardCharsets.ISO_8859_1) : new ZipInputStream(in)) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                String t = e.isDirectory() ? null : target(e.getName(), tex);
                if (t == null) continue;
                progress("Importing\n" + t);
                copy(z, new File(dir, t));
                dropTwin(t);
                n[0]++;
            }
        }
    }

    private void scan(Uri tree, String id, String path, int depth, int[] n, boolean tex) throws IOException {
        List<String[]> l = new ArrayList<>();
        try (Cursor c = getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), new String[]{
                Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE}, null, null, null)) {
            while (c != null && c.moveToNext()) l.add(new String[]{c.getString(0), c.getString(1), c.getString(2)});
        }
        for (String[] d : l) {
            if (d[1] == null) continue;
            String p = path + "/" + d[1];
            if (Document.MIME_TYPE_DIR.equals(d[2])) { if (depth < 6) scan(tree, d[0], p, depth + 1, n, tex); continue; }
            String t = target(p, tex);
            if (t == null) continue;
            progress("Importing\n" + t);
            try (InputStream i = getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d[0]))) { copy(i, new File(dir, t)); }
            dropTwin(t);
            n[0]++;
        }
    }

    /** A new texture replaces the old one of the same name in the other format too (the game prefers the PNG). */
    private void dropTwin(String t) {
        if (!t.startsWith("textures/")) return;
        String other = t.endsWith(".png") ? ".tga" : ".png";
        new File(dir, t.substring(0, t.length() - 4) + other).delete();
    }

    // ---- files
    /** Written under another name first, so an interrupted copy never looks like a complete file. */
    private static void copy(InputStream i, File f) throws IOException {
        File d = f.getParentFile(), t = new File(f.getPath() + ".part");
        if (!d.isDirectory() && !d.mkdirs()) throw new IOException(d.getPath());
        try (OutputStream o = new FileOutputStream(t)) {
            byte[] b = new byte[1 << 16];
            for (int k; (k = i.read(b)) > 0; ) o.write(b, 0, k);
        } catch (IOException e) { t.delete(); throw e; }
        if (!t.renameTo(f)) throw new IOException("cannot write " + f.getPath());
    }

    private static byte[] all(InputStream i) throws IOException {
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        byte[] b = new byte[1 << 16];
        for (int k; (k = i.read(b)) > 0; ) o.write(b, 0, k);
        return o.toByteArray();
    }

    private static String read(File f) {
        try (InputStream i = new FileInputStream(f)) { return new String(all(i), StandardCharsets.UTF_8); } catch (IOException e) { return ""; }
    }

    private void write(File f, String s) {
        try (OutputStream o = new FileOutputStream(f)) { o.write(s.getBytes(StandardCharsets.UTF_8)); } catch (IOException e) { runOnUiThread(() -> toast(e.toString())); }
    }
}
