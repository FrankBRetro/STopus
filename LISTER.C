/*
 * LISTER.C - the two text-only directory listers: reading, sorting,
 * selection, scrolling, history and mouse handling.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"
#include <ctype.h>

static char (*rnames)[NAMELEN];
static int rn;
static char rpath[PATHLEN];

/* ------------------------------------------------------------ helpers */
void fix_path(char *p)
{
    int n;
    char *s;
    for (s = p; *s; s++) if (*s == '/') *s = '\\';
    if (!p[0] || p[1] != ':') {                 /* no drive: use the current one */
        char t[PATHLEN];
        t[0] = 'A' + Dgetdrv(); t[1] = ':'; t[2] = 0;
        if (p[0] != '\\') { strcat(t, "\\"); }
        strncat(t, p, PATHLEN - 4);
        strcpy(p, t);
    }
    p[0] = toupper((unsigned char)p[0]);
    if (p[2] != '\\') {                         /* "C:FOO" -> "C:\FOO" */
        memmove(p + 3, p + 2, strlen(p + 2) + 1);
        p[2] = '\\';
    }
    n = strlen(p);
    if (n < PATHLEN - 1 && p[n - 1] != '\\') { p[n] = '\\'; p[n + 1] = 0; }
}

void fmt_kb(long kb, char *out)
{
    if (kb < 10000L) sprintf(out, "%ldK", kb);
    else if (kb < 10000L * 1024L) sprintf(out, "%ld.%ldM", kb / 1024, (kb % 1024) * 10 / 1024);
    else sprintf(out, "%ld.%ldG", kb / (1024L * 1024L), (kb % (1024L * 1024L)) * 10 / (1024L * 1024L));
}

void fmt_size(long bytes, char *out)
{
    if (bytes < 10000L) sprintf(out, "%ld", bytes);
    else fmt_kb(bytes / 1024, out);
}

int wildmatch(const char *pat, const char *s)
{
    if (!strcmp(pat, "*.*") || !strcmp(pat, "*")) return 1;
    while (*pat) {
        if (*pat == '*') {
            pat++;
            if (!*pat) return 1;
            for (; *s; s++) if (wildmatch(pat, s)) return 1;
            return wildmatch(pat, s);
        }
        if (!*s) return 0;
        if (*pat != '?' && toupper((unsigned char)*pat) != toupper((unsigned char)*s)) return 0;
        pat++; s++;
    }
    return *s == 0;
}

void add_recent(const char *path)
{
    int i, j;
    for (i = 0; i < nrecent; i++)
        if (!strcmp(recent[i], path)) break;
    if (i == nrecent) {
        if (nrecent < RECENTMAX) nrecent++;
        i = nrecent - 1;
    }
    for (j = i; j > 0; j--) strcpy(recent[j], recent[j - 1]);
    strcpy(recent[0], path);
}

static void hist_push(int i)
{
    LISTER *l = &lst[i];
    if (l->hn && !strcmp(l->hist[l->hpos], l->path)) return;
    if (l->hn) l->hn = l->hpos + 1;             /* drop "forward" entries */
    if (l->hn == HISTMAX) {
        memmove(l->hist[0], l->hist[1], (HISTMAX - 1) * PATHLEN);
        l->hn--;
    }
    strcpy(l->hist[l->hn], l->path);
    l->hpos = l->hn++;
}

/* ------------------------------------------------------------ reading */
void lister_init(int i, const char *path)
{
    LISTER *l = &lst[i];
    memset(l, 0, sizeof(*l));
    strncpy(l->path, path, PATHLEN - 2);
    fix_path(l->path);
    hist_push(i);
}

static int cmp_entry(const void *a, const void *b)
{
    const ENTRY *x = a, *y = b;
    if (ISDIR(x) != ISDIR(y)) return ISDIR(x) ? -1 : 1;
    return strcmp(x->name, y->name);
}

static ENTRY *new_entry(LISTER *l)
{
    if (l->n >= l->cap) {
        int nc = l->cap + 64;
        ENTRY *e = realloc(l->ent, nc * sizeof(ENTRY));
        if (!e) return NULL;
        l->ent = e;
        l->cap = nc;
    }
    return &l->ent[l->n++];
}

