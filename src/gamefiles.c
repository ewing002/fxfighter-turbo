/* See gamefiles.h. Plain C (stdio); folders are read with FindFirstFile on Windows and opendir elsewhere. */
#include "gamefiles.h"
#include "assets.h"
#include <ctype.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <direct.h>
#define SEP '\\'
#define fseek64 _fseeki64
#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif
#define mkdir1(p) _mkdir(p)
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define SEP '/'
#define fseek64 fseeko
#define mkdir1(p) mkdir((p), 0777)
#endif

static char dest[1024];
static int n_files, n_tracks, n_failed;
static struct { char path[1024], name[256]; int done; } added[128];
static int nadded;

static const char *base_of(const char *p)
{
    const char *b = p;
    for (; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}
static int ends(const char *name, const char *ext)
{
    size_t a = strlen(name), b = strlen(ext);
    if (a < b) return 0;
    for (size_t i = 0; i < b; i++) if (tolower((unsigned char)name[a - b + i]) != ext[i]) return 0;
    return 1;
}
static int is_dir(const char *p)
{
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}
static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static long long file_size(FILE *f) { long long here = ftell(f); fseek64(f, 0, SEEK_END); long long n = (long long)ftell(f); fseek64(f, here, SEEK_SET); return n; }

/* where a file of the game goes, relative to the game's folder ("" = not needed) */
static int target(const char *name, char *rel, size_t n)
{
    char b[260];
    snprintf(b, sizeof b, "%s", base_of(name));
    char *semi = strchr(b, ';');                                /* ISO names: NAME.EXT;1 */
    if (semi) *semi = 0;
    for (char *p = b; *p; p++) *p = (char)tolower((unsigned char)*p);
    const char *ext = strrchr(b, '.');
    if (!strcmp(b, "fight.pac")) snprintf(rel, n, "FIGHT.PAC");
    else if (!strcmp(b, "fight.exe")) snprintf(rel, n, "FIGHT.EXE");
    else if (!strncmp(b, "track", 5) && strlen(b) <= 13 && ext && (!strcmp(ext, ".ogg") || !strcmp(ext, ".mp3") || !strcmp(ext, ".wav")))
        snprintf(rel, n, "music%c%s", SEP, b);
    else if (ext && (!strcmp(ext, ".brp") || !strcmp(ext, ".clt") || !strcmp(ext, ".pal"))) snprintf(rel, n, "video%c%s", SEP, b);
    else return 0;
    return 1;
}
static void out_path(char *out, size_t n, const char *rel)
{
    snprintf(out, n, "%s%s", dest, rel);
    char d[1200];
    snprintf(d, sizeof d, "%s", out);
    char *s = strrchr(d, SEP);
    if (s) { *s = 0; mkdir1(d); }
}

/* a file written under another name first, so that a broken one never looks complete */
static FILE *out_open(const char *rel, char *tmp, size_t n)
{
    char p[1200];
    out_path(p, sizeof p, rel);
    snprintf(tmp, n, "%s.part", p);
    return fopen(tmp, "wb");
}
static void out_close(FILE *o, const char *tmp, const char *rel, int ok)
{
    char p[1200];
    if (fclose(o)) ok = 0;
    snprintf(p, sizeof p, "%s%s", dest, rel);
    if (ok) { remove(p); ok = rename(tmp, p) == 0; }
    if (ok) n_files++; else { n_failed++; remove(tmp); }
}

static void copy_file(const char *path, const char *name)
{
    char rel[300], tmp[1300], p[1200];
    if (!target(name, rel, sizeof rel)) return;
    snprintf(p, sizeof p, "%s%s", dest, rel);
#ifdef _WIN32
    if (!_stricmp(p, path)) { n_files++; return; }            /* it is in its place already */
#else
    if (!strcmp(p, path)) { n_files++; return; }
#endif
    FILE *in = fopen(path, "rb");
    if (!in) { n_failed++; return; }
    FILE *o = out_open(rel, tmp, sizeof tmp);
    if (!o) { fclose(in); n_failed++; return; }
    static unsigned char buf[1 << 16];
    size_t k;
    int ok = 1;
    while ((k = fread(buf, 1, sizeof buf, in)) > 0) if (fwrite(buf, 1, k, o) != k) { ok = 0; break; }
    if (ferror(in)) ok = 0;
    fclose(in);
    out_close(o, tmp, rel, ok);
}

/* ---------------------------------------------------------------- PKWare DCL "implode", binary mode (the InstallShield 3 archives)
 * The decoder follows the format as zlib's contrib/blast describes it: Shannon-Fano codes for lengths and distances, a 4 KB window. */
#define MAXBITS 13
typedef struct {
    FILE *in; long long left_in;
    unsigned char ibuf[1 << 15]; unsigned ilen, ipos;
    int bitbuf, bitcnt;
    FILE *out; long long written;
    unsigned next; int first;
    unsigned char win[4096];
    jmp_buf env;
} Dcl;
typedef struct { short count[MAXBITS + 1], symbol[256]; } Huff;

static int dcl_byte(Dcl *s)
{
    if (s->ipos == s->ilen) {
        if (s->left_in <= 0) longjmp(s->env, 1);
        unsigned n = s->left_in < (long long)sizeof s->ibuf ? (unsigned)s->left_in : (unsigned)sizeof s->ibuf;
        s->ilen = (unsigned)fread(s->ibuf, 1, n, s->in);
        if (!s->ilen) longjmp(s->env, 1);
        s->left_in -= s->ilen; s->ipos = 0;
    }
    return s->ibuf[s->ipos++];
}
static int dcl_bits(Dcl *s, int need)
{
    int val = s->bitbuf;
    while (s->bitcnt < need) { val |= dcl_byte(s) << s->bitcnt; s->bitcnt += 8; }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return val & ((1 << need) - 1);
}
static int dcl_decode(Dcl *s, const Huff *h)
{
    int len = 1, code = 0, first = 0, index = 0;
    for (; len <= MAXBITS; len++) {
        code |= dcl_bits(s, 1) ^ 1;                              /* the codes are stored inverted */
        int count = h->count[len];
        if (code < first + count) return h->symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    longjmp(s->env, 2);
}
static void dcl_construct(Huff *h, const unsigned char *rep, int n)
{
    short length[256], offs[MAXBITS + 1];
    int symbol = 0;
    do {
        int len = *rep++, left = (len >> 4) + 1;
        len &= 15;
        do length[symbol++] = (short)len; while (--left);
    } while (--n);
    n = symbol;
    memset(h->count, 0, sizeof h->count);
    for (symbol = 0; symbol < n; symbol++) h->count[length[symbol]]++;
    offs[1] = 0;
    for (int len = 1; len < MAXBITS; len++) offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (symbol = 0; symbol < n; symbol++) if (length[symbol]) h->symbol[offs[length[symbol]]++] = (short)symbol;
}
static void dcl_flush(Dcl *s)
{
    if (s->next && fwrite(s->win, 1, s->next, s->out) != s->next) longjmp(s->env, 3);
    s->written += s->next;
    s->next = 0; s->first = 0;
}
/* the compressed stream at the file position of in, csize bytes, to out; 1 = whole and size bytes long */
static int dcl_explode(FILE *in, long long csize, FILE *out, long long size)
{
    static const unsigned char lenlen[] = { 2, 35, 36, 53, 38, 23 }, distlen[] = { 2, 20, 53, 230, 247, 151, 248 };
    static const short base[16] = { 3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264 };
    static const char extra[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    static Huff lencode, distcode;
    static int made;
    Dcl *s = calloc(1, sizeof *s);
    if (!s) return 0;
    if (!made) { dcl_construct(&lencode, lenlen, sizeof lenlen); dcl_construct(&distcode, distlen, sizeof distlen); made = 1; }
    s->in = in; s->left_in = csize; s->out = out; s->first = 1;
    int ok = 0;
    if (!setjmp(s->env)) {
        int lit = dcl_bits(s, 8), dict = dcl_bits(s, 8);
        if (lit == 0 && dict >= 4 && dict <= 6) {               /* literals coded (lit 1) are not used by these archives */
            for (;;) {
                if (dcl_bits(s, 1)) {
                    int sym = dcl_decode(s, &lencode), len = base[sym] + dcl_bits(s, extra[sym]);
                    if (len == 519) break;                       /* the end */
                    int sh = len == 2 ? 2 : dict;
                    unsigned dist = ((unsigned)dcl_decode(s, &distcode) << sh) + (unsigned)dcl_bits(s, sh) + 1;
                    if (s->first && dist > s->next) longjmp(s->env, 4);
                    while (len > 0) {
                        unsigned char *to = s->win + s->next, *from = to - dist;
                        int copy = 4096;
                        if (s->next < dist) { from += copy; copy = (int)dist; }
                        copy -= (int)s->next;
                        if (copy > len) copy = len;
                        len -= copy; s->next += (unsigned)copy;
                        while (copy--) *to++ = *from++;
                        if (s->next == 4096) dcl_flush(s);
                    }
                } else {
                    s->win[s->next++] = (unsigned char)dcl_bits(s, 8);
                    if (s->next == 4096) dcl_flush(s);
                }
            }
            dcl_flush(s);
            ok = s->written == size;
        }
    }
    free(s);
    return ok;
}

/* ---------------------------------------------------------------- InstallShield 3 archives (.Z) */
static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void import_is3(const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned char h[64];
    if (!f) { n_failed++; return; }
    if (fread(h, 1, 64, f) != 64 || le32(h) != 0x8C655D13u) { fclose(f); return; }
    int nfiles = h[12] | h[13] << 8;
    uint32_t table = le32(h + 0x33);
    long long total = file_size(f);
    if (table >= total) { fclose(f); return; }
    size_t tlen = (size_t)(total - table);
    unsigned char *t = malloc(tlen);
    if (!t || fseek64(f, table, SEEK_SET) || fread(t, 1, tlen, f) != tlen) { free(t); fclose(f); n_failed++; return; }
    size_t p = 0;
    for (int i = 0; i < nfiles && p + 30 <= tlen; i++) {
        uint32_t size = le32(t + p + 3), csize = le32(t + p + 7), off = le32(t + p + 11);
        int elen = t[p + 23] | t[p + 24] << 8, nl = t[p + 29];
        char name[260], rel[300], tmp[1300];
        if (elen < 30 || p + (size_t)elen > tlen || 30 + nl > elen) break;
        snprintf(name, sizeof name, "%.*s", nl, (const char *)t + p + 30);
        p += (size_t)elen;
        if (!target(name, rel, sizeof rel)) continue;
        FILE *o = out_open(rel, tmp, sizeof tmp);
        if (!o) { n_failed++; continue; }
        int ok = !fseek64(f, off, SEEK_SET) && dcl_explode(f, csize, o, size);
        out_close(o, tmp, rel, ok);
    }
    free(t);
    fclose(f);
}

/* ---------------------------------------------------------------- CD images: ISO 9660, 2048-byte sectors, or raw 2352-byte ones */
typedef struct { FILE *f; int ss, off; } Img;
static int img_open(Img *im, const char *path)
{
    static const unsigned char sync[12] = { 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0 };
    unsigned char b[16];
    im->f = fopen(path, "rb");
    if (!im->f) return 0;
    im->ss = 2048; im->off = 0;
    if (fread(b, 1, 16, im->f) == 16 && !memcmp(b, sync, 12)) { im->ss = 2352; im->off = b[15] == 2 ? 24 : 16; }
    for (int tries = 0; tries < 2; tries++) {                    /* the volume descriptor is in sector 16 */
        if (!fseek64(im->f, 16LL * im->ss + im->off, SEEK_SET) && fread(b, 1, 6, im->f) == 6 && b[0] == 1 && !memcmp(b + 1, "CD001", 5)) return 1;
        if (im->ss == 2352) im->off = im->off == 16 ? 24 : 16; else break;
    }
    fclose(im->f); im->f = NULL;
    return 0;
}
static int img_read(Img *im, uint32_t lba, unsigned char *out, uint32_t bytes)
{
    while (bytes) {
        uint32_t n = bytes < 2048 ? bytes : 2048;
        if (fseek64(im->f, (long long)lba * im->ss + im->off, SEEK_SET) || fread(out, 1, n, im->f) != n) return 0;
        out += n; bytes -= n; lba++;
    }
    return 1;
}
static int img_copy(Img *im, uint32_t lba, uint32_t size, FILE *o)
{
    static unsigned char buf[2048 * 32];
    while (size) {
        uint32_t n = size < sizeof buf ? size : (uint32_t)sizeof buf;
        if (!img_read(im, lba, buf, n) || fwrite(buf, 1, n, o) != n) return 0;
        lba += n / 2048; size -= n;
    }
    return 1;
}
static void img_dir(Img *im, uint32_t lba, uint32_t size, int depth)
{
    if (depth > 8 || size > (1u << 20)) return;
    unsigned char *d = malloc(size + 2048);
    if (!d || !img_read(im, lba, d, (size + 2047) & ~2047u)) { free(d); return; }
    for (uint32_t p = 0; p < size; ) {
        unsigned len = d[p];
        if (!len) { p = (p / 2048 + 1) * 2048; continue; }
        if (p + len > size || len < 34) break;
        uint32_t ext = le32(d + p + 2), sz = le32(d + p + 10);
        int nl = d[p + 32];
        char name[256], rel[300], tmp[1300];
        snprintf(name, sizeof name, "%.*s", nl, (const char *)d + p + 33);
        char *semi = strchr(name, ';');
        if (semi) *semi = 0;
        if (nl == 1 && (name[0] == 0 || name[0] == 1)) { p += len; continue; }     /* . and .. */
        p += len;
        if (d[p - len + 25] & 2) { img_dir(im, ext, sz, depth + 1); continue; }
        if (ends(name, ".z")) {                                  /* the installer's archive: out to a file, then opened */
            snprintf(tmp, sizeof tmp, "%sfxfighter_import.z", dest);
            FILE *o = fopen(tmp, "wb");
            int ok = o && img_copy(im, ext, sz, o);
            if (o && fclose(o)) ok = 0;
            if (ok) import_is3(tmp); else n_failed++;
            remove(tmp);
            continue;
        }
        if (!target(name, rel, sizeof rel)) continue;
        FILE *o = out_open(rel, tmp, sizeof tmp);
        if (!o) { n_failed++; continue; }
        out_close(o, tmp, rel, img_copy(im, ext, sz, o));
    }
    free(d);
}
static int import_iso(const char *path)
{
    Img im;
    unsigned char pvd[2048];
    if (!img_open(&im, path)) return 0;
    if (img_read(&im, 16, pvd, 2048)) img_dir(&im, le32(pvd + 156 + 2), le32(pvd + 156 + 10), 0);
    fclose(im.f);
    return 1;
}

/* ---- the audio tracks of a .cue / .bin as music/trackNN.wav (44.1 kHz, 16 bits, stereo). Some images keep the samples big-endian:
 * the byte order that gives the smoother wave is taken. */
static void rip_track(const char *bin, int track, long long from, long long to)
{
    char name[32], rel[300], tmp[1300], have[1300];
    snprintf(name, sizeof name, "track%02d.wav", track);
    if (!target(name, rel, sizeof rel) || to <= from) return;
    for (int k = 0; k < 2; k++) {                                 /* an Ogg / MP3 of this track is there already: kept */
        snprintf(have, sizeof have, "%s%.*s%s", dest, (int)strlen(rel) - 4, rel, k ? ".mp3" : ".ogg");
        if (exists(have)) return;
    }
    FILE *f = fopen(bin, "rb");
    if (!f) { n_failed++; return; }
    static unsigned char buf[2352 * 32];
    long long bytes = (to - from) * 2352;
    double dle = 0, dbe = 0;
    fseek64(f, from * 2352 + bytes / 8 * 4, SEEK_SET);
    size_t got = fread(buf, 1, sizeof buf, f);
    for (size_t i = 4; i + 1 < got; i += 4) {
        int a = (int16_t)(buf[i] | buf[i + 1] << 8) - (int16_t)(buf[i - 4] | buf[i - 3] << 8);
        int b = (int16_t)(buf[i] << 8 | buf[i + 1]) - (int16_t)(buf[i - 4] << 8 | buf[i - 3]);
        dle += abs(a); dbe += abs(b);
    }
    int swap = dbe < dle;
    FILE *o = out_open(rel, tmp, sizeof tmp);
    if (!o) { fclose(f); n_failed++; return; }
    unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                            0x44, 0xAC, 0, 0, 0x10, 0xB1, 2, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a' };
    uint32_t data = (uint32_t)bytes, riff = data + 36;
    for (int i = 0; i < 4; i++) { h[4 + i] = (unsigned char)(riff >> 8 * i); h[40 + i] = (unsigned char)(data >> 8 * i); }
    int ok = fwrite(h, 1, 44, o) == 44 && !fseek64(f, from * 2352, SEEK_SET);
    for (long long left = bytes; left > 0 && ok; ) {
        size_t n = left < (long long)sizeof buf ? (size_t)left : sizeof buf;
        ok = fread(buf, 1, n, f) == n;
        if (swap) for (size_t i = 0; i + 1 < n; i += 2) { unsigned char t = buf[i]; buf[i] = buf[i + 1]; buf[i + 1] = t; }
        ok = ok && fwrite(buf, 1, n, o) == n;
        left -= (long long)n;
    }
    fclose(f);
    out_close(o, tmp, rel, ok);
    if (ok) n_tracks++;
}
/* a file the .cue names: one that was chosen with it, or the one next to it */
static const char *cue_file(const char *cue, const char *name, char *out, size_t n)
{
    const char *b = base_of(name);
    for (int i = 0; i < nadded; i++)
        if (!strcasecmp(added[i].name, b)) { added[i].done = 1; return added[i].path; }
    snprintf(out, n, "%.*s%s", (int)(base_of(cue) - cue), cue, b);
    return exists(out) ? out : NULL;
}
static void import_cue(const char *cue)
{
    FILE *f = fopen(cue, "r");
    if (!f) { n_failed++; return; }
    static char bins[8][1024];
    char line[600];
    struct { int file, num, audio; long long start; } t[100];
    int nt = 0, nb = 0;
    while (fgets(line, sizeof line, f)) {
        char *s = line + strspn(line, " \t"), name[600], found[1100];
        int num, m, sec, fr;
        if (!strncasecmp(s, "FILE", 4) && nb < 8) {
            char *q1 = strchr(s, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2) snprintf(name, sizeof name, "%.*s", (int)(q2 - q1 - 1), q1 + 1);
            else if (sscanf(s + 4, " %599s", name) != 1) continue;
            const char *p = cue_file(cue, name, found, sizeof found);
            snprintf(bins[nb++], sizeof bins[0], "%s", p ? p : "");
        } else if (!strncasecmp(s, "TRACK", 5) && nt < 100 && nb && sscanf(s + 5, "%d", &num) == 1) {
            t[nt].file = nb - 1; t[nt].num = num; t[nt].audio = strstr(s, "AUDIO") != NULL; t[nt].start = -1; nt++;
        } else if (!strncasecmp(s, "INDEX", 5) && nt && sscanf(s + 5, "%d %d:%d:%d", &num, &m, &sec, &fr) == 4 && num == 1)
            t[nt - 1].start = ((long long)m * 60 + sec) * 75 + fr;
    }
    fclose(f);
    for (int b = 0; b < nb; b++) if (bins[b][0]) import_iso(bins[b]);          /* the data track's files */
    for (int i = 0; i < nt; i++) {
        if (!t[i].audio || t[i].start < 0 || !bins[t[i].file][0]) continue;
        long long end = -1;
        if (i + 1 < nt && t[i + 1].file == t[i].file) end = t[i + 1].start;
        if (end < 0) {
            FILE *b = fopen(bins[t[i].file], "rb");
            if (!b) continue;
            end = file_size(b) / 2352;
            fclose(b);
        }
        rip_track(bins[t[i].file], t[i].num, t[i].start, end);
    }
}

/* ---------------------------------------------------------------- a file or a folder */
static void import_one(const char *path, const char *name, int depth);
static void import_folder(const char *folder, int depth)
{
    char p[1100];
    if (depth > 6) return;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    snprintf(p, sizeof p, "%.1000s\\*", folder);
    HANDLE h = FindFirstFileA(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..") || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        snprintf(p, sizeof p, "%.800s\\%.250s", folder, fd.cFileName);
        import_one(p, fd.cFileName, depth + 1);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(folder);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%.800s/%.250s", folder, e->d_name);
        import_one(p, e->d_name, depth + 1);
    }
    closedir(d);
#endif
}
static void import_one(const char *path, const char *name, int depth)
{
    if (is_dir(path)) { import_folder(path, depth); return; }
    if (ends(name, ".cue")) { import_cue(path); return; }
    if (ends(name, ".bin") || ends(name, ".img")) {
        char cue[1100];                                          /* a .bin with its .cue next to it: the .cue takes it (the music too) */
        snprintf(cue, sizeof cue, "%.*s.cue", (int)(strlen(path) - 4), path);
        if (exists(cue)) { if (!depth) import_cue(cue); return; }       /* in a folder the .cue comes up by itself */
    }
    if (ends(name, ".iso") || ends(name, ".bin") || ends(name, ".img")) { import_iso(path); return; }
    if (ends(name, ".z")) { import_is3(path); return; }
    copy_file(path, name);
}

void gf_begin(const char *d)
{
    size_t l = strlen(d);
    snprintf(dest, sizeof dest, "%s%s", d, l && (d[l - 1] == '/' || d[l - 1] == '\\') ? "" : (SEP == '/' ? "/" : "\\"));
    n_files = n_tracks = n_failed = 0;
    nadded = 0;
}
void gf_add(const char *path, const char *name)
{
    if (nadded >= (int)(sizeof added / sizeof added[0])) return;
    snprintf(added[nadded].path, sizeof added[0].path, "%s", path);
    snprintf(added[nadded].name, sizeof added[0].name, "%s", name ? name : base_of(path));
    added[nadded++].done = 0;
}
int gf_count(int what) { return what == 0 ? n_files : what == 1 ? n_tracks : n_failed; }

const char *gf_run(void)
{
    char p[1200];
    for (int i = 0; i < nadded; i++)                             /* the .cue files first: they take their .bin files */
        if (ends(added[i].name, ".cue")) { added[i].done = 1; import_cue(added[i].path); }
    for (int i = 0; i < nadded; i++) if (!added[i].done) { added[i].done = 1; import_one(added[i].path, added[i].name, 0); }
    snprintf(p, sizeof p, "%sFIGHT.PAC", dest);
    Pac pac;
    if (!exists(p)) return "FIGHT.PAC was not found in what you chose. It is on the game's CD (in WINFIGHT.Z) or in the folder of the installed game.";
    if (!pac_open(&pac, p)) return "FIGHT.PAC is damaged or it is not the one of FX Fighter Turbo.";
    pac_close(&pac);
    snprintf(p, sizeof p, "%sFIGHT.EXE", dest);
    FILE *e = fopen(p, "rb");
    if (!e) return "FIGHT.EXE was not found: the menus need it. It is on the game's CD (in WINFIGHT.Z), next to FIGHT.PAC.";
    char mz[2] = { 0, 0 };
    if (fread(mz, 1, 2, e) != 2) mz[0] = 0;
    fclose(e);
    if (mz[0] != 'M' || mz[1] != 'Z') return "FIGHT.EXE is damaged.";
    if (n_failed) return "Some files could not be written.";
    return "";
}
