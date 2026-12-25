/*
 * FILEOPS.C - internal commands: copy, move, delete, rename, sizes,
 * hunt/search, attributes, printing, text and hex viewing.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"
#include <ctype.h>

const char *internal_names[] = {
    "All", "None", "Toggle", "Parent", "Root", "Copy", "CopyAs", "Move", "MoveAs",
    "Rename", "Clone", "Delete", "Makedir", "GetSizes", "ClearSizes", "CheckFit",
    "Hunt", "Search", "Run", "RunArgs", "Read", "HexRead", "Info", "Datestamp",
    "Protect", "Hidden", "Print", "PrintDir", "Select", "Reselect", "Rescan",
    "Swap", "SrcToDst", "Buffers", "Execute", "Help", "Configure", "Quit", NULL
};

/* Script mode (STREX): no dialogs or alerts.  Errors go to lasterr and are
 * counted, existing files are replaced only when script_over is set, and
 * Hunt/Search lines go to fop_sink instead of the Output window. */
int script_mode, script_over;
int fop_ok, fop_bad, fop_skip;
void (*fop_sink)(const char *line);

static char *cbuf;
#define CBUFSIZE 32768L
static int over_all, aborted;

/* ------------------------------------------------------------ small helpers */
static const char *errstr(long e)
{
    switch ((int)e) {
    case -1:  return "General error";
    case -2:  return "Drive not ready";
    case -13: return "Disk is write protected";
    case -33: return "File not found";
    case -34: return "Path not found";
    case -35: return "Too many open files";
    case -36: return "Access denied";
    case -39: return "Not enough memory";
    case -46: return "Invalid drive";
    case -48: return "Cross-device rename";
    case -100: return "Disk full";
    default:  return "GEMDOS error";
    }
}

/* Re-reads a lister after a command changed its folder, and tells the
 * desktop that the drive changed. */
static void rescan(int i)
{
    read_dir(i);
    inval_lister(i);
    desk_changed(lst[i].path);
}

static int stricmp_(const char *a, const char *b)
{
    while (*a && toupper((unsigned char)*a) == toupper((unsigned char)*b)) { a++; b++; }
    return toupper((unsigned char)*a) - toupper((unsigned char)*b);
}

int is_internal(const char *cmd)
{
    int i;
    char w[24];
    sscanf(cmd, "%23s", w);
    for (i = 0; internal_names[i]; i++)
        if (!stricmp_(w, internal_names[i])) return 1;
    return 0;
}

static void entry_path(int i, int k, char *out)
{
    sprintf(out, "%s%s", lst[i].path, lst[i].ent[k].name);
}

/* Snapshot of the selected entries (indices) of lister i */
static int *snap_sel(int i, int *count)
{
    int k, n = 0, *v = malloc((lst[i].n + 1) * sizeof(int));
    if (!v) { *count = 0; return NULL; }
    for (k = 0; k < lst[i].n; k++)
        if (lst[i].ent[k].sel) v[n++] = k;
    *count = n;
    if (!n) { free(v); set_msg("No files selected"); return NULL; }
    return v;
}

static int get_cbuf(void)
{
    if (!cbuf) cbuf = (char *)Malloc(CBUFSIZE);
    if (!cbuf || (long)cbuf < 0) { cbuf = NULL; set_err("Not enough memory to copy"); return 0; }
    return 1;
}

static int exists(const char *p)
{
    return Fattrib(p, 0, 0) >= 0;
}

const char *dos_err(long e) { return errstr(e); }

static int report(const char *what, const char *name, long err)
{
    char a[200];
    fop_bad++;
    set_err("%s %s: %s", what, name, errstr(err));
    if (script_mode) return 0;
    sprintf(a, "[3][%.28s|%.28s|%.28s][Skip|Abort]", what, name, errstr(err));
    if (form_alert(1, a) == 2) aborted = 1;
    return 0;
}

/* everything in a folder (ending in \\), hidden files and long names
 * included: see dir_list() in LISTER.C */
static ENTRY *read_names(const char *dir, int *count)
{
    ENTRY *v;
    if (dir_list(dir, &v, count) != 0)
    {
        *count = 0;
        return NULL;
    }
    return v;
}

/* a name that can't be made there (8.3 drive, path too long): lasterr
 * already says why */
