/*
 * RXPORT.C - ST-Opus's STREX (ARexx style) port, STOPUS.1.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 *
 * Scripts drive the two listers and the file commands without dialogs:
 *
 *     ADDRESS 'STOPUS.1'
 *     OPTIONS RESULTS
 *     'PATH LEFT C:\SOURCE'  ;  'PATH RIGHT D:\BACKUP'
 *     'SELECT *.C'           ;  'COPY'
 *
 * Commands work on the source lister and copy or move into the other one,
 * as the buttons do.  Words that take a lister accept LEFT, RIGHT, SOURCE
 * or DEST (default SOURCE).  Lists come back one entry per line.
 * STOPUS.TXT has the full list.
 *
 * The port only exists where STREX can work (MiNT/MultiTOS, MagiC, Geneva,
 * XaAES with REXXD running); elsewhere every call here does nothing.
 */
#include "STOPUS.H"
#include <ctype.h>
#include <time.h>

static RxsPort *port;

/* ------------------------------------------------------------ helpers */
static int up(int c) { return toupper((unsigned char)c); }

static int same(const char *a, const char *b)
{
    while (*a && up(*a) == up(*b)) { a++; b++; }
    return !*a && !*b;
}

/* the next word, or what is in quotes; NULL: no more */
static char *word(char **line)
{
    char *s = *line, *w, q = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) { *line = s; return NULL; }
    if (*s == '"' || *s == '\'') q = *s++;
    for (w = s; *s && (q ? *s != q : *s != ' ' && *s != '\t'); s++) ;
    if (*s) *s++ = 0;
    *line = s;
    return w;
}

/* the rest of the line, without the blanks round it (and one pair of quotes) */
static char *rest(char **line)
{
    char *s = *line, *e;
    while (*s == ' ' || *s == '\t') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
    if (e - s >= 2 && (*s == '"' || *s == '\'') && e[-1] == *s) { e[-1] = 0; s++; }
    *line = e;
    return s;
}

static long fail(long rc, const char *fmt, const char *arg)
{
    char t[128];
    sprintf(t, fmt, arg ? arg : "");
    set_err("%s", t);
    return rc;
}

static long say(RxsResult *res, const char *s)
{
    return rxs_set_result(res, s, -1) ? 0 : fail(RXS_RC_ERROR, "Not enough memory", NULL);
}

static long say_num(RxsResult *res, long n)
{
    char t[16];
    sprintf(t, "%ld", n);
    return say(res, t);
}

/* LEFT RIGHT SOURCE DEST; -1 if the word isn't one */
static int side_of(const char *w)
{
    if (!w) return -1;
    if (same(w, "LEFT") || same(w, "L") || same(w, "1")) return 0;
    if (same(w, "RIGHT") || same(w, "R") || same(w, "2")) return 1;
    if (same(w, "SOURCE") || same(w, "SRC")) return src;
    if (same(w, "DEST") || same(w, "DESTINATION") || same(w, "DST")) return DST;
    return -1;
}

/* an optional lister word at the front of the line (default: the source) */
static int take_side(char **line)
{
    char t[16], *s = *line;
    int n = 0, i;
    while (*s == ' ' || *s == '\t') s++;
    while (s[n] && s[n] != ' ' && s[n] != '\t' && n < 15) { t[n] = s[n]; n++; }
    if (s[n] && s[n] != ' ' && s[n] != '\t') return src;   /* too long to be one */
    t[n] = 0;
    if ((i = side_of(t)) < 0) return src;
    *line = s + n;
    return i;
}

/* ON/OFF words: 1, 0, 2 for TOGGLE, -1 for anything else */
static int onoff(const char *w)
{
    if (same(w, "ON") || same(w, "1") || same(w, "YES")) return 1;
    if (same(w, "OFF") || same(w, "0") || same(w, "NO")) return 0;
    if (same(w, "TOGGLE")) return 2;
    return -1;
}

/* make lister i the source, so the file commands act on it */
static void use_source(int i)
{
    if (src != i) {
        src = i;
        inval(&L.title[0]);
        inval(&L.title[1]);
    }
}

/* ------------------------------------------------------------ lists */
static char *list;
static long  listlen, listmax;

static int add(const char *s)
{
    long n = (long)strlen(s);
    if (listlen + n + 2 > listmax) {
        char *p = realloc(list, (size_t)(listmax + 2048 + n));
        if (!p) return 0;
        list = p;
        listmax += 2048 + n;
    }
    if (listlen) list[listlen++] = '\n';
    strcpy(list + listlen, s);
    listlen += n;
    return 1;
}

