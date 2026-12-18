package org.fxfighterport.turbo;

import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.os.*;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.widget.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.zip.*;
import org.portui.*;

/** Open Fighter Turbo's launcher: what the PC launcher (src/launcher.c) has, as far as it makes sense on a phone. Everything goes to
 *  files/fxfighter.ini, which the game reads when it starts and writes when its own menus change something. The game's files are in the
 *  folder of gameDir() (seen over USB too): copied out of the APK on the first start, or imported from the player's own copy. */
public class LauncherActivity extends PortLauncher {
    private static final int[] TARGET = {30, 50, 60, 90, 120};
    private static final int[][] RES = {{0, 0}, {1280, 720}, {960, 540}, {640, 480}, {640, 400}, {320, 240}, {320, 200}};
    private static final String[] TUNE = {"Full resolution, antialiasing, all details", "Full resolution, all details", "75% resolution", "50% resolution",
        "50% resolution, simpler floor", "50% resolution, flat shading", "35% resolution, lowest details"};
    private static final int TEX_FOLDER = 11, TEX_ZIP = 12;
    private String bench = "", benchBefore;
    private boolean tuning;

    static File gameDir(Context c) {
        File d = c.getExternalFilesDir(null);               // seen over USB too: Android/data/org.fxfighterport.turbo/files
        return d != null ? d : c.getFilesDir();
    }

    @Override protected String title() { return "Open Fighter Turbo"; }
    @Override protected String subtitle() { return "PC, 1996 - open Android port"; }
    @Override protected int accent() { return 0xFFFF9A2E; }
    @Override protected String iniName() { return "fxfighter.ini"; }
    @Override protected Intent game(String... args) { return new Intent(this, GameActivity.class).putExtra("args", args); }
    @Override protected boolean ready() { File d = gameDir(this); return new File(d, "FIGHT.PAC").isFile() && new File(d, "FIGHT.EXE").isFile(); }
    @Override protected String status() {
        if (!ready()) return Ui.t("The game's files are missing: import them on the Game files page");
        return Ui.t("Ready to play") + (bench.isEmpty() ? "" : "\n\n" + Ui.t("Last benchmark") + ":\n" + bench);
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (bundled() && !stamp().equals(Files.read(new File(gameDir(this), "unpacked.txt")))) unpack();
    }