static void refuse(const char *name)
{
    char a[200];
    fop_bad++;
    if (script_mode)
        return;
    sprintf(a, "[3][%.30s|%.30s|%.30s][Skip|Abort]", name,
            lasterr, strlen(lasterr) > 30 ? lasterr + 30 : "");
    if (form_alert(1, a) == 2)
        aborted = 1;
}

/* ------------------------------------------------------------ copy / move / delete */
static long copy_file(const char *from, const char *to)
{
    long fi, fo, n, w, attr;
    _DOSTIME dt;
    char a[200];

    if (!strcmp(from, to)) return -36;
    if (exists(to)) {
        if (script_mode) {
            if (!script_over) { fop_skip++; return 1; }
        } else if (prefs.confover && !over_all) {
            const char *nm = strrchr(to, '\\');
            sprintf(a, "[2][%.28s|already exists.][Replace|All|Skip]", nm ? nm + 1 : to);
            switch (form_alert(1, a)) {
            case 2: over_all = 1; break;
            case 3: fop_skip++; return 1;        /* skipped */
            }
        }
        Fattrib(to, 1, 0);
    }
    attr = Fattrib(from, 0, 0);
    if ((fi = Fopen(from, 0)) < 0) return fi;
    if ((fo = Fcreate(to, 0)) < 0) { Fclose((short)fi); return fo; }
    while ((n = Fread((short)fi, CBUFSIZE, cbuf)) > 0) {
        w = Fwrite((short)fo, n, cbuf);
        if (w != n) {
            Fclose((short)fi); Fclose((short)fo); Fdelete(to);
            return w < 0 ? w : -100;
        }
        if (esc_pressed()) { aborted = 1; break; }
    }
    Fdatime(&dt, (short)fi, 0);
    Fdatime(&dt, (short)fo, 1);
    Fclose((short)fi);
    Fclose((short)fo);
    if (aborted) { Fdelete(to); return 1; }
    if (n < 0) { Fdelete(to); return n; }
    if (attr > 0) Fattrib(to, 1, (short)(attr & (FA_RDONLY | FA_HIDDEN | FA_SYSTEM)));
    return 0;
}

static long copy_tree(const char *from, const char *to)
{
    char f[PATHLEN], t[PATHLEN];
    ENTRY *v;
    int n, k;
    long r;

    if (!strncmp(to, from, strlen(from))) return -36;   /* into itself */
    r = Dcreate(to);
    if (r < 0 && !exists(to)) return r;
    sprintf(f, "%s\\", from);
    sprintf(t, "%s\\", to);
    v = read_names(f, &n);
    for (k = 0; k < n && !aborted; k++) {
        if (!name_fits(t, v[k].name))           /* long name, 8.3 drive */
        {
            refuse(v[k].name);
            continue;
        }
        sprintf(f, "%s\\%s", from, v[k].name);
        sprintf(t, "%s\\%s", to, v[k].name);
        set_msg("Copying %s", f);
        r = (v[k].attr & FA_DIR) ? copy_tree(f, t) : copy_file(f, t);
        if (r < 0) report("Can't copy", f, r);
    }
    free(v);
    return 0;
}

static long delete_tree(const char *dir)
{
    char f[PATHLEN];
    ENTRY *v;
    int n, k;
    long r;

    sprintf(f, "%s\\", dir);
    v = read_names(f, &n);
    for (k = 0; k < n && !aborted; k++) {
        sprintf(f, "%s\\%s", dir, v[k].name);
        if (v[k].attr & FA_DIR) r = delete_tree(f);
        else {
            if (v[k].attr & FA_RDONLY) Fattrib(f, 1, 0);
            r = Fdelete(f);
        }
        if (r < 0) report("Can't delete", f, r);
        if (esc_pressed()) aborted = 1;
    }
    free(v);
    return aborted ? 1 : Ddelete(dir);
}