static int list_ok;
static void sink(const char *line) { if (!add(line)) list_ok = 0; }

static long give_list(RxsResult *res)
{
    int ok = list_ok && rxs_set_result(res, list ? list : "", listlen);
    free(list);
    list = NULL;
    listlen = listmax = 0;
    return ok ? 0 : fail(RXS_RC_ERROR, "Not enough memory", NULL);
}

/* what: 0 files, 1 directories (with a \ after), 2 both, 3 selected */
static long entries(int i, int what, const char *pat, RxsResult *res)
{
    LISTER *l = &lst[i];
    char t[NAMELEN + 2];
    int k;
    list_ok = 1;
    for (k = 0; k < l->n && list_ok; k++) {
        ENTRY *e = &l->ent[k];
        int d = ISDIR(e) != 0;
        if (what == 0 && d) continue;
        if (what == 1 && !d) continue;
        if (what == 3 && !e->sel) continue;
        if (pat && *pat && !wildmatch(pat, e->name)) continue;
        sprintf(t, "%s%s", e->name, d ? "\\" : "");
        if (!add(t)) list_ok = 0;
    }
    return give_list(res);
}

static ENTRY *find_entry(int i, const char *name)
{
    int k;
    for (k = 0; k < lst[i].n; k++)
        if (same(lst[i].ent[k].name, name)) return &lst[i].ent[k];
    return NULL;
}

/* SIZE DATE TIME ATTR TYPE:  1094 2026-12-22 14:19:30 r--a FILE */
static long info(int i, const char *name, RxsResult *res)
{
    ENTRY *e = find_entry(i, name);
    char t[80];
    if (!e) return fail(RXS_RC_ERROR, "No %s here", name);
    sprintf(t, "%ld %04d-%02d-%02d %02d:%02d:%02d %c%c%c%c %s",
            e->size < 0 ? 0L : e->size,
            (e->date >> 9) + 1980, (e->date >> 5) & 15, e->date & 31,
            (e->time >> 11) & 31, (e->time >> 5) & 63, (e->time & 31) * 2,
            (e->attr & FA_RDONLY) ? 'r' : '-', (e->attr & FA_HIDDEN) ? 'h' : '-',
            (e->attr & FA_SYSTEM) ? 's' : '-', (e->attr & FA_CHANGED) ? 'a' : '-',
            ISDIR(e) ? "DIR" : "FILE");
    return say(res, t);
}

/* select entries matching pat in lister i: 1 on, 0 off */
static long select_pat(int i, const char *pat, int on, RxsResult *res)
{
    int k, n = 0;
    if (!pat || !*pat) return fail(RXS_RC_ERROR, "It needs a name or a pattern", NULL);
    for (k = 0; k < lst[i].n; k++)
        if (wildmatch(pat, lst[i].ent[k].name) && lst[i].ent[k].sel != on) {
            lst[i].ent[k].sel = on;
            n++;
        }
    inval(&L.list[i]);
    if (i == src) sel_summary();
    return say_num(res, n);
}

/* after a file command: RC 10 if something failed, 5 if some were skipped */
static long outcome(RxsResult *res)
{
    if (fop_bad) return RXS_RC_ERROR;           /* lasterr says what */
    if (fop_skip) {
        char t[80];
        sprintf(t, "%d done, %d skipped: they were there already (OVERWRITE is OFF)", fop_ok, fop_skip);
        set_err("%s", t);
        say_num(res, fop_ok);
        return RXS_RC_WARN;
    }
    return say_num(res, fop_ok);
}

static int need_sel(void)
{
    if (nsel(src, NULL, NULL)) return 1;
    set_err("Nothing is selected in the source lister");
    return 0;
}

/* a file named on its own is in the source directory */
static void full_name(const char *name, char *out)
{
    if (strchr(name, ':') || name[0] == '\\') strcpy(out, name);
    else sprintf(out, "%s%s", lst[src].path, name);
}

static long total_size(int i)
{
    int k, any = nsel(i, NULL, NULL);
    long t = 0;
    for (k = 0; k < lst[i].n; k++) {
        ENTRY *e = &lst[i].ent[k];
        if ((any && !e->sel) || e->size < 0) continue;
        t += e->size;
    }
    return t;
}

