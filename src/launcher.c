/* The launcher of Open Fighter Turbo, part of fxfighter.exe (Windows): the settings (fxfighter.ini next to the exe, shared with the game),
 * importing the game's files from the player's own copy, the benchmark, the languages, and Play. The window itself is lui.c, shared by
 * all the ports. Every text is English here and looked up in lang/<code>.txt when it is drawn (lang.c). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "lui.h"
#include "lang.h"
#include "assets.h"
#include "gamefiles.h"

#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define VERSION "1.6"                                    /* the same as VER in android/build.py */

static char dir[MAX_PATH], self[MAX_PATH], ini[MAX_PATH], scene[MAX_PATH], logo[MAX_PATH], langs[MAX_PATH];
static HANDLE bench_proc;
static int game_ok, exe_ok, n_music, n_video;
static char status_text[600], pac_path[MAX_PATH];
static const char *last_import_error = "";

static int exists(const char *f) { return GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES; }
static void join(char *out, const char *a, const char *b) { snprintf(out, MAX_PATH, "%.*s%s", (int)(MAX_PATH - 1 - strlen(b)), a, b); }

static int count_files(const char *pattern)
{
    WIN32_FIND_DATAA fd;
    int n = 0;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) n++; while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

/* where the game finds FIGHT.PAC: next to the exe, or one or two folders above it */
static void find_paths(void)
{
    static const char *rel[] = { "FIGHT.PAC", "..\\FIGHT.PAC", "..\\..\\FIGHT.PAC" };
    char f[MAX_PATH], d[MAX_PATH];
    pac_path[0] = 0;
    for (int i = 0; i < COUNT(rel) && !pac_path[0]; i++) { join(f, dir, rel[i]); if (exists(f)) snprintf(pac_path, sizeof pac_path, "%s", f); }
    game_ok = pac_path[0] != 0;
    snprintf(d, sizeof d, "%s", pac_path);
    char *sl = strrchr(d, '\\');
    if (sl) sl[1] = 0; else d[0] = 0;
    join(f, d, "FIGHT.EXE");
    exe_ok = game_ok && exists(f);
    join(f, dir, "music\\track*.*"); n_music = count_files(f);
    join(f, dir, "video\\*.brp"); n_video = count_files(f);
}

static int ready(void) { return game_ok && exe_ok && !bench_proc; }
static int idle(void) { return !bench_proc; }
static const char *status(void)
{
    if (status_text[0]) return status_text;
    if (!game_ok) return "The game's files are missing: import them on the Game files page";
    if (!exe_ok) return "FIGHT.EXE is missing (the menus need it): import it on the Game files page";
    return "Ready to play";
}
static const char *files_note(void)
{
    static char t[400];
    if (!game_ok) return "The game's files are not here yet. Choose your own copy of FX Fighter Turbo: the CD, its image, a ZIP or the installed folder.";
    snprintf(t, sizeof t, "FIGHT.PAC, %s  |  %s: %d  |  %s: %d", exe_ok ? "FIGHT.EXE" : T("FIGHT.EXE is missing"), T("music tracks"), n_music, T("videos"), n_video);
    return t;
}