void fop_copy(int move, int ask)
{
    int s = src, d = DST, n, k, done = 0, *v;
    char from[PATHLEN], to[PATHLEN], nm[NAMELEN];
    long r;

    if (!ask && !strcmp(lst[s].path, lst[d].path)) { set_msg("Source and destination are the same"); return; }
    if (!(v = snap_sel(s, &n))) return;
    if (!get_cbuf()) { free(v); return; }
    save_reselect(s);
    over_all = aborted = 0;
    busy(1);
    for (k = 0; k < n && !aborted; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        strcpy(nm, e->name);
        if (ask) {
            busy(0);
            if (!dlg_prompt(move ? "Move as" : "Copy as", e->name, nm, NAMELEN - 2)) { aborted = 1; break; }
            busy(1);
        }
        if (!name_fits(lst[d].path, nm))
        {
            refuse(nm);
            e->sel = 0;
            continue;
        }
        entry_path(s, v[k], from);
        sprintf(to, "%s%s", lst[d].path, nm);
        set_msg("%s %s (%d of %d)", move ? "Moving" : "Copying", e->name, k + 1, n);
        if (move && from[0] == to[0]) {
            if (exists(to) && !ISDIR(e)) {
                if ((r = copy_file(from, to)) == 0) r = Fdelete(from);   /* asks about overwrite */
            } else if ((r = Frename(0, from, to)) < 0 && ISDIR(e)) {
                if ((r = copy_tree(from, to)) == 0 && !aborted) r = delete_tree(from);
            }
        } else if (ISDIR(e)) {
            r = copy_tree(from, to);
            if (move && r == 0 && !aborted) r = delete_tree(from);
        } else {
            r = copy_file(from, to);
            if (move && r == 0 && !aborted) {
                if (e->attr & FA_RDONLY) Fattrib(from, 1, 0);
                r = Fdelete(from);
            }
        }
        if (r < 0) report(move ? "Can't move" : "Can't copy", e->name, r);
        else if (r == 0) { done++; fop_ok++; }
        e->sel = 0;
    }
    busy(0);
    free(v);
    rescan(d);
    if (move) rescan(s); else inval(&L.list[s]);
    if (aborted) set_msg("Aborted - %d of %d done", done, n);
    else set_msg("%s %d of %d", move ? "Moved" : "Copied", done, n);
}

void fop_delete(void)
{
    int s = src, n, k, f, d, done = 0, *v;
    char a[160], p[PATHLEN];
    long r;

    if (!(v = snap_sel(s, &n))) return;
    nsel(s, &f, &d);
    if (prefs.confdel && !script_mode) {
        if (d) sprintf(a, "[3][Delete %d file(s) and %d|directory(s) with everything|inside them?][Delete|Cancel]", f, d);
        else sprintf(a, "[3][Delete %d file(s)?][Delete|Cancel]", f);
        if (form_alert(2, a) != 1) { free(v); return; }
    }
    aborted = 0;
    busy(1);
    for (k = 0; k < n && !aborted; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        entry_path(s, v[k], p);
        set_msg("Deleting %s (%d of %d)", e->name, k + 1, n);
        if (ISDIR(e)) r = delete_tree(p);
        else {
            if (e->attr & FA_RDONLY) Fattrib(p, 1, 0);
            r = Fdelete(p);
        }
        if (r < 0) report("Can't delete", e->name, r);
        else if (r == 0) { done++; fop_ok++; }
        if (esc_pressed()) aborted = 1;
    }
    busy(0);
    free(v);
    rescan(s);
    if (!strcmp(lst[s].path, lst[DST].path)) rescan(DST);
    set_msg("Deleted %d of %d", done, n);
}

void fop_makedir(void)
{
    char nm[NAMELEN] = "", p[PATHLEN];
    long r;
    if (!dlg_prompt("Make directory", "Name of the new directory:", nm, (int)name_max(lst[src].path)))
        return;
    if (!name_fits(lst[src].path, nm))
    {
        refuse(nm);
        return;
    }
    sprintf(p, "%s%s", lst[src].path, nm);
    if ((r = Dcreate(p)) < 0) { set_err("Can't create %s: %s", nm, errstr(r)); return; }
    rescan(src);
    if (!strcmp(lst[src].path, lst[DST].path)) rescan(DST);
    set_msg("Created %s", nm);
}

/* ---- named versions, for scripts (no dialogs): in the source directory */
static int bad_name(const char *nm)
{
    if (!nm || !*nm || strlen(nm) >= NAMELEN - 1 || strchr(nm, '\\') || strchr(nm, ':')) {
        set_err("Not a valid name: %s", nm ? nm : "");
        return 1;
    }
    return !name_fits(lst[src].path, nm);       /* 8.3 drive, path length */
}

static void rescan_both(void)
{
    rescan(src);
    if (!strcmp(lst[src].path, lst[DST].path)) rescan(DST);
}