/* ------------------------------------------------------------ running */
static long run(char *line, int type, RxsResult *res)
{
    void *t;
    long rc;
    if (!*line) return fail(RXS_RC_ERROR, "Run what?", NULL);
    t = rxs_defer(res);
    if (!t) return fail(RXS_RC_WARN, "Too many commands are waiting", NULL);
    run_ticket = t;
    run_state = RUN_NONE;
    run_out = NULL;
    run_line(line, type, O_NONE);
    run_ticket = NULL;
    switch (run_state) {
    case RUN_WAITING: return RXS_DEFERRED;      /* answered when it ends */
    case RUN_FAILED:  return RXS_RC_ERROR;
    case RUN_DONE:
        rc = run_rc;
        if (rc == 0 && run_out) rxs_set_result(res, run_out, run_outlen);
        free(run_out);
        run_out = NULL;
        return rc;
    default:          return 0;                 /* started, or internal */
    }
}

/* ------------------------------------------------------------ commands */
static const char *help_text =
    "VERSION ERROR HELP QUIT TOFRONT ICONIFY UNICONIFY MESSAGE\n"
    "SOURCE PATH RESCAN PARENT ROOT SWAP FREE\n"
    "FILES DIRS ENTRIES SELECTED INFO\n"
    "SELECT DESELECT ALL NONE TOGGLE\n"
    "COPY MOVE DELETE MAKEDIR RENAME CLONE DATESTAMP PROTECT HIDE PRINT OVERWRITE\n"
    "GETSIZES CHECKFIT HUNT SEARCH\n"
    "READ HEXREAD EXECUTE SHELL BUTTON\n"
    "OUTPUT FILTER LOADCONFIG SAVECONFIG";