    @Override protected void settings() {
        bench = lastBench();
        LinearLayout d = page("Display");
        String[] res = new String[RES.length];
        for (int i = 0; i < RES.length; i++) res[i] = i == 0 ? "Full" : RES[i][0] + " x " + RES[i][1];
        ui.list(d, "Resolution", "A low one is drawn small and scaled up with sharp pixels.", res, () -> {
            for (int i = 0; i < RES.length; i++) if (RES[i][0] == ui.get("fullscreen_w", 0) && RES[i][1] == ui.get("fullscreen_h", 0)) return i;
            return 0;
        }, i -> { ui.set("fullscreen_w", RES[i][0]); ui.set("fullscreen_h", RES[i][1]); });
        pictureSettings(ui, d, true);
        ui.toggle(d, "Antialiasing", "Smooth edges (4x). The original had none.", "msaa", 1, null);
        ui.toggle(d, "Smooth textures", "Bilinear filtering. Off: the original's sharp texels.", "tex_smooth", 1, null);
        ui.toggle(d, "Player 1 textures", "The game's own detail switches (its DETAIL menu).", "detail1", 1, null);
        ui.toggle(d, "Player 1 smooth shading", "Gouraud shading; off: flat.", "detail2", 1, null);
        ui.toggle(d, "Player 2 textures", null, "detail3", 1, null);
        ui.toggle(d, "Player 2 smooth shading", null, "detail4", 1, null);
        ui.choice(d, "Floor texture", null, "detail5", 2, new String[]{"Off", "On", "Perspective"}, new int[]{0, 1, 2}, null);
        ui.choice(d, "Floor detail", "None: no floor model and no ring-outs, as in the original.", "detail6", 2, new String[]{"None", "Medium", "High"}, new int[]{0, 1, 2}, null);
        ui.toggle(d, "Background", "The panorama behind the arena.", "detail7", 1, null);

        LinearLayout s = page("Sound");
        soundSettings(ui, s, true);

        LinearLayout t = page("Touch controls");
        touchSettings(ui, t, true);
        ui.toggle(t, "Vibrate", "A short buzz when a button is pressed.", "touchbuzz", 1, null);
        ui.button(t, "Move and resize the buttons", () -> start("--touch-edit"));

        LinearLayout c = page("Controller");
        TextView who = ui.note(c, "");
        ui.watch(() -> { String n = Ui.controllerName(); who.setText(n.isEmpty() ? Ui.t("No controller found (it can be connected at any time)") : Ui.t("Connected") + ": " + n); });
        ui.padButton(c, "Punch", "pad_punch", "x,y,leftshoulder,lefttrigger");
        ui.padButton(c, "Kick", "pad_kick", "a,b,rightshoulder,righttrigger");
        ui.padButton(c, "Pause", "pad_pause", "start");
        ui.padButton(c, "Back (Esc)", "pad_back", "back");
        ui.padButton(c, "Menu (in the game)", "pad_menu", "rightstick");
        ui.note(c, "Tap, then press the button. Hold your finger on it: one more button for the same action. Moving: d-pad or left stick. In the menus: A = OK, B = back.");
        ui.toggle(c, "Rumble", "The controller shakes when its fighter is hit.", "rumble", 1, null);
        ui.toggle(c, "First controller is player 2", "Player 1 plays with the touch buttons.", "pad_player2", 0, null);

        LinearLayout m = page("Match");
        ui.choice(m, "Rounds to win a match", null, "rounds", 3, new String[]{"1", "3", "5"}, new int[]{1, 3, 5}, null);
        ui.list(m, "Round time", "99 s is the port's; the original has 30, 60, 90 and no limit.", new String[]{"30 s", "60 s", "90 s", "99 s", "No limit"},
            () -> idx(new int[]{30, 60, 90, 99, -1}, ui.get("round_time", 60), 1), i -> ui.set("round_time", new int[]{30, 60, 90, 99, -1}[i]));
        ui.list(m, "CPU difficulty", null, new String[]{"0 (easiest)", "1", "2", "3", "4 (default)", "5", "6", "7 (hardest)"},
            () -> Math.max(0, Math.min(7, ui.get("difficulty", 4))), i -> ui.set("difficulty", i));
        ui.choice(m, "Game speed", null, "speed", 1, new String[]{"48 Hz (original)", "60 Hz", "66.7 Hz"}, new int[]{1, 2, 3}, null);
        String[] eight = {"1", "2", "3", "4 (default)", "5", "6", "7", "8"};
        ui.list(m, "Handicap, player 1", "Two human players: how much damage the hits do.", eight, () -> Math.max(0, Math.min(7, ui.get("handicap1", 4) - 1)), i -> ui.set("handicap1", i + 1));
        ui.list(m, "Handicap, player 2", null, eight, () -> Math.max(0, Math.min(7, ui.get("handicap2", 4) - 1)), i -> ui.set("handicap2", i + 1));
        ui.toggle(m, "Ring-outs", "A fighter who falls out of the ring loses the round.", "ringouts", 1, null);
        ui.toggle(m, "Quick CONTINUE", "An instant rematch after a lost match (the original's option).", "quick_continue", 0, null);
        ui.toggle(m, "Ring guard", "The port's: a human's own moves do not take him out of the ring.", "ring_guard", 1, null);
        ui.toggle(m, "Challenger can join", "The port's: player 2 presses Start (or punch) to join a 1-player game.", "challenger", 1, null);
        String[] buf = new String[13];
        for (int i = 0; i < 13; i++) buf[i] = i == 0 ? "0 (original)" : i == 4 ? "4 (default)" : "" + i;
        ui.list(m, "Input buffer (ticks)", "The port's: a press too early still counts for this long. 0 = the original.", buf,
            () -> Math.max(0, Math.min(12, ui.get("input_buffer", 4))), i -> ui.set("input_buffer", i));
        ui.toggle(m, "Hidden fighter", "The port's: Jerzan, unfinished in the original. Hold kick on Magnon and press punch.", "jerzan", 1, null);

        LinearLayout g = page("Game");
        ui.toggle(g, "Cheat: no damage", "Human fighters lose no health.", "cheat", 0, null);
        ui.toggle(g, "Intro videos", "The logos and the intro at the start (a tap skips them).", "intro", 1, null);
        autostartSettings(g);
        String[] fps = new String[TARGET.length];
        for (int i = 0; i < fps.length; i++) fps[i] = TARGET[i] + " FPS";
        ui.list(g, "Target FPS", "What the button below aims at. The fight itself runs at 48 ticks per second; the picture can be smoother.", fps,
            () -> idx(TARGET, ui.get("targetfps", 60), 2), i -> ui.set("targetfps", TARGET[i]));
        ui.button(g, "Tune the settings to it", () -> { tuning = true; new File(getFilesDir(), "tune.txt").delete(); start("--tune", "" + ui.get("targetfps", 60)); });
        commonButtons(g);
        ui.button(g, "Run benchmark", () -> { benchBefore = lastBench() + size(); start("--benchmark"); });
        resetButton(g);

        languageSettings(page("Language"));

        LinearLayout f = page("Game files");
        TextView have = ui.note(f, "");
        ui.watch(() -> have.setText(filesNote()));
        importSettings(f);
        ui.note(f, "The game's CD (its FIGHT folder and WINFIGHT.Z), a CD image (.iso, or the .bin with its .cue: the music too), a ZIP or the folder of the installed game.");
        ui.toggle(f, "HD textures", "textures/<name>.png (or .tga) instead of the game's own, where there is one.", "tex_hd", 1, null);
        ui.toggle(f, "Export the textures at every start", "The game's textures are written to textures_dump as PNG (Android/data/org.fxfighterport.turbo/files).", "tex_dump", 0, null);
        ui.button(f, "Import HD textures from a folder", () -> pickTextures(true));
        ui.button(f, "Import HD textures from a ZIP file", () -> pickTextures(false));
    }