long fop_makedir_named(const char *nm)
{
    char p[PATHLEN];
    long r;
    if (bad_name(nm)) return -1;
    sprintf(p, "%s%s", lst[src].path, nm);
    if ((r = Dcreate(p)) < 0) { set_err("Can't create %s: %s", nm, errstr(r)); return r; }
    rescan_both();
    return 0;
}

long fop_rename_named(const char *old, const char *nm)
{
    char from[PATHLEN], to[PATHLEN];
    long r;
    if (bad_name(old) || bad_name(nm)) return -1;
    sprintf(from, "%s%s", lst[src].path, old);
    sprintf(to, "%s%s", lst[src].path, nm);
    if ((r = Frename(0, from, to)) < 0) { set_err("Can't rename %s: %s", old, errstr(r)); return r; }
    rescan_both();
    return 0;
}

long fop_clone_named(const char *old, const char *nm)
{
    char from[PATHLEN], to[PATHLEN];
    long r, a;
    if (bad_name(old) || bad_name(nm)) return -1;
    if (!get_cbuf()) return -39;
    sprintf(from, "%s%s", lst[src].path, old);
    sprintf(to, "%s%s", lst[src].path, nm);
    if ((a = Fattrib(from, 0, 0)) < 0) { set_err("No such file: %s", old); return a; }
    aborted = 0;
    busy(1);
    r = (a & FA_DIR) ? copy_tree(from, to) : copy_file(from, to);
    busy(0);
    rescan_both();
    if (r < 0) { set_err("Can't clone %s: %s", old, errstr(r)); return r; }
    if (r > 0) { set_err("%s is there already (OVERWRITE is OFF)", nm); return 1; }
    return 0;
}

void fop_rename(void)
{
    int s = src, n, k, *v;
    char nm[NAMELEN], from[PATHLEN], to[PATHLEN];
    long r;
    if (!(v = snap_sel(s, &n))) return;
    for (k = 0; k < n; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        strcpy(nm, e->name);
        if (!dlg_prompt("Rename", e->name, nm, NAMELEN - 2)) break;
        if (strcmp(nm, e->name) && !name_fits(lst[s].path, nm))
        {
            refuse(nm);
            continue;
        }
        entry_path(s, v[k], from);
        sprintf(to, "%s%s", lst[s].path, nm);
        if (strcmp(from, to) && (r = Frename(0, from, to)) < 0)
            report("Can't rename", e->name, r);
        e->sel = 0;
    }
    free(v);
    rescan(s);
    if (!strcmp(lst[s].path, lst[DST].path)) rescan(DST);
}

void fop_clone(void)
{
    int s = src, n, k, *v;
    char nm[NAMELEN], from[PATHLEN], to[PATHLEN];
    long r;
    if (!(v = snap_sel(s, &n)) ) return;
    if (!get_cbuf()) { free(v); return; }
    over_all = aborted = 0;
    for (k = 0; k < n && !aborted; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        strcpy(nm, e->name);
        if (!dlg_prompt("Clone as", e->name, nm, NAMELEN - 2)) break;
        if (!name_fits(lst[s].path, nm))
        {
            refuse(nm);
            continue;
        }
        entry_path(s, v[k], from);
        sprintf(to, "%s%s", lst[s].path, nm);
        busy(1);
        r = ISDIR(e) ? copy_tree(from, to) : copy_file(from, to);
        busy(0);
        if (r < 0) report("Can't clone", e->name, r);
        e->sel = 0;
    }
    free(v);
    rescan(s);
}

/* ------------------------------------------------------------ sizes */
long dir_size(const char *path)
{
    char p[PATHLEN];
    ENTRY *v;
    int n, k;
    long t = 0;
    v = read_names(path, &n);
    for (k = 0; k < n && !aborted; k++) {
        if (v[k].attr & FA_DIR) {
            sprintf(p, "%s%s\\", path, v[k].name);
            t += dir_size(p);
        } else
            t += v[k].size;
    }
    free(v);
    if (esc_pressed()) aborted = 1;
    return t;
}

void fop_getsizes(int clear)
{
    LISTER *l = &lst[src];
    int k, any = nsel(src, NULL, NULL);
    char p[PATHLEN];
    aborted = 0;
    busy(1);
    for (k = 0; k < l->n && !aborted; k++) {
        ENTRY *e = &l->ent[k];
        if (!ISDIR(e) || (any && !e->sel)) continue;
        if (clear) { e->size = -1; continue; }
        set_msg("Sizing %s", e->name);
        sprintf(p, "%s%s\\", l->path, e->name);
        e->size = dir_size(p);
    }
    busy(0);
    inval(&L.list[src]);
    sel_summary();
}