int read_dir(int i)
{
    LISTER *l = &lst[i];
    _DTA dta, *old = Fgetdta();
    _DISKINFO di;
    char spec[PATHLEN + 8];
    int drive = l->path[0] - 'A', attr;
    long r;

    l->n = 0;
    l->ok = 0;
    l->label[0] = 0;
    l->freek = 0;
    if (drive < 0 || drive > 31 || !(Drvmap() & (1L << drive)))
        return 0;

    Fsetdta(&dta);
    /* volume label */
    sprintf(spec, "%c:\\*.*", l->path[0]);
    if (Fsfirst(spec, FA_LABEL) == 0 && (dta.dta_attribute & FA_LABEL))
        strncpy(l->label, dta.dta_name, NAMELEN - 1);

    sprintf(spec, "%s*.*", l->path);
    attr = FA_DIR | (prefs.hidden ? (FA_HIDDEN | FA_SYSTEM) : 0);
    r = Fsfirst(spec, attr);
    if (r == 0 || r == -33 || r == -49) {
        l->ok = 1;
        while (r == 0) {
            ENTRY *e;
            const char *n = dta.dta_name;
            int a = dta.dta_attribute;
            if (!strcmp(n, ".") || !strcmp(n, "..") || (a & FA_LABEL)) goto next;
            if (!prefs.hidden && (a & (FA_HIDDEN | FA_SYSTEM))) goto next;
            if (!(a & FA_DIR) && prefs.filteron && prefs.filter[0] && !wildmatch(prefs.filter, n)) goto next;
            if (!(e = new_entry(l))) break;
            strncpy(e->name, n, NAMELEN - 1);
            e->name[NAMELEN - 1] = 0;
            e->attr = a;
            e->size = (a & FA_DIR) ? -1 : dta.dta_size;
            e->date = dta.dta_date;
            e->time = dta.dta_time;
            e->sel = 0;
        next:
            r = Fsnext();
        }
    }
    Fsetdta(old);

    if (l->n > 1) qsort(l->ent, l->n, sizeof(ENTRY), cmp_entry);

    if (Dfree(&di, drive + 1) == 0) {
        unsigned long bpc = di.b_secsiz * di.b_clsiz;
        l->freek = bpc >= 1024 ? di.b_free * (bpc / 1024) : di.b_free * bpc / 1024;
    }
    scroll_to(i, l->top);
    hscroll_to(i, l->hoff);
    return l->ok;
}

void go_path(int i, const char *path, int addhist)
{
    LISTER *l = &lst[i];
    char old[PATHLEN];
    strcpy(old, l->path);
    strncpy(l->path, path, PATHLEN - 2);
    l->path[PATHLEN - 2] = 0;
    fix_path(l->path);
    l->top = l->hoff = 0;
    busy(1);
    if (!read_dir(i) && strcmp(old, l->path)) {
        set_err("Can't read %s", l->path);
        strcpy(l->path, old);
        read_dir(i);
        busy(0);
        inval_lister(i);
        return;
    }
    busy(0);
    if (addhist) hist_push(i);
    add_recent(l->path);
    inval_lister(i);
    if (i == src) sel_summary();
}

void go_parent(int i)
{
    char p[PATHLEN], *s;
    strcpy(p, lst[i].path);
    if (strlen(p) <= 3) return;
    p[strlen(p) - 1] = 0;
    s = strrchr(p, '\\');
    if (s) s[1] = 0;
    go_path(i, p, 1);
}

void go_root(int i)
{
    char p[PATHLEN];
    strcpy(p, lst[i].path);
    p[3] = 0;
    go_path(i, p, 1);
}

void hist_move(int i, int d)
{
    LISTER *l = &lst[i];
    int n = l->hpos + d;
    if (n < 0 || n >= l->hn) return;
    l->hpos = n;
    go_path(i, l->hist[n], 0);
}

/* ------------------------------------------------------------ selection */
int nsel(int i, int *files, int *dirs)
{
    int k, f = 0, d = 0;
    for (k = 0; k < lst[i].n; k++)
        if (lst[i].ent[k].sel) { if (ISDIR(&lst[i].ent[k])) d++; else f++; }
    if (files) *files = f;
    if (dirs) *dirs = d;
    return f + d;
}

int first_sel(int i)
{
    int k;
    for (k = 0; k < lst[i].n; k++)
        if (lst[i].ent[k].sel) return k;
    return -1;
}

void select_all(int i, int state)
{
    int k;
    for (k = 0; k < lst[i].n; k++) lst[i].ent[k].sel = state;
    inval(&L.list[i]);
    sel_summary();
}

void toggle_all(int i)
{
    int k;
    for (k = 0; k < lst[i].n; k++) lst[i].ent[k].sel = !lst[i].ent[k].sel;
    inval(&L.list[i]);
    sel_summary();
}

void select_pattern(int i, const char *pat)
{
    int k;
    for (k = 0; k < lst[i].n; k++)
        if (wildmatch(pat, lst[i].ent[k].name)) lst[i].ent[k].sel = 1;
    inval(&L.list[i]);
    sel_summary();
}

void save_reselect(int i)
{
    int k, n = nsel(i, NULL, NULL);
    free(rnames);
    rnames = NULL;
    rn = 0;
    if (!n) return;
    rnames = malloc(n * NAMELEN);
    if (!rnames) return;
    for (k = 0; k < lst[i].n; k++)
        if (lst[i].ent[k].sel) strcpy(rnames[rn++], lst[i].ent[k].name);
    strcpy(rpath, lst[i].path);
}

void reselect(int i)
{
    int k, j;
    if (!rn || strcmp(rpath, lst[i].path)) { set_msg("Nothing to reselect here"); return; }
    for (k = 0; k < lst[i].n; k++)
        for (j = 0; j < rn; j++)
            if (!strcmp(lst[i].ent[k].name, rnames[j])) { lst[i].ent[k].sel = 1; break; }
    inval(&L.list[i]);
    sel_summary();
}