    private static int idx(int[] a, int v, int def) { for (int i = 0; i < a.length; i++) if (a[i] == v) return i; return def; }

    /** Shared with the menu in the game (PlayMenu). */
    static void pictureSettings(Ui ui, LinearLayout d, boolean hints) {
        ui.choice(d, "Render resolution", hints ? "Lower is faster: the picture is drawn smaller and scaled up smoothly." : null, "render_scale", 100,
            new String[]{"100%", "75%", "50%", "35%"}, new int[]{100, 75, 50, 35}, null);
        ui.toggle(d, "Show FPS", hints ? "Frames per second in the corner." : null, "fps", 0, null);
        if (hints) ui.note(d, "The render resolution, the FPS, the volumes and the touch buttons can be changed during the game too: the small button at the top right.");
    }
    static void soundSettings(Ui ui, LinearLayout s, boolean hints) {
        ui.slider(s, "Music", hints ? "The CD music (music/trackNN.ogg, .mp3 or .wav)." : null, "music", 6, 0, 10, 1, "", null);
        ui.slider(s, "Sound effects", null, "sfx", 9, 0, 10, 1, "", null);
    }
    static void touchSettings(Ui ui, LinearLayout t, boolean hints) {
        ui.choice(t, "Touch buttons", hints ? "Automatic: they disappear while a controller is used. Off: only the menu button stays." : null,
            "touchshow", 1, new String[]{"Off", "Automatic", "Always"}, new int[]{0, 1, 2}, null);
        ui.slider(t, "Visibility of the buttons", null, "touchalpha", 80, 20, 100, 5, "%", () -> ui.get("touchshow", 1) != 0);
    }