static long command(char *line, RxsResult *res)
{
    char *cmd = word(&line), *a, *b, path[PATHLEN];
    int i, v;

    if (!cmd) return fail(RXS_RC_FATAL, "No command", NULL);

    /* ---- general */
    if (same(cmd, "VERSION")) return say(res, APPNAME " " VERSION);
    if (same(cmd, "ERROR") || same(cmd, "LASTERROR")) return say(res, lasterr);
    if (same(cmd, "HELP")) return say(res, help_text);
    if (same(cmd, "QUIT")) {
        if (jobs_running() && !same(rest(&line), "FORCE"))
            return fail(RXS_RC_WARN, "Programs are still running (QUIT FORCE ends anyway)", NULL);
        quitting = 1;
        return 0;
    }
    if (same(cmd, "TOFRONT")) {
        if (iconified) uniconify();
        wind_set(mainwin, WF_TOP, 0, 0, 0, 0);
        pal_check();
        return 0;
    }
    if (same(cmd, "ICONIFY"))   { iconify(); return 0; }
    if (same(cmd, "UNICONIFY")) { uniconify(); return 0; }
    if (same(cmd, "MESSAGE"))   { set_msg("%s", rest(&line)); return 0; }

    /* ---- listers */
    if (same(cmd, "SOURCE")) {
        a = word(&line);
        if (a) {
            if ((i = side_of(a)) < 0) return fail(RXS_RC_ERROR, "SOURCE takes LEFT or RIGHT", NULL);
            use_source(i);
            sel_summary();
        }
        return say(res, src ? "RIGHT" : "LEFT");
    }
    if (same(cmd, "PATH")) {
        i = take_side(&line);
        a = rest(&line);
        if (*a) {
            if (strlen(a) > PATHLEN - 16) return fail(RXS_RC_ERROR, "That path is too long", NULL);
            strcpy(path, a);
            fix_path(path);
            go_path(i, path, 1);
            if (strcmp(lst[i].path, path) || !lst[i].ok) return fail(RXS_RC_ERROR, "Can't read %s", path);
        }
        return say(res, lst[i].path);
    }
    if (same(cmd, "RESCAN")) {
        a = word(&line);
        if (a && same(a, "BOTH")) { read_dir(0); read_dir(1); inval_lister(0); inval_lister(1); }
        else {
            i = a ? side_of(a) : src;
            if (i < 0) return fail(RXS_RC_ERROR, "RESCAN takes LEFT, RIGHT, SOURCE, DEST or BOTH", NULL);
            read_dir(i);
            inval_lister(i);
        }
        sel_summary();
        return 0;
    }
    if (same(cmd, "PARENT") || same(cmd, "ROOT")) {
        i = take_side(&line);
        if (cmd[0] == 'P' || cmd[0] == 'p') go_parent(i); else go_root(i);
        return say(res, lst[i].path);
    }
    if (same(cmd, "SWAP")) { do_internal("Swap", 0); return 0; }
    if (same(cmd, "FREE")) {
        i = take_side(&line);
        read_dir(i);
        return say_num(res, lst[i].freek);
    }

    /* ---- what is in them */
    if (same(cmd, "FILES"))    { i = take_side(&line); return entries(i, 0, word(&line), res); }
    if (same(cmd, "DIRS"))     { i = take_side(&line); return entries(i, 1, word(&line), res); }
    if (same(cmd, "ENTRIES"))  { i = take_side(&line); return entries(i, 2, word(&line), res); }
    if (same(cmd, "SELECTED")) { i = take_side(&line); return entries(i, 3, NULL, res); }
    if (same(cmd, "INFO")) {
        i = take_side(&line);
        a = rest(&line);
        if (!*a) return fail(RXS_RC_ERROR, "INFO needs a name", NULL);
        return info(i, a, res);
    }

    /* ---- selecting */
    if (same(cmd, "SELECT") || same(cmd, "DESELECT")) {
        i = take_side(&line);
        return select_pat(i, rest(&line), cmd[0] == 'S' || cmd[0] == 's', res);
    }
    if (same(cmd, "ALL") || same(cmd, "NONE") || same(cmd, "TOGGLE")) {
        i = take_side(&line);
        if (same(cmd, "TOGGLE")) toggle_all(i); else select_all(i, same(cmd, "ALL"));
        return say_num(res, nsel(i, NULL, NULL));
    }

    /* ---- file commands: the source's selection, into the other lister */
    if (same(cmd, "OVERWRITE")) {
        a = word(&line);
        if (a) {
            if ((v = onoff(a)) < 0) return fail(RXS_RC_ERROR, "OVERWRITE is ON or OFF", NULL);
            script_over = v == 2 ? !script_over : v;
        }
        v = script_over;
        return say(res, v ? "ON" : "OFF");
    }
    if (same(cmd, "COPY") || same(cmd, "MOVE")) {
        if (!need_sel()) return RXS_RC_WARN;
        if (!strcmp(lst[src].path, lst[DST].path))
            return fail(RXS_RC_ERROR, "Source and destination are the same directory", NULL);
        fop_copy(same(cmd, "MOVE"), 0);
        return outcome(res);
    }
    if (same(cmd, "DELETE")) {
        if (!need_sel()) return RXS_RC_WARN;
        fop_delete();
        return outcome(res);
    }
    if (same(cmd, "MAKEDIR")) {
        a = rest(&line);
        return fop_makedir_named(a) ? RXS_RC_ERROR : say(res, a);
    }
    if (same(cmd, "RENAME") || same(cmd, "CLONE")) {
        long r;
        a = word(&line);
        b = word(&line);
        if (!a || !b) return fail(RXS_RC_ERROR, "%s needs the old name and the new one", cmd);
        r = (cmd[0] == 'R' || cmd[0] == 'r') ? fop_rename_named(a, b) : fop_clone_named(a, b);
        return r < 0 ? RXS_RC_ERROR : r > 0 ? RXS_RC_WARN : 0;
    }
    if (same(cmd, "DATESTAMP")) {
        if (!need_sel()) return RXS_RC_WARN;
        fop_datestamp();
        return outcome(res);
    }
    if (same(cmd, "PROTECT") || same(cmd, "HIDE")) {
        int bit = (cmd[0] == 'P' || cmd[0] == 'p') ? FA_RDONLY : FA_HIDDEN;
        a = word(&line);
        v = a ? onoff(a) : 1;
        if (v < 0) return fail(RXS_RC_ERROR, "%s is ON, OFF or TOGGLE", cmd);
        if (!need_sel()) return RXS_RC_WARN;
        fop_attr_set(bit, v == 2 ? -1 : v);
        return outcome(res);
    }
    if (same(cmd, "PRINT")) {
        if (!need_sel()) return RXS_RC_WARN;
        fop_print();
        return outcome(res);
    }

    /* ---- sizes and finding */
    if (same(cmd, "GETSIZES")) {
        int was = src;
        i = take_side(&line);
        src = i;                        /* sizes are worked out in the source */
        fop_getsizes(0);
        src = was;
        return say_num(res, total_size(i));
    }
    if (same(cmd, "CHECKFIT")) {
        char t[64];
        long need;
        if (!need_sel()) return RXS_RC_WARN;
        fop_checkfit();
        need = total_size(src);
        read_dir(DST);
        sprintf(t, "%ld %ld %s", need, lst[DST].freek,
                need / 1024 <= lst[DST].freek ? "FITS" : "NOFIT");
        return say(res, t);
    }
    if (same(cmd, "HUNT") || same(cmd, "SEARCH")) {
        a = rest(&line);
        if (!*a) return fail(RXS_RC_ERROR, "%s needs a pattern or text", cmd);
        list_ok = 1;
        fop_sink = sink;
        if (same(cmd, "HUNT")) fop_hunt(a); else fop_search(a);
        fop_sink = NULL;
        return give_list(res);
    }

    /* ---- viewing and running */
    if (same(cmd, "READ") || same(cmd, "HEXREAD")) {
        a = rest(&line);
        if (!*a) return fail(RXS_RC_ERROR, "%s needs a file", cmd);
        if (strlen(a) > PATHLEN - NAMELEN - 4) return fail(RXS_RC_ERROR, "That name is too long", NULL);
        full_name(a, path);
        view_file(path, same(cmd, "HEXREAD"));
        return 0;
    }
    if (same(cmd, "EXECUTE")) return run(rest(&line), T_PROGRAM, res);
    if (same(cmd, "SHELL"))   return run(rest(&line), T_SHELL, res);
    if (same(cmd, "BUTTON")) {
        int r, c;
        a = word(&line);
        b = word(&line);
        if (!a || !b || (r = atoi(a)) < 1 || r > BROWS || (c = atoi(b)) < 1 || c > BCOLS)
            return fail(RXS_RC_ERROR, "BUTTON row column: 1-6 and 1-7", NULL);
        a = word(&line);
        {
            BUTTON *bt = &btn[r - 1][c - 1];
            FUNC *f = (a && same(a, "RIGHT")) ? &bt->rmb : &bt->lmb;
            if (f->type == T_NONE) return fail(RXS_RC_WARN, "Nothing is on that button", NULL);
            run_func(f, f == &bt->rmb);
        }
        return 0;
    }

    /* ---- settings */
    if (same(cmd, "OUTPUT")) {
        static const char *names[] = { "", "NONE", "WINDOW", "FILE", "CONSOLE" };
        a = word(&line);
        if (a) {
            for (v = O_NONE; v < NOUTS; v++) if (same(a, names[v])) break;
            if (v >= NOUTS) return fail(RXS_RC_ERROR, "OUTPUT is NONE, WINDOW, FILE or CONSOLE", NULL);
            prefs.defout = v;
            cfg_dirty = 1;
        }
        return say(res, names[prefs.defout]);
    }
    if (same(cmd, "FILTER")) {
        a = rest(&line);
        if (*a) {
            if (same(a, "OFF")) prefs.filteron = 0;
            else {
                strncpy(prefs.filter, a, LABLEN - 1);
                prefs.filter[LABLEN - 1] = 0;
                prefs.filteron = 1;
            }
            cfg_dirty = 1;
            read_dir(0); read_dir(1);
            inval_all();
        }
        return say(res, prefs.filteron ? prefs.filter : "OFF");
    }
    if (same(cmd, "LOADCONFIG") || same(cmd, "SAVECONFIG")) {
        int load = cmd[0] == 'L' || cmd[0] == 'l';
        a = rest(&line);
        if (strlen(a) > PATHLEN - 1) return fail(RXS_RC_ERROR, "That name is too long", NULL);
        if (*a) strcpy(path, a); else cfg_path(path);
        if (load ? !cfg_load(path) : !cfg_save(path)) return fail(RXS_RC_ERROR, "Can't use %s", path);
        if (load) { calc_layout(); read_dir(0); read_dir(1); inval_all(); }
        cfg_dirty = 0;
        return say(res, path);
    }

    return fail(RXS_RC_FATAL, "Unknown command %s", cmd);
}

static long handler(void *user, char *line, RxsResult *res)
{
    long rc;
    (void)user;
    script_mode = 1;
    fop_ok = fop_bad = fop_skip = 0;
    rc = command(line, res);
    script_mode = 0;
    return rc;
}

/* ------------------------------------------------------------ the port */
void port_open(void)
{
    port = rxs_open("STOPUS", gl_apid, handler, NULL);
}

void port_close(void)
{
    rxs_close(port);
    port = NULL;
}

const char *port_name(void)
{
    return port ? rxs_name(port) : "";
}

void port_reply(void *ticket, long rc, const char *s, long len)
{
    if (rc) s = NULL;                   /* a result only goes with RC 0 */
    rxs_reply(port, ticket, rc, s, s ? len : 0);
}

#if defined(__MINT__) || defined(__atarist__)
int  port_message(short *msg) { return rxs_message(port, msg); }
int  port_pending(void)        { return rxs_pending(port); }
void port_idle(void)           { rxs_idle(port); }
#else
int  port_message(short *msg) { (void)msg; return 0; }
int  port_pending(void)        { return 0; }
void port_idle(void)           { rxs_poll(port, 0); }
int  port_poll(int ms)         { return rxs_poll(port, ms); }
#endif