/* ------------------------------------------------------------------ starting fxfighter.exe again */
static HANDLE launch(const char *options)
{
    char cmd[MAX_PATH + 64];
    snprintf(cmd, sizeof cmd, "\"%s\" %s", self, options);
    STARTUPINFOA si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(self, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        lui_ask("The game could not be started.", MB_ICONERROR);
        return NULL;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static void play(void)
{
    HANDLE p = launch("--play");
    if (!p) return;
    CloseHandle(p);
    lui_close();
}

/* ------------------------------------------------------------------ importing the game's files, with no other program (gamefiles.c)
 * From a folder (the CD, or the game installed), the files themselves, a CD image (.iso, .cue / .bin: the music of its audio tracks too)
 * or a ZIP (unpacked by Windows' own tar.exe into a temporary folder first). */
static char temps[16][MAX_PATH];
static int ntemps;

static void delete_tree(const char *folder)
{
    char p[MAX_PATH];
    WIN32_FIND_DATAA fd;
    snprintf(p, sizeof p, "%.250s\\*", folder);
    HANDLE h = FindFirstFileA(p, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            snprintf(p, sizeof p, "%.250s\\%s", folder, fd.cFileName);
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) delete_tree(p);
            else DeleteFileA(p);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(folder);
}

static void add_zip(const char *path)
{
    char tmp[MAX_PATH], sys[MAX_PATH], cmd[4 * MAX_PATH];
    if (ntemps >= 16) return;
    GetTempPathA(sizeof sys, sys);
    snprintf(tmp, sizeof tmp, "%.200sfxfighter_import_%lu_%d", sys, GetCurrentProcessId(), ntemps);
    if (!CreateDirectoryA(tmp, NULL)) return;
    snprintf(temps[ntemps++], MAX_PATH, "%s", tmp);
    GetSystemDirectoryA(sys, sizeof sys);
    snprintf(cmd, sizeof cmd, "\"%s\\tar.exe\" -xf \"%s\" -C \"%s\"", sys, path, tmp);
    STARTUPINFOA si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, tmp, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 300000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    gf_add(tmp, NULL);
}


static void got_files(char **names, int n)
{
    if (n < 1) return;
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    snprintf(status_text, sizeof status_text, "%s", T("Reading the files ... (a CD image takes a minute)"));
    lui_redraw();
    if (lui_window()) UpdateWindow(lui_window());
    gf_begin(dir);
    ntemps = 0;
    for (int i = 0; i < n; i++) {
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%s", names[i]);
        for (char *s = p; *s; s++) if (*s == '/') *s = '\\';
        const char *dot = strrchr(p, '.');
        if (dot && !_stricmp(dot, ".zip")) add_zip(p); else gf_add(p, NULL);
    }
    const char *why = gf_run();
    for (int i = 0; i < ntemps; i++) delete_tree(temps[i]);
    find_paths();
    SetCursor(old);
    if (*why) status_text[0] = 0;
    else snprintf(status_text, sizeof status_text, "%s (%d %s%s)", T("The game's files were imported"), gf_count(0), T("files"),
                  gf_count(1) ? T(", with the music of the CD") : "");
    lui_redraw();
    if (*why && !getenv("FX_LAUNCHER_TEST")) lui_ask(why, MB_ICONERROR);
    else if (*why) fprintf(stderr, "%s\n", why);
    last_import_error = why;
}
static void choose_files(void)
{
    static char buf[32768], paths[64][MAX_PATH];
    char *names[64];
    int n = 0;
    lui_stop_countdown();
    buf[0] = 0;
    OPENFILENAMEA o = { sizeof o };
    o.hwndOwner = lui_window();
    o.lpstrFilter = "FX Fighter Turbo (*.zip;*.iso;*.cue;*.bin;FIGHT.PAC;FIGHT.EXE)\0*.zip;*.iso;*.cue;*.bin;*.img;FIGHT.PAC;FIGHT.EXE;*.brp;track*.*\0*.*\0*.*\0";
    o.lpstrFile = buf; o.nMaxFile = sizeof buf;
    o.lpstrTitle = "FX Fighter Turbo: ZIP, CD image (.iso, .cue / .bin) or FIGHT.PAC + FIGHT.EXE";
    o.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameA(&o)) return;
    char *p = buf + strlen(buf) + 1;
    if (!*p) { snprintf(paths[0], MAX_PATH, "%s", buf); names[n++] = paths[0]; }
    else for (; *p && n < 64; p += strlen(p) + 1) { snprintf(paths[n], MAX_PATH, "%.200s\\%.58s", buf, p); names[n] = paths[n]; n++; }
    got_files(names, n);
}
static void choose_folder(void)
{
    char path[MAX_PATH], *names[1] = { path };
    lui_stop_countdown();
    BROWSEINFOA b = { 0 };
    b.hwndOwner = lui_window();
    b.lpszTitle = "FX Fighter Turbo: the CD, or the folder of the installed game";
    b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    CoInitialize(NULL);
    LPITEMIDLIST id = SHBrowseForFolderA(&b);
    if (!id) return;
    int ok = SHGetPathFromIDListA(id, path);
    CoTaskMemFree(id);
    if (ok) got_files(names, 1);
}

/* ------------------------------------------------------------------ textures */
static void open_folder(const char *name)
{
    char f[MAX_PATH];
    join(f, dir, name);
    CreateDirectoryA(f, NULL);
    lui_stop_countdown();
    ShellExecuteA(lui_window(), "open", f, NULL, NULL, SW_SHOWNORMAL);
}
static void open_textures(void) { open_folder("textures"); }
static void open_shots(void) { open_folder("screenshots"); }
static void export_textures(void)
{
    if (!game_ok) return;
    lui_stop_countdown();
    HANDLE p = launch("--export-textures");
    if (!p) return;
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    WaitForSingleObject(p, 120000);
    CloseHandle(p);
    SetCursor(old);
    open_folder("textures_dump");
}

static void open_manual(void)
{
    char f[MAX_PATH];
    join(f, dir, "manual.html");
    lui_stop_countdown();
    ShellExecuteA(lui_window(), "open", f, NULL, NULL, SW_SHOWNORMAL);
}

/* ------------------------------------------------------------------ benchmark and tuning (main.c --benchmark / --tune) */
static const char *const tune_names[] = {
    "Full resolution, antialiasing, all details", "Full resolution, all details", "75% resolution", "50% resolution",
    "50% resolution, simpler floor", "50% resolution, flat shading", "35% resolution, lowest details" };
static char bench_last[300];
static int tuning;
static void read_bench(void)
{
    char f[MAX_PATH], line[300];
    join(f, dir, "benchmark.txt");
    FILE *b = fopen(f, "r");
    if (!b) return;
    while (fgets(line, sizeof line, b)) { line[strcspn(line, "\r\n")] = 0; if (line[0]) strcpy(bench_last, line); }
    fclose(b);
}
static const char *bench_note(void)
{
    static char t[400];
    if (!bench_last[0]) return "The benchmark has not been run yet";
    snprintf(t, sizeof t, "%s: %s", T("Last benchmark"), bench_last);
    return t;
}
static void benchmark(void)
{
    if (!ready()) return;
    lui_stop_countdown();
    if ((bench_proc = launch("--benchmark"))) snprintf(status_text, sizeof status_text, "%s", T("Benchmark is running ..."));
    lui_redraw();
}
static void tune(void)
{
    char o[40], f[MAX_PATH];
    if (!ready()) return;
    lui_stop_countdown();
    join(f, dir, "tune.txt");
    DeleteFileA(f);
    snprintf(o, sizeof o, "--tune %d", lui_get("targetfps", 60));
    if ((bench_proc = launch(o))) { tuning = 1; snprintf(status_text, sizeof status_text, "%s", T("Measuring the settings ...")); }
    lui_redraw();
}
static void tune_result(void)
{
    char f[MAX_PATH];
    int ok, want, level, fps;
    tuning = 0;
    join(f, dir, "tune.txt");
    FILE *t = fopen(f, "r");
    if (!t) return;
    if (fscanf(t, "%d %d %d %d", &ok, &want, &level, &fps) == 4 && level >= 0 && level < COUNT(tune_names))
        snprintf(status_text, sizeof status_text, "%s: %s (%d FPS)", T(ok ? "Set" : "The target cannot be reached; the fastest is set"), T(tune_names[level]), fps);
    fclose(t);
    DeleteFileA(f);
}

static void timer(void)
{
    if (bench_proc && WaitForSingleObject(bench_proc, 0) == WAIT_OBJECT_0) {
        CloseHandle(bench_proc); bench_proc = NULL;
        status_text[0] = 0;
        if (tuning) tune_result(); else read_bench();
        lui_redraw();
    }
}

/* ------------------------------------------------------------------ language: the files in lang\ ; fxfighter.ini language=<code>, empty = the system's */
#define MAXLANG 40
static char lang_code[MAXLANG][16] = { "", "en" }, lang_text[MAXLANG][64] = { "System language", "English" };
static const char *lang_names[MAXLANG] = { lang_text[0], lang_text[1] };
static int nlang = 2;
static void find_in(const char *folder)
{
    char pat[MAX_PATH], line[300], code[16];
    WIN32_FIND_DATAA fd;
    join(pat, folder, "\\*.txt");
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char *dot = strrchr(fd.cFileName, '.');
        int k = 0;
        if (!dot || dot - fd.cFileName > 12 || nlang >= MAXLANG) continue;
        snprintf(code, sizeof code, "%.*s", (int)(dot - fd.cFileName), fd.cFileName);
        while (k < nlang && strcmp(lang_code[k], code)) k++;
        if (k < nlang || !strcmp(code, "template")) continue;
        strcpy(lang_code[nlang], code);
        snprintf(lang_text[nlang], sizeof lang_text[0], "%s", code);
        snprintf(pat, sizeof pat, "%.200s\\%.50s", folder, fd.cFileName);
        FILE *f = fopen(pat, "rb");
        while (f && fgets(line, sizeof line, f)) {           /* its own name: the line  language => Magyar */
            char *to = strstr(line, "=>");
            if (strncmp(line, "language", 8) || !to) continue;
            to += 2 + strspn(to + 2, " \t");
            to[strcspn(to, "\r\n")] = 0;
            if (*to) snprintf(lang_text[nlang], sizeof lang_text[0], "%.60s", to);
            break;
        }
        if (f) fclose(f);
        lang_names[nlang] = lang_text[nlang];
        nlang++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static lui_item language[];
static void find_languages(void)
{
    char g[MAX_PATH];
    join(g, langs, "\\game");
    nlang = 2;
    find_in(langs); find_in(g);
    language[0].n = nlang;
}
static int get_language(void)
{
    char c[16];
    lui_get_str("language", "", c, sizeof c);
    for (int i = 0; i < nlang; i++) if (!strcmp(c, lang_code[i])) return i;
    return 0;
}
/* The game reads lang\\game\\<code>.txt: for the language in use it is written out here when it is not there yet (the translations that are
 * known go into it, the rest is empty, ready to be filled in with a text editor). */
static int game_template(const char *file);
static void ensure_game_texts(const char *code)
{
    char d[MAX_PATH], f[MAX_PATH];
    if (!*code || !strcmp(code, "system")) code = lang_system();
    if (!strcmp(code, "en") || strlen(code) > 12 || strpbrk(code, "/\\:.")) return;
    snprintf(d, sizeof d, "%.200s\\game", langs);
    CreateDirectoryA(langs, NULL); CreateDirectoryA(d, NULL);
    snprintf(f, sizeof f, "%.200s\\%s.txt", d, code);
    if (!exists(f)) game_template(f);
}
static void set_language(int i) { lui_set_str("language", lang_code[i]); ensure_game_texts(lang_code[i]); lang_load(langs, lang_code[i]); status_text[0] = 0; lui_redraw(); }

/* ---- translating: save the texts, load a translated file */
static const char *const more_texts[], *const game_messages[];
static const int nmore, nmessages;
static void put_line(FILE *f, const char *en, char seen[][120], int *nseen)
{
    char t[200];
    snprintf(t, sizeof t, "%s", en);
    size_t l = strlen(t);
    while (l && (t[l - 1] == ' ' || t[l - 1] == '\r' || t[l - 1] == '\t')) t[--l] = 0;
    char *s = t + strspn(t, " \t");
    if (!*s || strstr(s, "=>")) return;
    for (int i = 0; i < *nseen; i++) if (!strcmp(seen[i], s)) return;
    if (*nseen < 400) snprintf(seen[(*nseen)++], 120, "%s", s);
    fprintf(f, "%s => %s\r\n", s, strcmp(T(s), s) ? T(s) : "");
}
static int game_template(const char *file)
{
    static char seen[400][120];
    int nseen = 0;
    FILE *f = fopen(file, "wb");
    if (!f) return 1;
    fprintf(f, "# texts: game\r\n# Write the translations after the arrows, save it as UTF-8, name it after the language (de-game.txt, fr-game.txt ...)\r\n"
               "# and load it with the launcher's button. A line without a translation stays English; names can be left as they are.\r\n"
               "# The menus of the game are pictures: they cannot be translated here (their textures can be redrawn: textures_dump / textures).\r\n"
               "language => \r\n\r\n# messages of the port\r\n");
    for (int i = 0; i < nmessages; i++) put_line(f, game_messages[i], seen, &nseen);
    /* the credits (fight/credits.txt in FIGHT.PAC): the titles of the team screens and the scrolling lines */
    Pac pac;
    size_t sz;
    const uint8_t *d;
    if (game_ok && pac_open(&pac, pac_path) && (d = pac_get(&pac, "fight/credits.txt", &sz))) {
        fprintf(f, "\r\n# the credits (letters with accents are made from the plain ones)\r\n");
        int mode = 1;
        char line[300];
        for (size_t a = 0; a < sz; ) {
            size_t b = a;
            while (b < sz && d[b] != '\n' && d[b] != '\r') b++;
            snprintf(line, sizeof line, "%.*s", (int)(b - a < 290 ? b - a : 290), (const char *)d + a);
            a = b + 1;
            if (!line[0] || line[0] == '#') continue;
            if (!_strnicmp(line, "List", 4)) { mode = 2; continue; }
            if (!_strnicmp(line, "Fmv", 3)) { mode = 3; continue; }
            if (!_strnicmp(line, "Sound", 5)) { mode = 4; continue; }
            if (mode == 1) {                                     /* name;title;x;y */
                char *s1 = strchr(line, ';'), *s2 = s1 ? strchr(s1 + 1, ';') : NULL;
                if (s1 && s2) { *s2 = 0; put_line(f, s1 + 1, seen, &nseen); }
            } else if (mode == 2) put_line(f, line[0] == '>' ? line + 1 : line, seen, &nseen);
            else mode = 1;                                       /* a clip or a spoken name: one line, then back */
        }
        pac_close(&pac);
    }
    fclose(f);
    return 0;
}
static void save_texts(int game)
{
    char file[MAX_PATH];
    snprintf(file, sizeof file, game ? "xx-game.txt" : "xx-launcher.txt");
    OPENFILENAMEA o = { sizeof o };
    lui_stop_countdown();
    o.hwndOwner = lui_window();
    o.lpstrFilter = "*.txt\0*.txt\0";
    o.lpstrFile = file; o.nMaxFile = sizeof file; o.lpstrDefExt = "txt";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameA(&o)) return;
    int bad = game ? game_template(file) : lui_template(file, more_texts, nmore);
    lui_ask(bad ? "The file could not be saved." : "The texts were saved.", bad ? MB_ICONERROR : MB_ICONINFORMATION);
}
/* ---- adding a language: the list has the system's language first; choosing one writes both text files (launcher, game) ready to be
 * translated and switches to it. A file that is there already is never overwritten. */
static const struct { const char *code, *name; } known[] = {   /* every ISO 639-1 language, by name */
    { "ab", "Abkhazian" }, { "aa", "Afar" }, { "af", "Afrikaans" }, { "ak", "Akan" }, { "sq", "Albanian" },
    { "am", "Amharic" }, { "ar", "Arabic" }, { "an", "Aragonese" }, { "as", "Assamese" }, { "av", "Avaric" },
    { "ay", "Aymara" }, { "az", "Azerbaijani" }, { "bm", "Bambara" }, { "ba", "Bashkir" }, { "eu", "Basque" },
    { "be", "Belarusian" }, { "bn", "Bengali" }, { "bh", "Bihari" }, { "bi", "Bislama" }, { "bs", "Bosnian" },
    { "br", "Breton" }, { "bg", "Bulgarian" }, { "my", "Burmese" }, { "ca", "Catalan" }, { "ch", "Chamorro" },
    { "ce", "Chechen" }, { "ny", "Chichewa" }, { "zh", "Chinese" }, { "cu", "Church Slavic" }, { "cv", "Chuvash" },
    { "kw", "Cornish" }, { "co", "Corsican" }, { "cr", "Cree" }, { "hr", "Croatian" }, { "cs", "Czech" },
    { "da", "Danish" }, { "dv", "Divehi" }, { "nl", "Dutch" }, { "dz", "Dzongkha" }, { "eo", "Esperanto" },
    { "et", "Estonian" }, { "ee", "Ewe" }, { "fo", "Faroese" }, { "fj", "Fijian" }, { "fi", "Finnish" },
    { "fr", "French" }, { "ff", "Fulah" }, { "gl", "Galician" }, { "lg", "Ganda" }, { "ka", "Georgian" },
    { "de", "German" }, { "el", "Greek" }, { "gn", "Guarani" }, { "gu", "Gujarati" }, { "ht", "Haitian Creole" },
    { "ha", "Hausa" }, { "he", "Hebrew" }, { "hi", "Hindi" }, { "ho", "Hiri Motu" }, { "hu", "Hungarian" },
    { "is", "Icelandic" }, { "io", "Ido" }, { "ig", "Igbo" }, { "id", "Indonesian" }, { "ia", "Interlingua" },
    { "ie", "Interlingue" }, { "iu", "Inuktitut" }, { "ik", "Inupiaq" }, { "ga", "Irish" }, { "it", "Italian" },
    { "ja", "Japanese" }, { "jv", "Javanese" }, { "kl", "Kalaallisut" }, { "kn", "Kannada" }, { "kr", "Kanuri" },
    { "ks", "Kashmiri" }, { "kk", "Kazakh" }, { "km", "Khmer" }, { "ki", "Kikuyu" }, { "rw", "Kinyarwanda" },
    { "rn", "Kirundi" }, { "kv", "Komi" }, { "kg", "Kongo" }, { "ko", "Korean" }, { "kj", "Kuanyama" },
    { "ku", "Kurdish" }, { "ky", "Kyrgyz" }, { "lo", "Lao" }, { "la", "Latin" }, { "lv", "Latvian" },
    { "li", "Limburgish" }, { "ln", "Lingala" }, { "lt", "Lithuanian" }, { "lu", "Luba-Katanga" }, { "lb", "Luxembourgish" },
    { "mk", "Macedonian" }, { "mg", "Malagasy" }, { "ms", "Malay" }, { "ml", "Malayalam" }, { "mt", "Maltese" },
    { "gv", "Manx" }, { "mi", "Maori" }, { "mr", "Marathi" }, { "mh", "Marshallese" }, { "mn", "Mongolian" },
    { "na", "Nauru" }, { "nv", "Navajo" }, { "ng", "Ndonga" }, { "ne", "Nepali" }, { "nd", "North Ndebele" },
    { "se", "Northern Sami" }, { "no", "Norwegian" }, { "nb", "Norwegian Bokmal" }, { "nn", "Norwegian Nynorsk" }, { "oc", "Occitan" },
    { "or", "Odia" }, { "oj", "Ojibwa" }, { "om", "Oromo" }, { "os", "Ossetian" }, { "pi", "Pali" },
    { "ps", "Pashto" }, { "fa", "Persian" }, { "pl", "Polish" }, { "pt", "Portuguese" }, { "pa", "Punjabi" },
    { "qu", "Quechua" }, { "ro", "Romanian" }, { "rm", "Romansh" }, { "ru", "Russian" }, { "sm", "Samoan" },
    { "sg", "Sango" }, { "sa", "Sanskrit" }, { "sc", "Sardinian" }, { "gd", "Scottish Gaelic" }, { "sr", "Serbian" },
    { "sn", "Shona" }, { "ii", "Sichuan Yi" }, { "sd", "Sindhi" }, { "si", "Sinhala" }, { "sk", "Slovak" },
    { "sl", "Slovenian" }, { "so", "Somali" }, { "nr", "South Ndebele" }, { "st", "Southern Sotho" }, { "es", "Spanish" },
    { "su", "Sundanese" }, { "sw", "Swahili" }, { "ss", "Swati" }, { "sv", "Swedish" }, { "tl", "Tagalog" },
    { "ty", "Tahitian" }, { "tg", "Tajik" }, { "ta", "Tamil" }, { "tt", "Tatar" }, { "te", "Telugu" },
    { "th", "Thai" }, { "bo", "Tibetan" }, { "ti", "Tigrinya" }, { "to", "Tongan" }, { "ts", "Tsonga" },
    { "tn", "Tswana" }, { "tr", "Turkish" }, { "tk", "Turkmen" }, { "tw", "Twi" }, { "uk", "Ukrainian" },
    { "ur", "Urdu" }, { "ug", "Uyghur" }, { "uz", "Uzbek" }, { "ve", "Venda" }, { "vi", "Vietnamese" },
    { "vo", "Volapuk" }, { "wa", "Walloon" }, { "cy", "Welsh" }, { "fy", "Western Frisian" }, { "wo", "Wolof" },
    { "xh", "Xhosa" }, { "yi", "Yiddish" }, { "yo", "Yoruba" }, { "za", "Zhuang" }, { "zu", "Zulu" } };
#define NKNOWN (int)(sizeof known / sizeof known[0])
static char add_text[NKNOWN + 2][80];
static const char *add_names[NKNOWN + 2];
static void name_in(const char *file, const char *name)      /* "language => " becomes "language => Name" */
{
    static char b[200000];
    FILE *f = fopen(file, "rb");
    size_t n = f ? fread(b, 1, sizeof b - 200, f) : 0, k;
    if (f) fclose(f);
    b[n] = 0;
    char *p = strstr(b, "language => \r\n");
    if (!p) return;
    k = strlen(name);
    memmove(p + 12 + k, p + 12, strlen(p + 12) + 1);
    memcpy(p + 12, name, k);
    if ((f = fopen(file, "wb"))) { fputs(b, f); fclose(f); }
}
static void add_language(int i)
{
    if (i < 1) return;
    const char *code = i == 1 ? lang_system() : known[i - 2].code, *name = code;
    char f[MAX_PATH], g[MAX_PATH];
    for (int k = 0; k < NKNOWN; k++) if (!strcmp(known[k].code, code)) name = known[k].name;
    if (!strcmp(code, "en")) return;
    {
        char q[200];
        snprintf(q, sizeof q, "%s: %s (%s)?", T("Add this language and switch to it"), name, code);
        if (lui_ask(q, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    }
    snprintf(f, sizeof f, "%.200s\\%s.txt", langs, code);
    snprintf(g, sizeof g, "%.200s\\game\\%s.txt", langs, code);
    CreateDirectoryA(langs, NULL);
    { char gd[MAX_PATH]; snprintf(gd, sizeof gd, "%.200s\\game", langs); CreateDirectoryA(gd, NULL); }
    if (!exists(f)) { lui_template(f, more_texts, nmore); name_in(f, name); }
    if (!exists(g)) { game_template(g); name_in(g, name); }
    find_languages();
    for (int k = 0; k < nlang; k++) if (!strcmp(lang_code[k], code)) set_language(k);
    snprintf(status_text, sizeof status_text, "%s: %s", T("Language added; its files are in the lang folder"), name);
    lui_redraw();
}
static void fill_add_names(void)
{
    const char *sys = lang_system(), *sn = sys;
    for (int k = 0; k < NKNOWN; k++) if (!strcmp(known[k].code, sys)) sn = known[k].name;
    snprintf(add_text[0], sizeof add_text[0], "%s", "Choose ...");
    snprintf(add_text[1], sizeof add_text[1], "%s (%s)", sn, sys);
    for (int k = 0; k < NKNOWN; k++) snprintf(add_text[k + 2], sizeof add_text[0], "%s (%s)", known[k].name, known[k].code);
    for (int k = 0; k < NKNOWN + 2; k++) add_names[k] = add_text[k];
}
static int add_get(void) { return 0; }
static void save_launcher_texts(void) { save_texts(0); }
static void save_game_texts(void) { save_texts(1); }
/* de-launcher.txt / de-game.txt / de.txt; which of the two it is says its first line */
static int import_texts(const char *file)
{
    static char b[400000];
    char code[16], to[MAX_PATH], *t;
    const char *name = file;
    for (const char *p = file; *p; p++) if (*p == '\\' || *p == '/') name = p + 1;
    size_t c = strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"), n;
    if (c < 2 || c > 3 || !strncmp(name, "xx", 2)) return 0;
    snprintf(code, sizeof code, "%.*s", (int)c, name);
    _strlwr(code);
    FILE *f = fopen(file, "rb");
    if (!f) return 0;
    n = fread(b, 1, sizeof b - 1, f);
    b[n] = 0;
    fclose(f);
    if (!strstr(b, "=>")) return 0;
    t = strstr(b, "texts:");
    int game = t ? !strncmp(t + 6, " game", 5) : strstr(name, "game") != NULL;
    CreateDirectoryA(langs, NULL);
    snprintf(to, sizeof to, "%.200s\\game", langs);
    CreateDirectoryA(to, NULL);
    snprintf(to, sizeof to, "%.200s%s\\%s.txt", langs, game ? "\\game" : "", code);
    if (!CopyFileA(file, to, FALSE)) return 0;
    find_languages();
    for (int i = 0; i < nlang; i++) if (!strcmp(lang_code[i], code)) set_language(i);
    return 1;
}
static void load_texts(void)
{
    char file[MAX_PATH] = "";
    OPENFILENAMEA o = { sizeof o };
    lui_stop_countdown();
    o.hwndOwner = lui_window();
    o.lpstrFilter = "*.txt\0*.txt\0";
    o.lpstrFile = file; o.nMaxFile = sizeof file;
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameA(&o)) return;
    int ok = import_texts(file);
    lui_ask(ok ? "The translation was loaded." : "This is not a translation. The name of the file has to start with the code of the language (de-launcher.txt, de-game.txt).", ok ? MB_ICONINFORMATION : MB_ICONERROR);
}

/* ------------------------------------------------------------------ settings (the keys of fxfighter.ini; the defaults are the game's) */
static int is_full(void) { return lui_get("fullscreen", 0); }

/* the resolution: window sizes that fit the screen, or [desktop] + the display modes + the low ones (drawn small and scaled up) */
static int resw[80], resh[80], nres;
static char res_text[80][48];
static const char *res_names[80];
static lui_item display[];
static void add_res(int w, int h, const char *fmt)
{
    for (int i = 0; i < nres; i++) if (resw[i] == w && resh[i] == h) return;
    if (nres >= 80) return;
    int at = nres;
    if (w) while (at > 0 && resw[at - 1] && (long)resw[at - 1] * resh[at - 1] > (long)w * h) at--;
    memmove(&resw[at + 1], &resw[at], (nres - at) * sizeof(int)); memmove(&resh[at + 1], &resh[at], (nres - at) * sizeof(int));
    memmove(res_text[at + 1], res_text[at], (nres - at) * sizeof res_text[0]);
    resw[at] = w; resh[at] = h;
    snprintf(res_text[at], sizeof res_text[0], fmt, w, h);
    nres++;
}
static void fill_res(void)
{
    static const int win[][2] = { { 640, 480 }, { 800, 600 }, { 960, 720 }, { 1024, 768 }, { 1280, 720 }, { 1280, 960 }, { 1600, 900 },
                                  { 1600, 1200 }, { 1920, 1080 }, { 1920, 1440 }, { 2560, 1440 }, { 3840, 2160 } };
    static const int low[][2] = { { 320, 200 }, { 320, 240 }, { 400, 300 }, { 512, 384 }, { 640, 400 }, { 640, 480 } };
    nres = 0;
    if (is_full()) {
        add_res(0, 0, "Desktop resolution");
        DEVMODEA dm = { .dmSize = sizeof dm };
        for (int i = 0; EnumDisplaySettingsA(NULL, i, &dm); i++)
            if (dm.dmPelsWidth >= 320 && dm.dmPelsHeight >= 200 && dm.dmBitsPerPel >= 24) add_res((int)dm.dmPelsWidth, (int)dm.dmPelsHeight, "%d x %d");
        for (int i = 0; i < COUNT(low); i++) add_res(low[i][0], low[i][1], "%d x %d (scaled)");
        int w = lui_get("fullscreen_w", 0), h = lui_get("fullscreen_h", 0);
        add_res(w, h, "%d x %d");
    } else {
        RECT r;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &r, 0);
        for (int i = 0; i < COUNT(win); i++) if (win[i][0] <= r.right - r.left && win[i][1] <= r.bottom - r.top) add_res(win[i][0], win[i][1], "%d x %d");
        add_res(lui_get("window_w", 1280), lui_get("window_h", 960), "%d x %d");
    }
    for (int i = 0; i < nres; i++) res_names[i] = res_text[i];
    display[1].n = nres;
}
static int get_res(void)
{
    int w = lui_get(is_full() ? "fullscreen_w" : "window_w", is_full() ? 0 : 1280), h = lui_get(is_full() ? "fullscreen_h" : "window_h", is_full() ? 0 : 960);
    for (int i = 0; i < nres; i++) if (resw[i] == w && resh[i] == h) return i;
    return 0;
}
static void set_res(int i)
{
    if (i < 0 || i >= nres) return;
    lui_set(is_full() ? "fullscreen_w" : "window_w", resw[i]);
    lui_set(is_full() ? "fullscreen_h" : "window_h", resh[i]);
}
static int get_mode(void) { return is_full(); }
static void set_mode(int i) { lui_set("fullscreen", i); fill_res(); }

/* every addition to the original switched off */
static void original(void)
{
    static const struct { const char *key; int v; } off[] = {
        { "msaa", 0 }, { "tex_smooth", 0 }, { "tex_hd", 0 }, { "render_scale", 100 }, { "fps", 0 }, { "cheat", 0 }, { "input_buffer", 0 },
        { "ring_guard", 0 }, { "challenger", 0 }, { "jerzan", 0 }, { "rumble", 0 }, { "intro", 1 } };
    for (int i = 0; i < COUNT(off); i++) lui_set(off[i].key, off[i].v);
    if (lui_get("round_time", 60) == 99) lui_set("round_time", 90);       /* 99 s is the port's */
    lui_stop_countdown();
    snprintf(status_text, sizeof status_text, "%s", T("Original settings: every addition is switched off"));
    lui_redraw();
}
static void reset_all(void)
{
    lui_stop_countdown();
    if (lui_ask("Set everything back to its default, the keys and controller buttons too?", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    lui_reset();
    lui_set("window_w", 1280); lui_set("window_h", 960); lui_set("fullscreen_w", 0); lui_set("fullscreen_h", 0);
    fill_res();
    lui_redraw();
}

static const char *const window_full[] = { "Window", "Fullscreen" };
static const char *const scales[] = { "100%", "75%", "50%", "35%" };
static const int scale_values[] = { 100, 75, 50, 35 };
static const char *const floor_tex[] = { "Off", "On", "Perspective" }, *const floor_det[] = { "None", "Medium", "High" };
static const char *const autos[] = { "Off", "3", "5", "10", "15", "20", "30", "60" };
static const int auto_values[] = { 0, 3, 5, 10, 15, 20, 30, 60 };
static const char *const targets[] = { "50", "60", "75", "90", "120", "144", "165", "240" };
static const int target_values[] = { 50, 60, 75, 90, 120, 144, 165, 240 };
static const char *const rounds[] = { "1", "3", "5" };
static const int round_values[] = { 1, 3, 5 };
static const char *const times[] = { "30 s", "60 s", "90 s", "99 s", "No limit" };
static const int time_values[] = { 30, 60, 90, 99, -1 };
static const char *const levels[] = { "0 (easiest)", "1", "2", "3", "4 (default)", "5", "6", "7 (hardest)" };
static const char *const speeds[] = { "48 Hz (original)", "60 Hz", "66.7 Hz" };
static const int speed_values[] = { 1, 2, 3 };
static const char *const handicaps[] = { "1", "2", "3", "4 (default)", "5", "6", "7", "8" };
static const int handicap_values[] = { 1, 2, 3, 4, 5, 6, 7, 8 };
static const char *const buffers[] = { "0 (original)", "1", "2", "3", "4 (default)", "5", "6", "7", "8", "9", "10", "11", "12" };

static const char *pad_note(void)
{
    static char t[200];
    if (!lui_pad_name()[0]) return "No controller found (it can be connected at any time)";
    snprintf(t, sizeof t, "%s: %s", T("Connected"), lui_pad_name());
    return t;
}

static lui_item display[] = {
    { LUI_SEG, "Mode", "F11 or Alt+Enter switches in the game.", NULL, 0, window_full, NULL, 2, .get = get_mode, .set = set_mode },
    { LUI_DROP, "Resolution", "Window: its size. Fullscreen: the desktop resolution is borderless; a low one is drawn small and scaled up. In the game: F9 / Shift+F9.",
      NULL, 0, res_names, NULL, 1, .get = get_res, .set = set_res },
    { LUI_SEG, "Render resolution", "Lower is faster: the picture is drawn smaller and scaled up smoothly.", "render_scale", 100, scales, scale_values, 4 },
    { LUI_TOGGLE, "Vertical sync", "Waits for the screen: no tearing.", "vsync", 1, .half = 1 },
    { LUI_TOGGLE, "Show FPS", "Frames per second in the corner. In the game: Ctrl+F11.", "fps", 0, .half = 1 },
    { LUI_TOGGLE, "Antialiasing", "Smooth edges (4x). The original had none.", "msaa", 1, .half = 1 },
    { LUI_TOGGLE, "Smooth textures", "Bilinear filtering. Off: the original's sharp texels.", "tex_smooth", 1, .half = 1 },
    { LUI_TOGGLE, "Player 1 textures", "The game's own detail switches (its DETAIL menu). In a fight: F1 / F2 / F3 / F4.", "detail1", 1, .half = 1 },
    { LUI_TOGGLE, "Player 1 smooth shading", "Gouraud shading; off: flat.", "detail2", 1, .half = 1 },
    { LUI_TOGGLE, "Player 2 textures", NULL, "detail3", 1, .half = 1 },
    { LUI_TOGGLE, "Player 2 smooth shading", NULL, "detail4", 1, .half = 1 },
    { LUI_DROP, "Floor texture", "In a fight: F5.", "detail5", 2, floor_tex, NULL, 3, .half = 1 },
    { LUI_DROP, "Floor detail", "None: no floor model and no ring-outs, as in the original.", "detail6", 2, floor_det, NULL, 3, .half = 1 },
    { LUI_TOGGLE, "Background", "The panorama behind the arena. In a fight: F6.", "detail7", 1, .half = 1 },
};
static lui_item sound[] = {
    { LUI_SLIDER, "Music", "The CD music (music\\trackNN.ogg, .mp3 or .wav). In the game: - / +, M on / off.", "music", 6, .max = 10, .step = 1 },
    { LUI_SLIDER, "Sound effects", "In the game: X on / off.", "sfx", 9, .max = 10, .step = 1 },
};
#define KEYHELP "Click, then press a key. Forward and back are seen from the player's starting side (player 1 starts on the left)."
static lui_item keyboard[] = {
    { LUI_KEY, "P1 forward", KEYHELP, "p1_forward", .sdef = "D", .half = 1 }, { LUI_KEY, "P2 forward", KEYHELP, "p2_forward", .sdef = "Left", .half = 1 },
    { LUI_KEY, "P1 back", KEYHELP, "p1_back", .sdef = "A", .half = 1 }, { LUI_KEY, "P2 back", KEYHELP, "p2_back", .sdef = "Right", .half = 1 },
    { LUI_KEY, "P1 jump", KEYHELP, "p1_up", .sdef = "W", .half = 1 }, { LUI_KEY, "P2 jump", KEYHELP, "p2_up", .sdef = "Up", .half = 1 },
    { LUI_KEY, "P1 duck", KEYHELP, "p1_down", .sdef = "S", .half = 1 }, { LUI_KEY, "P2 duck", KEYHELP, "p2_down", .sdef = "Down", .half = 1 },
    { LUI_KEY, "P1 punch", KEYHELP, "p1_punch", .sdef = "F", .half = 1 }, { LUI_KEY, "P2 punch", KEYHELP, "p2_punch", .sdef = "K", .half = 1 },
    { LUI_KEY, "P1 kick", KEYHELP, "p1_kick", .sdef = "G", .half = 1 }, { LUI_KEY, "P2 kick", KEYHELP, "p2_kick", .sdef = "L", .half = 1 },
    { LUI_NOTE, "F11: fullscreen, Ctrl+F11: FPS", .half = 1 }, { LUI_NOTE, "F9 / Shift+F9: resolution, F12: screenshot", .half = 1 },
    { LUI_NOTE, "P or Pause: pause, Esc: back", .half = 1 }, { LUI_NOTE, "Mouse: drag turns the camera, wheel: zoom", .half = 1 },
};
static lui_item controller[] = {
    { LUI_NOTE, .text = pad_note },
#define PAD(label, k, d) { LUI_PAD, label, "Click (A), then press the button. Right click: one more button for the same action.", k, .sdef = d, .half = 1 }
    PAD("Punch", "pad_punch", "x,y,leftshoulder,lefttrigger"), PAD("Kick", "pad_kick", "a,b,rightshoulder,righttrigger"),
    PAD("Pause", "pad_pause", "start"), PAD("Back (Esc)", "pad_back", "back"),
    { LUI_TOGGLE, "Rumble", "The controller shakes when its fighter is hit.", "rumble", 1, .half = 1 },
    { LUI_TOGGLE, "First controller is player 2", "Player 1 plays on the keyboard.", "pad_player2", 0, .half = 1 },
    { LUI_NOTE, "Moving: d-pad or left stick. In the menus: A = OK, B = back, Start = OK." },
};
static lui_item match[] = {
    { LUI_SEG, "Rounds to win a match", "1, best of 3 or best of 5.", "rounds", 3, rounds, round_values, 3 },
    { LUI_SEG, "Round time", "99 s is the port's; the original has 30, 60, 90 and no limit.", "round_time", 60, times, time_values, 5 },
    { LUI_DROP, "CPU difficulty", NULL, "difficulty", 4, levels, NULL, 8, .half = 1 },
    { LUI_DROP, "Game speed", NULL, "speed", 1, speeds, speed_values, 3, .half = 1 },
    { LUI_DROP, "Handicap, player 1", "Two human players: how much damage the hits do.", "handicap1", 4, handicaps, handicap_values, 8, .half = 1 },
    { LUI_DROP, "Handicap, player 2", NULL, "handicap2", 4, handicaps, handicap_values, 8, .half = 1 },
    { LUI_TOGGLE, "Ring-outs", "A fighter who falls out of the ring loses the round.", "ringouts", 1, .half = 1 },
    { LUI_TOGGLE, "Quick CONTINUE", "An instant rematch after a lost match (the original's option).", "quick_continue", 0, .half = 1 },
    { LUI_TOGGLE, "Ring guard", "The port's: a human's own moves do not take him out of the ring.", "ring_guard", 1, .half = 1 },
    { LUI_TOGGLE, "Challenger can join", "The port's: player 2 presses Start (or punch) to join a 1-player game.", "challenger", 1, .half = 1 },
    { LUI_DROP, "Input buffer (ticks)", "The port's: a press too early still counts for this long. 0 = the original.", "input_buffer", 4, buffers, NULL, 13, .half = 1 },
    { LUI_TOGGLE, "Hidden fighter", "The port's: Jerzan, unfinished in the original. Hold kick on Magnon and press punch.", "jerzan", 1, .half = 1 },
};
static lui_item game[] = {
    { LUI_TOGGLE, "Cheat: no damage", "Human fighters lose no health.", "cheat", 0, .half = 1 },
    { LUI_TOGGLE, "Intro videos", "The logos and the intro at the start (any key skips them).", "intro", 1, .half = 1 },
    { LUI_SEG, "Start by itself after (s)", "Seconds without any input.", "autostart", 10, autos, auto_values, 8 },
    { LUI_SEG, "Target FPS", "What the button below aims at. The fight itself runs at 48 ticks per second; the picture can be smoother.", "targetfps", 60, targets, target_values, 8 },
    { LUI_BUTTON, "Tune the settings to it", "Tries the render resolution, antialiasing and details from the finest down and keeps the first that holds the target.", .action = tune, .enabled = ready, .half = 1 },
    { LUI_BUTTON, "Original", "Switches every addition off: antialiasing, smooth and HD textures, the port's rules, cheat, FPS.", .action = original, .half = 1 },
    { LUI_BUTTON, "Reset all settings", "Everything back to its default, the keys and buttons too.", .action = reset_all, .half = 1 },
    { LUI_BUTTON, "Run benchmark", "The same fight at full speed, with the display settings chosen here.", .action = benchmark, .enabled = ready, .half = 1 },
    { LUI_BUTTON, "Open screenshots folder", "F12 in the game saves the picture there.", .action = open_shots, .half = 1 },
    { LUI_BUTTON, "Open the manual", "All the keys, the additions and how to switch them off (manual.html).", .action = open_manual, .half = 1 },
    { LUI_NOTE, .text = bench_note },
};
static lui_item language[] = {
    { LUI_DROP, "Language", "Language of the launcher and of the game.", NULL, 0, lang_names, NULL, 2, .get = get_language, .set = set_language },
    { LUI_DROP, "Add a language", "The Windows language is the first choice. Both text files are written to the lang folder, ready to translate.", NULL, 0, add_names, NULL, NKNOWN + 2, .get = add_get, .set = add_language },
    { LUI_BUTTON, "Save the launcher's texts", "All the texts of this window, for translating.", .action = save_launcher_texts, .half = 1 },
    { LUI_BUTTON, "Save the game's texts", "The messages of the game and the credits, for translating. The menus are pictures.", .action = save_game_texts, .half = 1 },
    { LUI_BUTTON, "Load a translated file", "Its name tells the language: de-launcher.txt, de-game.txt.", .action = load_texts, .half = 1 },
};
static lui_item files[] = {
    { LUI_NOTE, .text = files_note },
    { LUI_BUTTON, "Import from files (ZIP, CD image, FIGHT.PAC + FIGHT.EXE)", "Nothing of the game is included; your files are only read. A .cue / .bin image gives the CD music too.", .action = choose_files, .enabled = idle },
    { LUI_BUTTON, "Import from a folder (the CD, or the installed game)", "FIGHT.PAC, FIGHT.EXE, the videos and the music are looked for in it.", .action = choose_folder, .enabled = idle },
    { LUI_TOGGLE, "HD textures", "textures\\<name>.png (or .tga) instead of the game's own, where there is one.", "tex_hd", 1, .half = 1 },
    { LUI_TOGGLE, "Export at start", "The game's textures are written to textures_dump as PNG.", "tex_dump", 0, .half = 1 },
    { LUI_BUTTON, "Export the textures now", "To textures_dump (PNG). Edit them, then put them in textures with the same names.", .action = export_textures, .enabled = ready, .half = 1 },
    { LUI_BUTTON, "Open the textures folder", "Where the replacements are read from.", .action = open_textures, .half = 1 },
};
static lui_page pages[] = {
    { "Display", display, COUNT(display) }, { "Sound", sound, COUNT(sound) }, { "Keyboard and mouse", keyboard, COUNT(keyboard) },
    { "Controller", controller, COUNT(controller) }, { "Match", match, COUNT(match) }, { "Game", game, COUNT(game) },
    { "Language", language, COUNT(language) }, { "Game files", files, COUNT(files) },
};

/* texts that are not in the tables above, for the translators' template (fxfighter.exe --template) */
static const char *const more_texts[] = {
    "PC, 1996 - open port", "Ready to play", "The game's files are missing: import them on the Game files page",
    "FIGHT.EXE is missing (the menus need it): import it on the Game files page", "FIGHT.EXE is missing", "music tracks", "videos",
    "The game's files are not here yet. Choose your own copy of FX Fighter Turbo: the CD, its image, a ZIP or the installed folder.",
    "The game could not be started.", "Reading the files ... (a CD image takes a minute)", "The game's files were imported", "files", ", with the music of the CD",
    "FIGHT.PAC was not found in what you chose. It is on the game's CD (in WINFIGHT.Z) or in the folder of the installed game.",
    "FIGHT.PAC is damaged or it is not the one of FX Fighter Turbo.", "FIGHT.EXE was not found: the menus need it. It is on the game's CD (in WINFIGHT.Z), next to FIGHT.PAC.",
    "FIGHT.EXE is damaged.", "Some files could not be written.",
    "The benchmark has not been run yet", "Last benchmark", "Benchmark is running ...", "Measuring the settings ...", "Set",
    "The target cannot be reached; the fastest is set", "Full resolution, antialiasing, all details", "Full resolution, all details", "75% resolution",
    "50% resolution", "50% resolution, simpler floor", "50% resolution, flat shading", "35% resolution, lowest details",
    "Original settings: every addition is switched off", "Set everything back to its default, the keys and controller buttons too?",
    "No controller found (it can be connected at any time)", "Connected", "System language", "Desktop resolution",
    "Language added; its files are in the lang folder", "Choose ...", "Add this language and switch to it",
    "The texts were saved.", "The file could not be saved.", "The translation was loaded.",
    "This is not a translation. The name of the file has to start with the code of the language (de-launcher.txt, de-game.txt)." };
static const int nmore = COUNT(more_texts);
/* what the port itself writes on the game's picture or says in a message (lang\game\<code>.txt) */
static const char *const game_messages[] = {
    "FPS display on", "FPS display off", "Music on", "Music off", "Music volume", "Sound effects on", "Sound effects off",
    "Fullscreen", "Window", "Fullscreen: desktop resolution", "Player 1 textures", "Player 1 smooth shading", "Player 2 textures",
    "Player 2 smooth shading", "Floor texture", "Background", "Off", "On", "Perspective", "Screenshot saved", "The screenshot could not be saved",
    "Benchmark is running ...", "average", "slowest 1%", "render resolution", "antialiasing", "Set", "The target cannot be reached; the fastest is set",
    "Full resolution, antialiasing, all details", "Full resolution, all details", "75% resolution", "50% resolution", "50% resolution, simpler floor",
    "50% resolution, flat shading", "35% resolution, lowest details",
    "FIGHT.PAC was not found. Import the game's files in the launcher (Game files page), or give the path of FIGHT.PAC.",
    "The menus need the original FIGHT.EXE next to FIGHT.PAC. Import the game's files in the launcher (Game files page)." };
static const int nmessages = COUNT(game_messages);

static const char version_text[] = "v" VERSION "  (" __DATE__ ")";

int launcher_main(void)
{
    char code[16];
    GetModuleFileNameA(NULL, self, sizeof self);
    snprintf(dir, sizeof dir, "%s", self);
    char *sl = strrchr(dir, '\\');
    if (sl) sl[1] = 0;
    SetCurrentDirectoryA(dir);
    join(ini, dir, "fxfighter.ini"); join(langs, dir, "lang");
    if (!exists(ini) && getenv("APPDATA")) {                  /* an older version's settings: options.cfg in %APPDATA%\FXFighter\Turbo */
        char old[MAX_PATH], line[300];
        snprintf(old, sizeof old, "%.200s\\FXFighter\\Turbo\\options.cfg", getenv("APPDATA"));
        FILE *f = fopen(old, "r"), *o = f ? fopen(ini, "w") : NULL;
        if (o) { fputs("[fxfighter]\n", o); while (fgets(line, sizeof line, f)) fputs(line, o); fclose(o); }
        if (f) fclose(f);
    }
    join(scene, dir, "data\\launcher_scene.bmp"); join(logo, dir, "data\\launcher_logo.bmp");
    find_paths();
    find_languages();
    fill_add_names();
    read_bench();

    lui_app app = { "Open Fighter Turbo", "PC, 1996 - open port", RGB(255, 154, 46), ini, "fxfighter", scene, { 0 }, logo, { 0 },
                    pages, COUNT(pages), game_ok ? 0 : COUNT(pages) - 1, ready, status, play, timer, version_text, "FX_LAUNCHER_TEST" };
    lui_use(&app);
    fill_res();
    lui_get_str("language", "", code, sizeof code);
    ensure_game_texts(code);
    lang_load(langs, code);
    for (int i = 1; i < __argc; i++) {
        /* tests:  fxfighter.exe --import <files or folders>  imports and quits */
        if (!strcmp(__argv[i], "--import")) { got_files(__argv + i + 1, __argc - i - 1); return *last_import_error != 0; }
        if (!strcmp(__argv[i], "--template")) {
            char f[MAX_PATH];
            join(f, langs, "\\template.txt");
            return lui_template(f, more_texts, nmore);
        }
        if (!strcmp(__argv[i], "--game-template") && i + 1 < __argc) return game_template(__argv[i + 1]);
        if (!strcmp(__argv[i], "--import-texts") && i + 1 < __argc) return !import_texts(__argv[i + 1]);
    }
    return lui_run();
}