    @Override protected void original() {
        String[] k = {"msaa", "tex_smooth", "tex_hd", "render_scale", "fps", "cheat", "input_buffer", "ring_guard", "challenger", "jerzan", "rumble", "intro"};
        int[] v = {0, 0, 0, 100, 0, 0, 0, 0, 0, 0, 0, 1};
        for (int i = 0; i < k.length; i++) ui.set(k[i], v[i]);
        if (ui.get("round_time", 60) == 99) ui.set("round_time", 90);
    }
    @Override protected void reset() { ini.reset("language"); }

    private String lastBench() { String[] l = Files.read(new File(getFilesDir(), "benchmark.txt")).trim().split("\n"); return l[l.length - 1].trim(); }
    private long size() { return new File(getFilesDir(), "benchmark.txt").length(); }
    @Override protected void back() {
        if (tuning) {
            tuning = false;
            String[] r = Files.read(new File(getFilesDir(), "tune.txt")).trim().split(" ");
            int level = -1;
            try { if (r.length >= 4) level = Integer.parseInt(r[2]); } catch (NumberFormatException ignored) { }
            ui.ask("Tune the settings to it", level < 0 || level >= TUNE.length ? Ui.t("The benchmark was stopped before its end.")
                : Ui.t(r[0].equals("1") ? "Set" : "The target cannot be reached; the fastest is set") + ": " + Ui.t(TUNE[level]) + " (" + r[3] + " FPS)", null, null);
            return;
        }
        if (benchBefore == null) return;
        boolean done = !benchBefore.equals(lastBench() + size());
        benchBefore = null;
        ui.ask("Run benchmark", done ? lastBench() : Ui.t("The benchmark was stopped before its end."), null, null);
    }

    // ---------------------------------------------------------------- the game's files
    private int count(String sub, String pattern) {
        int n = 0;
        String[] l = new File(gameDir(this), sub).list();
        if (l != null) for (String s : l) if (s.toLowerCase(Locale.ROOT).matches(pattern)) n++;
        return n;
    }
    private String filesNote() {
        if (!ready()) return Ui.t("The game's files are not here yet. Choose your own copy of FX Fighter Turbo: the CD, its image, a ZIP or the installed folder.");
        int hd = count("textures", ".*\\.(png|tga)");
        return "FIGHT.PAC, FIGHT.EXE  |  " + Ui.t("music tracks") + ": " + count("music", "track_?\\d\\d\\.(ogg|mp3|wav)") + "  |  " + Ui.t("videos") + ": "
            + count("video", ".*\\.brp") + (hd > 0 ? "  |  " + Ui.t("HD textures") + ": " + hd : "");
    }

    static { System.loadLibrary("import"); }
    private static native String nativeImport(String[] files, String[] names, String dir);
    @Override protected String importFilesText() { return "Import from files (ZIP, CD image, FIGHT.PAC + FIGHT.EXE)"; }
    @Override protected String importFolderText() { return "Import from a folder (the CD, or the installed game)"; }
    @Override protected boolean wanted(String n) { return n.matches("fight\\.(pac|exe)|.*\\.(iso|bin|img|cue|z|brp|clt|pal)|track_?\\d\\d\\.(ogg|mp3|wav)"); }
    @Override protected boolean inPlace(String n) { return n.matches(".*\\.(iso|bin|img)"); }
    @Override protected long biggest() { return 256L << 20; }
    @Override protected String importFiles(List<File> l, List<String> names) {
        String[] p = new String[l.size()], n = names.toArray(new String[0]);
        for (int i = 0; i < p.length; i++) p[i] = l.get(i).getPath();
        String r = nativeImport(p, n, gameDir(this).getPath());
        if (!r.startsWith(":")) return Ui.t(r);
        String[] c = r.substring(1).split(" ");
        return Ui.t("The game's files were imported") + " (" + c[0] + " " + Ui.t("files") + (c[1].equals("0") ? "" : Ui.t(", with the music of the CD")) + ")";
    }

