/*
 * tests/HOST.C - ST-Opus's STREX port, run on Linux or macOS for testing.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 *
 * The listers, file commands, job runner and port (LISTER.C FILEOPS.C RUN.C
 * CONFIG.C RXPORT.C, and STREX's rxsdk.c) are built for the host, with the
 * GEMDOS calls they make done here over POSIX and the screen left out.
 * Atari drive X: is the folder $STOPUS_ROOT/X.  The port talks to STREX's
 * host REXXD over Unix sockets, so STREX's own RX runs scripts against it.
 *
 *     build/sthost [left right]    prints its port name, then serves it
 */
#include "STOPUS.H"
#include <errno.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/wait.h>

int port_poll(int ms);

/* ------------------------------------------------------------ MAIN.C's globals */
short vh, gl_wchar = 8, gl_hchar = 16, gl_wbox = 16, gl_hbox = 16, fw = 8, fh = 16, planes = 1, ncolours = 2;
int colmode, multitask = 1, have_mint = 1;
int mainwin = -1, iconified;
GRECT desk, work;
LAYOUT L;
LISTER lst[2];
int src;
BUTTON btn[BROWS][BCOLS];
DRVBTN drv[BROWS];
PREFS prefs;
char msgline[128], lasterr[128];
char homedir[PATHLEN];
int editmode, helpmode, quitting;
OBJECT *menu;
char recent[RECENTMAX][PATHLEN];
int nrecent, cfg_dirty, pathedit = -1;
char pathbuf[PATHLEN];
short gl_apid = 1, aes_global[16];

static int verbose;

void set_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msgline, sizeof msgline, fmt, ap);
    va_end(ap);
    if (verbose) fprintf(stderr, "msg: %s\n", msgline);
}

void set_err(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(lasterr, sizeof lasterr, fmt, ap);
    va_end(ap);
    strcpy(msgline, lasterr);
}

/* the screen isn't there: these do nothing */
void sel_summary(void) {}
void busy(int on) { (void)on; }
int  esc_pressed(void) { return 0; }
void toggle_edit(void) {}
void request_quit(void) { quitting = 1; }
void iconify(void) { iconified = 1; }
int aes_can_iconify(void) { return 0; }
void desk_changed(const char *path) { (void)path; }
void uniconify(void) { iconified = 0; }
void pal_check(void) {}
void calc_layout(void) {}
void inval(const GRECT *r) { (void)r; }
void inval_lister(int i) { (void)i; }
void inval_all(void) {}
void inval_bank(void) {}
void inval_status(void) {}
void draw_pressed(const GRECT *r, int on) { (void)r; (void)on; }
int  tw_open(const char *t, int w) { (void)t; return w; }
void tw_clear(int t) { (void)t; }
void tw_append(int t, const char *s, long n) { (void)t; (void)s; (void)n; }
void tw_puts(int t, const char *s) { (void)t; (void)s; }
int  tw_viewer(const char *t) { fprintf(stderr, "viewer: %s\n", t); return -1; }
void tw_settitle(int t, const char *s) { (void)t; (void)s; }

/* a dialog or an alert from a script command is a bug: say so */
int dlg_prompt(const char *t, const char *l, char *b, int m)
{
    (void)l; (void)b; (void)m;
    fprintf(stderr, "UNEXPECTED DIALOG: %s\n", t);
    return 0;
}
int dlg_pick(const char *t, const char **i, int n) { (void)i; (void)n; fprintf(stderr, "UNEXPECTED DIALOG: %s\n", t); return -1; }
short form_alert(short d, const char *s) { (void)d; fprintf(stderr, "UNEXPECTED ALERT: %s\n", s); return 1; }
void dlg_button(int r, int c) { (void)r; (void)c; }
void dlg_drive(int r) { (void)r; }