void fop_checkfit(void)
{
    LISTER *l = &lst[src];
    int k;
    long need = 0;
    char p[PATHLEN], a[16], b[16];
    if (!nsel(src, NULL, NULL)) { set_msg("No files selected"); return; }
    aborted = 0;
    busy(1);
    for (k = 0; k < l->n && !aborted; k++) {
        ENTRY *e = &l->ent[k];
        if (!e->sel) continue;
        if (ISDIR(e)) {
            if (e->size < 0) { sprintf(p, "%s%s\\", l->path, e->name); e->size = dir_size(p); }
        }
        need += e->size;
    }
    busy(0);
    inval(&L.list[src]);
    fmt_size(need, a);
    fmt_kb(lst[DST].freek, b);
    set_msg("%s needed, %s free on destination - %s", a, b,
            need / 1024 <= lst[DST].freek ? "it fits" : "WON'T FIT");
}

/* ------------------------------------------------------------ hunt / search */
static int hunt_found;
static char hunt_first[PATHLEN];

static void hunt_dir(const char *dir, const char *pat)
{
    char p[PATHLEN];
    ENTRY *v;
    int n, k;
    v = read_names(dir, &n);
    for (k = 0; k < n && !aborted; k++) {
        if (wildmatch(pat, v[k].name)) {
            sprintf(p, "%s%s%s", dir, v[k].name, (v[k].attr & FA_DIR) ? "\\" : "");
            if (fop_sink) fop_sink(p);
            else { strcat(p, "\n"); tw_puts(TW_OUT, p); }
            if (!hunt_found++) strcpy(hunt_first, dir);
        }
        if (v[k].attr & FA_DIR) {
            sprintf(p, "%s%s\\", dir, v[k].name);
            set_msg("Hunting in %s", p);
            hunt_dir(p, pat);
        }
    }
    free(v);
    if (esc_pressed()) aborted = 1;
}

void fop_hunt(const char *arg)
{
    char pat[LABLEN] = "";
    if (arg && *arg) strncpy(pat, arg, LABLEN - 1);
    else if (!dlg_prompt("Hunt", "Find files matching (wildcards):", pat, LABLEN - 2)) return;
    if (!fop_sink) {
        tw_open("Hunt results", TW_OUT);
        if (prefs.clearwin) tw_clear(TW_OUT);
        tw_puts(TW_OUT, "Hunting for ");
        tw_puts(TW_OUT, pat);
        tw_puts(TW_OUT, "\n");
    }
    hunt_found = 0;
    aborted = 0;
    busy(1);
    hunt_dir(lst[src].path, pat);
    busy(0);
    set_msg("Hunt: %d found%s", hunt_found, aborted ? " (aborted)" : "");
    fop_ok = hunt_found;
    if (hunt_found && !script_mode) {
        char a[200];
        sprintf(a, "[1][Found %d match(es).|First is in|%.30s][Go there|Stay]", hunt_found, hunt_first);
        if (form_alert(1, a) == 1) go_path(src, hunt_first, 1);
    }
}

static int check_line(const char *path, char *line, int len, int lineno, const char *needle)
{
    char low[162], out[PATHLEN + 180];
    int k;
    line[len] = 0;
    for (k = 0; k <= len; k++) low[k] = toupper((unsigned char)line[k]);
    if (!strstr(low, needle)) return 0;
    sprintf(out, "%s:%d: %s", path, lineno, line);
    if (fop_sink) fop_sink(out);
    else { strcat(out, "\n"); tw_puts(TW_OUT, out); }
    return 1;
}

static int search_file(const char *path, const char *needle)
{
    char line[162];
    long h, n, i;
    int len = 0, hits = 0, lineno = 1;
    if ((h = Fopen(path, 0)) < 0) return 0;
    while ((n = Fread((short)h, CBUFSIZE, cbuf)) > 0) {
        for (i = 0; i < n; i++) {
            int c = (unsigned char)cbuf[i];
            if (c == '\n' || len == 160) {
                hits += check_line(path, line, len, lineno, needle);
                len = 0;
                if (c == '\n') { lineno++; continue; }
            }
            if (c != '\r') line[len++] = c ? c : ' ';
        }
        if (esc_pressed()) { aborted = 1; break; }
    }
    if (len) hits += check_line(path, line, len, lineno, needle);
    Fclose((short)h);
    return hits;
}