    // ---- copies the game out of the APK (assets/files.txt: size<TAB>name per line); only in the APK made for the player's own phone
    private boolean bundled() { try (InputStream i = getAssets().open("files.txt")) { return true; } catch (IOException e) { return false; } }
    private String list() { try (InputStream i = getAssets().open("files.txt")) { return new String(Files.all(i), StandardCharsets.UTF_8); } catch (IOException e) { return ""; } }
    private String stamp() { return Integer.toHexString(list().hashCode()); }
    private void unpack() {
        background("Copying the game files", () -> {
            String[] names = list().split("\n");
            File dir = gameDir(this);
            for (int n = 0; n < names.length; n++) {
                int tab = names[n].indexOf('\t');
                if (tab < 0) continue;
                File f = new File(dir, names[n].substring(tab + 1));
                if (f.length() == Long.parseLong(names[n].substring(0, tab))) continue;
                progress(Ui.t("Copying the game files") + "\n" + (n + 1) + " / " + names.length);
                try (InputStream i = getAssets().open("game/" + names[n].substring(tab + 1))) { copy(i, f); }
            }
            Files.write(new File(dir, "unpacked.txt"), stamp().getBytes(StandardCharsets.UTF_8));
            return "";
        });
    }

    // ---- HD textures: PNG or TGA files from a folder or a ZIP, to textures/
    private void pickTextures(boolean folder) {
        Intent in = folder ? new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE) : new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE);
        try { startActivityForResult(in, folder ? TEX_FOLDER : TEX_ZIP); } catch (ActivityNotFoundException e) { ui.ask(title(), e.toString(), null, null); }
    }
    @Override protected void onActivityResult(int req, int res, Intent in) {
        if (req != TEX_FOLDER && req != TEX_ZIP) { super.onActivityResult(req, res, in); return; }
        if (res != RESULT_OK || in == null || in.getData() == null) return;
        Uri uri = in.getData();
        background("Importing HD textures", () -> {
            int[] n = {0};
            if (req == TEX_FOLDER) scan(uri, DocumentsContract.getTreeDocumentId(uri), 0, n); else zip(uri, n);
            return n[0] > 0 ? Ui.t("HD textures") + ": " + n[0] : Ui.t("No PNG or TGA files were found there");
        });
    }
    private static String texture(String path) {
        String b = path.replace('\\', '/').toLowerCase(Locale.ROOT);
        b = b.substring(b.lastIndexOf('/') + 1);
        return b.matches("[^/]+\\.(png|tga)") ? "textures/" + b : null;
    }
    private void zip(Uri uri, int[] n) throws IOException {
        InputStream in = new BufferedInputStream(getContentResolver().openInputStream(uri), 1 << 16);
        try (ZipInputStream z = new ZipInputStream(in, StandardCharsets.ISO_8859_1)) {     // old names are not UTF-8
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                String t = e.isDirectory() ? null : texture(e.getName());
                if (t == null) continue;
                progress(t);
                copy(z, new File(gameDir(this), t));
                dropTwin(t);
                n[0]++;
            }
        }
    }
    private void scan(Uri tree, String id, int depth, int[] n) throws IOException {
        List<String[]> l = new ArrayList<>();
        try (Cursor c = getContentResolver().query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), new String[]{
                Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE}, null, null, null)) {
            while (c != null && c.moveToNext()) l.add(new String[]{c.getString(0), c.getString(1), c.getString(2)});
        }
        for (String[] d : l) {
            if (d[1] == null) continue;
            if (Document.MIME_TYPE_DIR.equals(d[2])) { if (depth < 6) scan(tree, d[0], depth + 1, n); continue; }
            String t = texture(d[1]);
            if (t == null) continue;
            progress(t);
            try (InputStream i = getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d[0]))) { copy(i, new File(gameDir(this), t)); }
            dropTwin(t);
            n[0]++;
        }
    }
    /** A new texture replaces the old one of the same name in the other format too (the game prefers the PNG). */
    private void dropTwin(String t) { new File(gameDir(this), t.substring(0, t.length() - 4) + (t.endsWith(".png") ? ".tga" : ".png")).delete(); }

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
}