short wind_update(short m) { (void)m; return 1; }
short wind_set(short h, short f, short a, short b, short c, short d) { (void)h; (void)f; (void)a; (void)b; (void)c; (void)d; return 1; }
short wind_get(short h, short f, short *a, short *b, short *c, short *d) { (void)h; (void)f; *a = *b = *c = *d = 0; return 1; }
short shel_write(short m, short g, short c, void *a, const void *b) { (void)m; (void)g; (void)c; (void)a; (void)b; return 1; }
short menu_bar(OBJECT *t, short m) { (void)t; (void)m; return 1; }
short graf_mouse(short m, const MFORM *f) { (void)m; (void)f; return 1; }
short graf_mkstate(short *x, short *y, short *b, short *k) { *x = *y = *b = *k = 0; return 1; }
short form_dial(short f, short a, short b, short c, short d, short e, short g, short h, short i)
{ (void)f; (void)a; (void)b; (void)c; (void)d; (void)e; (void)g; (void)h; (void)i; return 1; }
short evnt_timer(unsigned long ms) { (void)ms; return 1; }

/* ------------------------------------------------------------ GEMDOS over POSIX */
static char root[1024];
static int curdrv = 2;                  /* C: */
static char curdir[PATHLEN] = "\\";

/* X:\A\B -> $STOPUS_ROOT/X/A/B */
static void host_path(const char *a, char *out)
{
    char t[PATHLEN * 2], *p;
    int d = curdrv;
    if (a[0] && a[1] == ':') { d = toupper((unsigned char)a[0]) - 'A'; a += 2; }
    if (*a == '\\' || *a == '/') snprintf(t, sizeof t, "%s", a);
    else snprintf(t, sizeof t, "%s%s%s", curdir, curdir[strlen(curdir) - 1] == '\\' ? "" : "\\", a);
    for (p = t; *p; p++) if (*p == '\\') *p = '/';
    snprintf(out, 2048, "%s/%c%s", root, 'A' + d, t);
    p = out + strlen(out);
    while (p > out + strlen(root) + 3 && p[-1] == '/') *--p = 0;     /* "C/A/" -> "C/A" */
}

static long errno_dos(void)
{
    switch (errno) {
    case ENOENT:  return -33;
    case ENOTDIR: return -34;
    case EACCES: case EPERM: case EEXIST: case ENOTEMPTY: case EISDIR: return -36;
    case EXDEV:   return -48;
    case ENOSPC:  return -100;
    default:      return -1;
    }
}

static void dos_time(time_t t, unsigned short *date, unsigned short *tim)
{
    struct tm *tm = localtime(&t);
    *date = (unsigned short)(((tm->tm_year - 80) << 9) | ((tm->tm_mon + 1) << 5) | tm->tm_mday);
    *tim = (unsigned short)((tm->tm_hour << 11) | (tm->tm_min << 5) | (tm->tm_sec / 2));
}

static int attr_of(const struct stat *st)
{
    int a = S_ISDIR(st->st_mode) ? FA_DIR : 0;
    if (!(st->st_mode & S_IWUSR)) a |= FA_RDONLY;
    return a;
}

/* a search per DTA */
#define MAXSEARCH 8
static struct { _DTA *dta; DIR *dir; char path[2048], pat[64]; int attr; } srch[MAXSEARCH];
static _DTA dta0, *cur_dta = &dta0;

_DTA *Fgetdta(void) { return cur_dta; }
void Fsetdta(_DTA *d) { cur_dta = d; }

long Fsnext(void)
{
    int k;
    struct dirent *de;
    for (k = 0; k < MAXSEARCH && srch[k].dta != cur_dta; k++) ;
    if (k == MAXSEARCH || !srch[k].dir) return -49;
    while ((de = readdir(srch[k].dir)) != NULL) {
        char p[2304];
        struct stat st;
        int a;
        if (strlen(de->d_name) > 12) continue;
        if (!wildmatch(srch[k].pat, de->d_name)) continue;
        snprintf(p, sizeof p, "%s/%s", srch[k].path, de->d_name);
        if (stat(p, &st)) continue;
        a = attr_of(&st);
        if ((a & FA_DIR) && !(srch[k].attr & FA_DIR)) continue;
        cur_dta->dta_attribute = (char)a;
        cur_dta->dta_size = S_ISDIR(st.st_mode) ? 0 : (long)st.st_size;
        dos_time(st.st_mtime, &cur_dta->dta_date, &cur_dta->dta_time);
        strcpy(cur_dta->dta_name, de->d_name);
        return 0;
    }
    closedir(srch[k].dir);
    srch[k].dir = NULL;
    srch[k].dta = NULL;
    return -49;
}