static int search_tree(const char *dir, const char *needle)
{
    char p[PATHLEN];
    ENTRY *v;
    int n, k, hits = 0;
    v = read_names(dir, &n);
    for (k = 0; k < n && !aborted; k++) {
        if (v[k].attr & FA_DIR) {
            sprintf(p, "%s%s\\", dir, v[k].name);
            hits += search_tree(p, needle);
        } else {
            sprintf(p, "%s%s", dir, v[k].name);
            set_msg("Searching %s", p);
            hits += search_file(p, needle);
        }
    }
    free(v);
    return hits;
}

void fop_search(const char *arg)
{
    static char text[64];
    char needle[64], p[PATHLEN];
    LISTER *l = &lst[src];
    int k, hits = 0, any = nsel(src, NULL, NULL);

    if (arg && *arg) strncpy(text, arg, 63);
    else if (!dlg_prompt("Search", any ? "Search selected files for:" : "Search all files here for:", text, 40)) return;
    if (!text[0] || !get_cbuf()) return;
    for (k = 0; text[k]; k++) needle[k] = toupper((unsigned char)text[k]);
    needle[k] = 0;
    if (!fop_sink) {
        tw_open("Search results", TW_OUT);
        if (prefs.clearwin) tw_clear(TW_OUT);
    }
    aborted = 0;
    busy(1);
    for (k = 0; k < l->n && !aborted; k++) {
        ENTRY *e = &l->ent[k];
        if (any && !e->sel) continue;
        sprintf(p, "%s%s", l->path, e->name);
        if (ISDIR(e)) { if (any) { strcat(p, "\\"); hits += search_tree(p, needle); } }
        else { set_msg("Searching %s", e->name); hits += search_file(p, needle); }
        e->sel = 0;
    }
    busy(0);
    inval(&L.list[src]);
    fop_ok = hits;
    set_msg("Search: %d line(s) matched%s", hits, aborted ? " (aborted)" : "");
}

/* ------------------------------------------------------------ attributes / info */
void fop_info(void)
{
    int s = src, n, k, *v;
    char a[260], sz[16];
    if (!(v = snap_sel(s, &n))) return;
    for (k = 0; k < n; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        if (ISDIR(e) && e->size < 0) strcpy(sz, "dir");
        else sprintf(sz, "%ld", e->size);
        sprintf(a, "[1][%s|Size: %s|Date: %02d/%02d/%04d  %02d:%02d|Attr: %s%s%s%s][%s|Stop]",
                e->name, sz,
                e->date & 31, (e->date >> 5) & 15, (e->date >> 9) + 1980,
                (e->time >> 11) & 31, (e->time >> 5) & 63,
                (e->attr & FA_RDONLY) ? "read-only " : "",
                (e->attr & FA_HIDDEN) ? "hidden " : "",
                (e->attr & FA_SYSTEM) ? "system " : "",
                (e->attr & FA_CHANGED) ? "archive" : "",
                k < n - 1 ? "Next" : "OK");
        e->sel = 0;
        if (form_alert(1, a) == 2) break;
    }
    free(v);
    inval(&L.list[s]);
    sel_summary();
}

void fop_datestamp(void)
{
    int s = src, n, k, done = 0, *v;
    char p[PATHLEN];
    _DOSTIME dt;
    long h;
    if (!(v = snap_sel(s, &n))) return;
    dt.time = Tgettime();
    dt.date = Tgetdate();
    for (k = 0; k < n; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        if (ISDIR(e)) continue;
        entry_path(s, v[k], p);
        if ((h = Fopen(p, 2)) >= 0) {
            Fdatime(&dt, (short)h, 1);
            Fclose((short)h);
            done++;
            fop_ok++;
        } else
            report("Can't datestamp", e->name, h);
    }
    free(v);
    rescan(s);
    set_msg("Datestamped %d file(s)", done);
}

void fop_attr(int bit) { fop_attr_set(bit, -1); }