/* ------------------------------------------------------------ scrolling */
void scroll_to(int i, int top)
{
    int max = lst[i].n - L.nlines;
    if (max < 0) max = 0;
    if (top > max) top = max;
    if (top < 0) top = 0;
    if (top != lst[i].top) {
        lst[i].top = top;
        if (mainwin >= 0 && !iconified) { inval(&L.list[i]); inval(&L.vtr[i]); }
    }
}

static int name_width(int i)
{
    int w = L.cols[i] - 11;
    return w < 12 ? 12 : w;
}

int line_len(int i)
{
    return name_width(i) + 11 + 26;
}

void hscroll_to(int i, int h)
{
    int max = line_len(i) - L.cols[i];
    if (max < 0) max = 0;
    if (h > max) h = max;
    if (h < 0) h = 0;
    if (h != lst[i].hoff) {
        lst[i].hoff = h;
        if (mainwin >= 0 && !iconified) { inval(&L.list[i]); inval(&L.htr[i]); }
    }
}

void format_entry(int i, const ENTRY *e, char *out, int len)
{
    static const char *mon[] = { "???","Jan","Feb","Mar","Apr","May","Jun",
                                 "Jul","Aug","Sep","Oct","Nov","Dec","???","???","???" };
    char size[16], attr[5];
    int nw = name_width(i);

    if (ISDIR(e) && e->size < 0) strcpy(size, "");
    else sprintf(size, "%ld", e->size);
    attr[0] = (e->attr & FA_RDONLY) ? 'r' : '-';
    attr[1] = (e->attr & FA_HIDDEN) ? 'h' : '-';
    attr[2] = (e->attr & FA_SYSTEM) ? 's' : '-';
    attr[3] = (e->attr & FA_CHANGED) ? 'a' : '-';
    attr[4] = 0;
    if (len < 100) { strncpy(out, e->name, len - 1); out[len - 1] = 0; return; }
    sprintf(out, "%-*.*s%11s  %02d-%s-%02d %02d:%02d:%02d  %s",
            nw, nw, e->name, size,
            e->date & 31, mon[(e->date >> 5) & 15], ((e->date >> 9) + 80) % 100,
            (e->time >> 11) & 31, (e->time >> 5) & 63, (e->time & 31) * 2,
            attr);
}

/* ------------------------------------------------------------ mouse */
static void inval_line(int i, int idx)
{
    GRECT r = L.list[i];
    int row = idx - lst[i].top;
    if (row < 0 || row >= L.nlines) return;
    r.g_y += row * fh;
    r.g_h = fh;
    inval(&r);
}

static int is_program(const char *name)
{
    const char *x = strrchr(name, '.');
    if (!x) return 0;
    return !strcmp(x, ".PRG") || !strcmp(x, ".APP") || !strcmp(x, ".TOS") ||
           !strcmp(x, ".TTP") || !strcmp(x, ".GTP") || !strcmp(x, ".ACX");
}

void click_list(int i, int mx, int my, int mb, int clicks)
{
    LISTER *l = &lst[i];
    int idx = l->top + (my - L.list[i].g_y) / fh, state, last;
    ENTRY *e;
    char full[PATHLEN];
    short x, y, b, k;

    (void)mx;
    if (idx < 0 || idx >= l->n) return;
    e = &l->ent[idx];
    sprintf(full, "%s%s", l->path, e->name);

    if (mb & 2) {                               /* right click: dir into the other lister */
        if (ISDIR(e)) { strcat(full, "\\"); go_path(1 - i, full, 1); }
        return;
    }
    if (clicks >= 2) {
        if (ISDIR(e)) { strcat(full, "\\"); go_path(i, full, 1); }
        else if (is_program(e->name)) run_file(full, 0);
        else view_file(full, 0);
        return;
    }

    /* single click: toggle, then drag to paint the same state */
    state = !e->sel;
    e->sel = state;
    inval_line(i, idx);
    last = idx;
    wind_update(BEG_MCTRL);
    for (;;) {
        int cur;
        graf_mkstate(&x, &y, &b, &k);
        if (!(b & 1)) break;
        if (y < L.list[i].g_y) { scroll_to(i, l->top - 1); cur = l->top; }
        else if (y >= L.list[i].g_y + L.nlines * fh) { scroll_to(i, l->top + 1); cur = l->top + L.nlines - 1; }
        else cur = l->top + (y - L.list[i].g_y) / fh;
        if (cur >= l->n) cur = l->n - 1;
        if (cur != last && cur >= 0) {
            int a = last < cur ? last : cur, z = last < cur ? cur : last, j;
            for (j = a; j <= z; j++)
                if (l->ent[j].sel != state) { l->ent[j].sel = state; inval_line(i, j); }
            last = cur;
        }
        evnt_timer(30L);
    }
    wind_update(END_MCTRL);
    sel_summary();
}