long Fsfirst(const char *spec, short attr)
{
    char h[2048], *s;
    int k;
    if (attr == FA_LABEL) return -33;
    host_path(spec, h);
    s = strrchr(h, '/');
    for (k = 0; k < MAXSEARCH && srch[k].dta != cur_dta; k++) ;
    if (k == MAXSEARCH) for (k = 0; k < MAXSEARCH && srch[k].dta; k++) ;
    if (k == MAXSEARCH) return -35;
    if (srch[k].dir) closedir(srch[k].dir);
    srch[k].dta = cur_dta;
    snprintf(srch[k].pat, sizeof srch[k].pat, "%s", s + 1);
    *s = 0;
    snprintf(srch[k].path, sizeof srch[k].path, "%s", h);
    srch[k].attr = attr;
    if (!(srch[k].dir = opendir(h))) { srch[k].dta = NULL; return -34; }
    return Fsnext() == 0 ? 0 : -33;
}

long Drvmap(void)
{
    long m = 0;
    int d;
    for (d = 0; d < 26; d++) {
        char p[1100];
        struct stat st;
        snprintf(p, sizeof p, "%s/%c", root, 'A' + d);
        if (!stat(p, &st) && S_ISDIR(st.st_mode)) m |= 1L << d;
    }
    return m;
}

long Dfree(_DISKINFO *di, short drive)
{
    char p[1100];
    struct statvfs v;
    snprintf(p, sizeof p, "%s/%c", root, 'A' + (drive ? drive - 1 : curdrv));
    if (statvfs(p, &v)) return -46;
    di->b_secsiz = 512;
    di->b_clsiz = 2;
    di->b_free = (unsigned long)((unsigned long long)v.f_bavail * v.f_frsize / 1024);
    di->b_total = (unsigned long)((unsigned long long)v.f_blocks * v.f_frsize / 1024);
    return 0;
}

short Dgetdrv(void) { return (short)curdrv; }
long Dsetdrv(short d) { curdrv = d; return Drvmap(); }
long Dgetpath(char *buf, short d) { (void)d; strcpy(buf, strcmp(curdir, "\\") ? curdir : ""); return 0; }
long Dsetpath(const char *p) { snprintf(curdir, sizeof curdir, "%s", *p ? p : "\\"); return 0; }

long Fopen(const char *n, short mode)
{
    char h[2048];
    int fd;
    host_path(n, h);
    fd = open(h, mode == 0 ? O_RDONLY : mode == 1 ? O_WRONLY : O_RDWR);
    return fd < 0 ? errno_dos() : fd + 100;     /* clear of 0-5, like GEMDOS */
}