/* mode: -1 toggle, 0 clear, 1 set */
void fop_attr_set(int bit, int mode)
{
    int s = src, n, k, *v;
    char p[PATHLEN];
    long a, r;
    if (!(v = snap_sel(s, &n))) return;
    for (k = 0; k < n; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        entry_path(s, v[k], p);
        if ((a = Fattrib(p, 0, 0)) < 0) { report("Can't read attributes of", e->name, a); continue; }
        a &= (FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_CHANGED);
        a = mode < 0 ? (a ^ bit) : mode ? (a | bit) : (a & ~bit);
        if ((r = Fattrib(p, 1, (short)a)) < 0) report("Can't change", e->name, r);
        else fop_ok++;
    }
    free(v);
    rescan(s);
    set_msg(bit == FA_RDONLY ? "Read-only changed on %d" : "Hidden changed on %d", n);
}

/* ------------------------------------------------------------ printing */
void fop_print(void)
{
    int s = src, n, k, *v;
    char p[PATHLEN], a[120];
    long fi, fo, r;
    if (!(v = snap_sel(s, &n))) return;
    sprintf(a, "[2][Print %d file(s)|to the printer port?][Print|Cancel]", n);
    if ((!script_mode && form_alert(1, a) != 1) || !get_cbuf()) { free(v); return; }
    while (!Bcostat(0)) {
        if (script_mode) { set_err("The printer is not ready"); fop_bad++; free(v); return; }
        if (form_alert(1, "[3][The printer is not ready.][Retry|Cancel]") != 1) { free(v); return; }
    }
    fo = Fopen("PRN:", 1);
    if (fo < 0) fo = 3;
    busy(1);
    for (k = 0; k < n; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        if (ISDIR(e)) continue;
        entry_path(s, v[k], p);
        set_msg("Printing %s", e->name);
        if ((fi = Fopen(p, 0)) < 0) { report("Can't open", e->name, fi); continue; }
        while ((r = Fread((short)fi, CBUFSIZE, cbuf)) > 0)
            Fwrite((short)fo, r, cbuf);
        Fwrite((short)fo, 1, "\f");
        Fclose((short)fi);
        fop_ok++;
        e->sel = 0;
    }
    if (fo != 3) Fclose((short)fo);
    busy(0);
    free(v);
    inval(&L.list[s]);
    set_msg("Printed");
}

void fop_printdir(void)
{
    LISTER *l = &lst[src];
    char buf[PATHLEN + 64];
    int k;
    tw_open("Directory listing", TW_OUT);
    if (prefs.clearwin) tw_clear(TW_OUT);
    sprintf(buf, "Directory of %s\n\n", l->path);
    tw_puts(TW_OUT, buf);
    for (k = 0; k < l->n; k++) {
        format_entry(src, &l->ent[k], buf, sizeof(buf));
        strcat(buf, "\n");
        tw_puts(TW_OUT, buf);
    }
    sprintf(buf, "\n%d entries\n", l->n);
    tw_puts(TW_OUT, buf);
}

/* ------------------------------------------------------------ viewers */
void view_file(const char *path, int hex)
{
    long h, size, n, max = hex ? 65536L : 262144L, off;
    char *b;
    int t;
    char title[PATHLEN + 8];

    if ((h = Fopen(path, 0)) < 0) { set_err("Can't open %s: %s", path, errstr(h)); return; }
    size = Fseek(0L, (short)h, 2);
    Fseek(0L, (short)h, 0);
    if (size > max) size = max;
    b = malloc(size + 1);
    if (!b) { Fclose((short)h); set_err("Not enough memory to read %s", path); return; }
    n = Fread((short)h, size, b);
    Fclose((short)h);
    if (n < 0) n = 0;

    sprintf(title, " %s%s ", hex ? "Hex: " : "", path);
    t = tw_viewer(title);
    if (t < 0) { free(b); set_msg("No window available"); return; }
    busy(1);
    if (!hex)
        tw_append(t, b, n);
    else {
        char line[90];
        for (off = 0; off < n; off += 16) {
            int k, m = (n - off) < 16 ? (int)(n - off) : 16;
            char *q = line + sprintf(line, "%06lX: ", off);
            for (k = 0; k < 16; k++)
                q += k < m ? sprintf(q, "%02X ", (unsigned char)b[off + k]) : sprintf(q, "   ");
            *q++ = ' ';
            for (k = 0; k < m; k++) {
                unsigned char c = b[off + k];
                *q++ = (c < 32 || c > 126) ? '.' : c;
            }
            *q++ = '\n';
            *q = 0;
            tw_append(t, line, q - line);
        }
    }
    if (n == max) tw_puts(t, "\n--- file truncated for viewing ---\n");
    busy(0);
    free(b);
}