long Fcreate(const char *n, short a)
{
    char h[2048];
    int fd;
    (void)a;
    host_path(n, h);
    fd = open(h, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    return fd < 0 ? errno_dos() : fd + 100;
}

static int hfd(short h) { return h >= 100 ? h - 100 : h; }
long Fclose(short h) { return close(hfd(h)) ? errno_dos() : 0; }
long Fread(short h, long n, void *b) { long r = read(hfd(h), b, (size_t)n); return r < 0 ? errno_dos() : r; }
long Fwrite(short h, long n, const void *b) { long r = write(hfd(h), b, (size_t)n); return r < 0 ? errno_dos() : r; }
long Fseek(long o, short h, short how) { off_t r = lseek(hfd(h), o, how == 0 ? SEEK_SET : how == 1 ? SEEK_CUR : SEEK_END); return r < 0 ? errno_dos() : (long)r; }

long Fdelete(const char *n) { char h[2048]; host_path(n, h); return unlink(h) ? errno_dos() : 0; }
long Dcreate(const char *n) { char h[2048]; host_path(n, h); return mkdir(h, 0755) ? errno_dos() : 0; }
long Ddelete(const char *n) { char h[2048]; host_path(n, h); return rmdir(h) ? errno_dos() : 0; }

long Frename(short z, const char *o, const char *n)
{
    char a[2048], b[2048];
    struct stat st;
    (void)z;
    host_path(o, a);
    host_path(n, b);
    if (!stat(b, &st)) return -36;              /* GEMDOS won't replace */
    return rename(a, b) ? errno_dos() : 0;
}

long Fattrib(const char *n, short rw, short attr)
{
    char h[2048];
    struct stat st;
    host_path(n, h);
    if (stat(h, &st)) return errno_dos();
    if (rw) {
        mode_t m = st.st_mode & 07777;
        m = (attr & FA_RDONLY) ? (m & ~0222) : (m | 0200);
        if (chmod(h, m)) return errno_dos();
        return attr;
    }
    return attr_of(&st);
}

long Fdatime(_DOSTIME *t, short h, short rw)
{
    struct stat st;
    if (fstat(hfd(h), &st)) return errno_dos();
    if (!rw) { dos_time(st.st_mtime, &t->date, &t->time); return 0; }
    {
        struct tm tm;
        struct timespec ts[2];
        memset(&tm, 0, sizeof tm);
        tm.tm_year = (t->date >> 9) + 80; tm.tm_mon = ((t->date >> 5) & 15) - 1; tm.tm_mday = t->date & 31;
        tm.tm_hour = t->time >> 11; tm.tm_min = (t->time >> 5) & 63; tm.tm_sec = (t->time & 31) * 2;
        tm.tm_isdst = -1;
        ts[0].tv_sec = ts[1].tv_sec = mktime(&tm);
        ts[0].tv_nsec = ts[1].tv_nsec = 0;
        return futimens(hfd(h), ts) ? errno_dos() : 0;
    }
}

unsigned short Tgetdate(void) { unsigned short d, t; dos_time(time(NULL), &d, &t); return d; }
unsigned short Tgettime(void) { unsigned short d, t; dos_time(time(NULL), &d, &t); return t; }

long Fdup(short h) { int r = dup(hfd(h)); return r < 0 ? errno_dos() : r; }
long Fforce(short s, short h) { return dup2(hfd(h), s) < 0 ? errno_dos() : 0; }

/* Pexec 100: the program is a host file (a shell script, say), run with
 * the command tail as its arguments in the current GEMDOS directory. */
long Pexec(short mode, const char *prog, const void *tail, const void *env)
{
    char h[2048], dir[2048], cmd[4096];
    const unsigned char *t = tail;
    char *av[64];
    int ac = 0;
    pid_t pid;
    if (mode != 100 && mode != 0) return -32;
    host_path(prog, h);
    host_path(".", dir);
    if (t[0] == 127 && env)
    {
        /* the ARGV scheme: ARGV=\0 prog\0 arg\0 ... \0\0; each argument is
         * one whole name, spaces and all */
        const char *e = env;
        while (*e && strncmp(e, "ARGV=", 5))
            e += strlen(e) + 1;
        if (!*e) return -33;
        e += strlen(e) + 1;             /* past ARGV=                     */
        e += strlen(e) + 1;             /* past the program's own name    */
        av[ac++] = h;
        while (*e && ac < 63)
        {
            char *a = strdup(e), *p;
            for (p = a; *p; p++) if (*p == '\\') *p = '/';
            av[ac++] = a;
            e += strlen(e) + 1;
        }
        av[ac] = NULL;
    }
    else
    {
        snprintf(cmd, sizeof cmd, "'%s' %.*s", h, t[0] < 127 ? t[0] : 0, (const char *)t + 1);
        for (char *p = cmd + strlen(h) + 3; *p; p++) if (*p == '\\') *p = '/';   /* paths in arguments */
    }
    pid = fork();
    if (pid < 0) return -39;
    if (pid == 0) {
        if (chdir(dir)) _exit(127);
        setenv("STOPUS_ROOT", root, 1);
        if (ac)
            execv(h, av);
        else
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    if (mode == 100) return pid;
    {
        int st;
        waitpid(pid, &st, 0);
        return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    }
}

/* drives named in $STOPUS_SHORT (say "D") are TOS drives: 8.3 names */
long Dpathconf(const char *p, short which)
{
    const char *sh = getenv("STOPUS_SHORT");
    int d = (p[0] && p[1] == ':') ? toupper((unsigned char)p[0]) : 'A' + curdrv;
    if (which != 3) return -32;
    return (sh && strchr(sh, d)) ? 12 : 255;
}

/* long names, as MiNT gives them; on a STOPUS_SHORT drive only 8.3 ones */
#define MAXDIRH 8
static DIR *dirh[MAXDIRH];
static int dirshort[MAXDIRH];

long Dopendir(const char *p, short flag)
{
    char h[2048];
    int k;
    (void)flag;
    for (k = 0; k < MAXDIRH && dirh[k]; k++) ;
    if (k == MAXDIRH) return -35;
    host_path(p, h);
    if (!(dirh[k] = opendir(h))) return errno_dos();
    dirshort[k] = Dpathconf(p, 3) <= 12;
    return 0x100 + k;
}

long Dreaddir(short len, long hd, char *buf)
{
    int k = (int)hd - 0x100;
    struct dirent *de;
    if (k < 0 || k >= MAXDIRH || !dirh[k]) return -37;
    while ((de = readdir(dirh[k])) != NULL)
    {
        if (dirshort[k] && strlen(de->d_name) > 12) continue;
        if ((int)strlen(de->d_name) + 5 > len) return -64;      /* ERANGE */
        memset(buf, 0, 4);
        strcpy(buf + 4, de->d_name);
        return 0;
    }
    return -49;                                                 /* ENMFIL */
}

long Dclosedir(long hd)
{
    int k = (int)hd - 0x100;
    if (k < 0 || k >= MAXDIRH || !dirh[k]) return -37;
    closedir(dirh[k]);
    dirh[k] = NULL;
    return 0;
}

/* the kernel's XATTR layout, as in LISTER.C */
typedef struct
{
    unsigned short mode;
    long index;
    unsigned short dev;
    short rdev;
    unsigned short nlink, uid, gid;
    long size, blksize, nblocks;
    unsigned short mtime, mdate, atime, adate, ctime, cdate;
    short attr;
    short res1;
    long res2[2];
} HXATTR;

long Fxattr(short flag, const char *n, void *buf)
{
    char h[2048];
    struct stat st;
    HXATTR *x = buf;
    (void)flag;
    host_path(n, h);
    if (stat(h, &st)) return errno_dos();
    memset(x, 0, sizeof(*x));
    x->mode = S_ISDIR(st.st_mode) ? 0040000 : 0100000;
    x->size = S_ISDIR(st.st_mode) ? 0 : (long)st.st_size;
    dos_time(st.st_mtime, &x->mdate, &x->mtime);
    x->attr = (short)attr_of(&st);
    return 0;
}

long Pwaitpid(short pid, short flag, long *ru)
{
    int st;
    pid_t r;
    (void)ru;
    r = waitpid(pid, &st, flag & 1 ? WNOHANG : 0);
    if (r == 0) return 0;
    if (r < 0) return -33;
    return ((long)r << 16) | (WIFEXITED(st) ? WEXITSTATUS(st) : 0x7f);
}

long Pkill(short pid, short sig) { return kill(pid, sig) ? -1 : 0; }
void *Malloc(long n) { return n < 0 ? (void *)(8L << 20) : malloc((size_t)n); }
void *Mxalloc(long n, short how) { (void)how; return Malloc(n); }
long Mfree(void *p) { free(p); return 0; }
long Cconws(const char *s) { (void)s; return 0; }
long Crawcin(void) { return 13; }
short Bcostat(short d) { (void)d; return 0; }  /* no printer */
int Getcookie(long c, long *v) { (void)c; *v = 0; return C_FOUND; }

/* ------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    const char *r = getenv("STOPUS_ROOT");
    int named = 0;

    if (!r) { fprintf(stderr, "sthost: set STOPUS_ROOT (the folder holding C/, D/...)\n"); return 2; }
    snprintf(root, sizeof root, "%s", r);
    verbose = getenv("STOPUS_VERBOSE") != NULL;
    signal(SIGPIPE, SIG_IGN);
    strcpy(homedir, "C:\\");
    cfg_defaults();
    prefs.shell[0] = 0;
    strcpy(prefs.shell, "C:\\BIN\\SH");
    L.nlines = 20;
    L.cols[0] = L.cols[1] = 60;
    lister_init(0, argc > 1 ? argv[1] : "C:\\");
    lister_init(1, argc > 2 ? argv[2] : "C:\\");
    read_dir(0);
    read_dir(1);
    port_open();
    while (!quitting) {
        port_poll(50);
        jobs_poll();
        if (!named && *port_name()) {
            printf("%s\n", port_name());
            fflush(stdout);
            named = 1;
        }
    }
    port_close();
    return 0;
}