void fop_read(int hex)
{
    int s = src, n, k, *v, shown = 0;
    char p[PATHLEN];
    if (!(v = snap_sel(s, &n))) return;
    for (k = 0; k < n && shown < MAXTW - 1; k++) {
        ENTRY *e = &lst[s].ent[v[k]];
        if (ISDIR(e)) continue;
        entry_path(s, v[k], p);
        view_file(p, hex);
        e->sel = 0;
        shown++;
    }
    free(v);
    inval(&L.list[s]);
    sel_summary();
}

void fop_run(int askargs)
{
    int k = first_sel(src);
    char p[PATHLEN];
    if (k < 0) { set_msg("No file selected"); return; }
    if (ISDIR(&lst[src].ent[k])) { set_msg("That's a directory"); return; }
    entry_path(src, k, p);
    lst[src].ent[k].sel = 0;
    inval(&L.list[src]);
    run_file(p, askargs);
}

/* ------------------------------------------------------------ dispatcher */
void do_internal(const char *cmd, int rmb)
{
    char w[24];
    const char *arg;
    (void)rmb;
    if (sscanf(cmd, "%23s", w) != 1) return;
    arg = cmd + strlen(w);
    while (*arg == ' ') arg++;

#define IS(x) (!stricmp_(w, x))
    if      (IS("All"))        select_all(src, 1);
    else if (IS("None"))       select_all(src, 0);
    else if (IS("Toggle"))     toggle_all(src);
    else if (IS("Parent"))     go_parent(src);
    else if (IS("Root"))       go_root(src);
    else if (IS("Copy"))       fop_copy(0, 0);
    else if (IS("CopyAs"))     fop_copy(0, 1);
    else if (IS("Move"))       fop_copy(1, 0);
    else if (IS("MoveAs"))     fop_copy(1, 1);
    else if (IS("Rename"))     fop_rename();
    else if (IS("Clone"))      fop_clone();
    else if (IS("Delete"))     fop_delete();
    else if (IS("Makedir"))    fop_makedir();
    else if (IS("GetSizes"))   fop_getsizes(0);
    else if (IS("ClearSizes")) fop_getsizes(1);
    else if (IS("CheckFit"))   fop_checkfit();
    else if (IS("Hunt"))       fop_hunt(arg);
    else if (IS("Search"))     fop_search(arg);
    else if (IS("Run"))        fop_run(0);
    else if (IS("RunArgs"))    fop_run(1);
    else if (IS("Read"))       fop_read(0);
    else if (IS("HexRead"))    fop_read(1);
    else if (IS("Info"))       fop_info();
    else if (IS("Datestamp"))  fop_datestamp();
    else if (IS("Protect"))    fop_attr(FA_RDONLY);
    else if (IS("Hidden"))     fop_attr(FA_HIDDEN);
    else if (IS("Print"))      fop_print();
    else if (IS("PrintDir"))   fop_printdir();
    else if (IS("Reselect"))   reselect(src);
    else if (IS("Rescan"))     { read_dir(src); inval_lister(src); sel_summary(); }
    else if (IS("SrcToDst"))   go_path(DST, lst[src].path, 1);
    else if (IS("Help"))       { helpmode = 1; editmode = 0; sel_summary(); }
    else if (IS("Configure"))  toggle_edit();
    else if (IS("Quit"))       request_quit();
    else if (IS("Select")) {
        static char pat[LABLEN] = "*.*";
        if (*arg) select_pattern(src, arg);
        else if (dlg_prompt("Select", "Select entries matching:", pat, LABLEN - 2))
            select_pattern(src, pat);
    }
    else if (IS("Swap")) {
        LISTER t = lst[0];
        lst[0] = lst[1];
        lst[1] = t;
        inval_all();
    }
    else if (IS("Buffers")) {
        const char *items[RECENTMAX];
        int k, sel;
        for (k = 0; k < nrecent; k++) items[k] = recent[k];
        if (nrecent && (sel = dlg_pick("Directory buffers", items, nrecent)) >= 0)
            go_path(src, recent[sel], 1);
    }
    else if (IS("Execute")) {
        static char line[CMDLEN];
        if (*arg) run_cmdline(arg, O_DEFAULT);
        else if (dlg_prompt("Execute", "Command ({f} {s} {d} codes allowed):", line, CMDLEN - 2))
            run_cmdline(line, O_DEFAULT);
    }
    else set_err("Unknown internal command: %s", w);
#undef IS
}
