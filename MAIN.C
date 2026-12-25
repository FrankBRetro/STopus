/*
 * MAIN.C - start-up, GEM event loop, mouse/keyboard dispatch.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"
#include <ctype.h>
#include <stdarg.h>
#include <time.h>

short vh, gl_wchar, gl_hchar, gl_wbox, gl_hbox, fw, fh, planes, ncolours;
int colmode, multitask, have_mint;
int mainwin = -1, iconified;
GRECT desk, work;
LAYOUT L;
LISTER lst[2];
int src;
BUTTON btn[BROWS][BCOLS];
DRVBTN drv[BROWS];
PREFS prefs;
char msgline[128] = "OK";
char lasterr[128] = "No errors";
char homedir[PATHLEN];
int editmode, helpmode, quitting;
OBJECT *menu;
char recent[RECENTMAX][PATHLEN];
int nrecent;
int cfg_dirty;
int pathedit = -1;
char pathbuf[PATHLEN];
static int pathcur;
static GRECT prevsize;
static long lastcheck;
static int native_icon;               /* AES has WF_ICONIFY and the iconifier */
static GRECT icon_saved;              /* our own iconify: where the window was */

/* ------------------------------------------------------------ messages */
void set_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsprintf(msgline, fmt, ap);
    va_end(ap);
    msgline[sizeof(msgline) - 1] = 0;
    if (mainwin >= 0 && !iconified)
        inval(&L.msg);
}

void set_err(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsprintf(lasterr, fmt, ap);
    va_end(ap);
    lasterr[sizeof(lasterr) - 1] = 0;
    set_msg("%s", lasterr);
}

void sel_summary(void)
{
    int i, f = 0, d = 0, sf = 0, sd = 0;
    long bytes = 0;
    LISTER *l = &lst[src];
    char sz[16];

    for (i = 0; i < l->n; i++) {
        ENTRY *e = &l->ent[i];
        if (ISDIR(e)) { d++; if (e->sel) sd++; }
        else          { f++; if (e->sel) sf++; }
        if (e->sel && e->size > 0) bytes += e->size;
    }
    if (editmode)
        set_msg("Click a button to edit it - Esc or right-click to finish");
    else if (helpmode)
        set_msg("Help: click a button to see what it does");
    else if (sf || sd) {
        fmt_size(bytes, sz);
        set_msg("%d of %d files, %d of %d dirs selected (%s)", sf, f, sd, d, sz);
    } else if (!l->ok)
        set_msg("Can't read %s", l->path);
    else
        set_msg("%d files, %d dirs", f, d);
}

void busy(int on)
{
    graf_mouse(on ? BUSYBEE : ARROW, NULL);
}

/* Poll the keyboard without blocking; returns 1 if Esc was hit. */
int esc_pressed(void)
{
    short m[8], d, k, n;
    int ev = evnt_multi(MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0,
                        0, 0, 0, 0, 0, m, 0L, &d, &d, &d, &d, &k, &n);
    return (ev & MU_KEYBD) && ((k & 0xff) == 27);
}

/* ------------------------------------------------------------ path editing */
static void path_begin(int i)
{
    pathedit = i;
    strcpy(pathbuf, lst[i].path);
    pathcur = strlen(pathbuf);
    inval(&L.path[i]);
}

static void path_end(int commit)
{
    int i = pathedit;
    if (i < 0) return;
    pathedit = -1;
    if (commit && pathbuf[0])
        go_path(i, pathbuf, 1);
    inval(&L.path[i]);
}

static void path_key(int key)
{
    int c = key & 0xff, scan = (key >> 8) & 0xff, n = strlen(pathbuf);
    if (c == 13 || c == 10) { path_end(1); return; }
    if (c == 27) { path_end(0); return; }
    if (c == 8) {
        if (pathcur > 0) { memmove(pathbuf + pathcur - 1, pathbuf + pathcur, n - pathcur + 1); pathcur--; }
    } else if (c == 127) {
        if (pathcur < n) memmove(pathbuf + pathcur, pathbuf + pathcur + 1, n - pathcur);
    } else if (scan == 0x4b && !c) {
        if (pathcur > 0) pathcur--;
    } else if (scan == 0x4d && !c) {
        if (pathcur < n) pathcur++;
    } else if (c >= 32 && n < PATHLEN - 2) {
        memmove(pathbuf + pathcur + 1, pathbuf + pathcur, n - pathcur + 1);
        pathbuf[pathcur++] = c;
    }
    inval(&L.path[pathedit]);
}

int path_cursor(void) { return pathcur; }

/* ------------------------------------------------------------ scrolling */
static void wait_tick(int ms)
{
    evnt_timer((unsigned long)ms);
}

static int mouse_down(short *mx, short *my)
{
    short b, k;
    graf_mkstate(mx, my, &b, &k);
    return b & 3;
}

static void scroll_repeat(int i, int vert, int d)
{
    short mx, my;
    int first = 1;
    wind_update(BEG_MCTRL);
    do {
        if (vert) scroll_to(i, lst[i].top + d);
        else      hscroll_to(i, lst[i].hoff + d);
        wait_tick(first ? 300 : 40);
        first = 0;
    } while (mouse_down(&mx, &my));
    wind_update(END_MCTRL);
}

static void drag_vknob(int i, int my0)
{
    GRECT k, t = L.vtr[i];
    short mx, my;
    int range = lst[i].n - L.nlines, oldtop = lst[i].top, last = -1;
    vknob(i, &k);
    if (range <= 0 || t.g_h <= k.g_h) return;
    wind_update(BEG_MCTRL);
    graf_mouse(FLAT_HAND, NULL);
    while (mouse_down(&mx, &my)) {
        long pos = (long)(my - my0) * range / (t.g_h - k.g_h);
        int nt = oldtop + (int)pos;
        if (nt != last) { scroll_to(i, nt); last = nt; }
        wait_tick(20);
    }
    graf_mouse(ARROW, NULL);
    wind_update(END_MCTRL);
}

static void drag_hknob(int i, int mx0)
{
    GRECT k, t = L.htr[i];
    short mx, my;
    int range = line_len(i) - L.cols[i], old = lst[i].hoff, last = -1;
    hknob(i, &k);
    if (range <= 0 || t.g_w <= k.g_w) return;
    wind_update(BEG_MCTRL);
    graf_mouse(FLAT_HAND, NULL);
    while (mouse_down(&mx, &my)) {
        long pos = (long)(mx - mx0) * range / (t.g_w - k.g_w);
        int nh = old + (int)pos;
        if (nh != last) { hscroll_to(i, nh); last = nh; }
        wait_tick(20);
    }
    graf_mouse(ARROW, NULL);
    wind_update(END_MCTRL);
}

/* Track a press on a gadget; returns 1 if released over it. */
static int track(const GRECT *r)
{
    short mx, my;
    int in = 1, was = 1;
    draw_pressed(r, 1);
    wind_update(BEG_MCTRL);
    while (mouse_down(&mx, &my)) {
        in = in_rect(mx, my, r);
        if (in != was) { draw_pressed(r, in); was = in; }
        wait_tick(20);
    }
    wind_update(END_MCTRL);
    if (was) draw_pressed(r, 0);
    return in;
}

static void set_source(int i)
{
    if (src != i) {
        src = i;
        inval(&L.title[0]);
        inval(&L.title[1]);
    }
}

/* ------------------------------------------------------------ buttons */
static void describe_func(char *out, const char *which, const FUNC *f)
{
    static const char *tn[] = { "none", "internal", "program", "GEM app", "shell" };
    if (f->type == T_NONE) sprintf(out, "%s: (nothing)", which);
    else sprintf(out, "%s: %s %.40s", which, tn[f->type], f->cmd);
}

static void help_button(const BUTTON *b)
{
    char a[300], l[80], r[80];
    describe_func(l, "Left", &b->lmb);
    describe_func(r, "Right", &b->rmb);
    /* form_alert lines are max ~30 chars and must not contain | or ] */
    {
        char *p;
        for (p = l; *p; p++) if (*p == '|' || *p == ']' || *p == '[') *p = ' ';
        for (p = r; *p; p++) if (*p == '|' || *p == ']' || *p == '[') *p = ' ';
    }
    l[30] = r[30] = 0;
    sprintf(a, "[1][Button: %.20s|%s|%s][ OK ]", b->label[0] ? b->label : "(empty)", l, r);
    form_alert(1, a);
}

static void click_button(int r, int c, int rmb)
{
    BUTTON *b = &btn[r][c];
    if (!track(&L.btn[r][c])) return;
    if (editmode) { dlg_button(r, c); return; }
    if (helpmode) { helpmode = 0; help_button(b); sel_summary(); return; }
    if (rmb && b->rmb.type != T_NONE) run_func(&b->rmb, 1);
    else if (!rmb) run_func(&b->lmb, 0);
}

static void click_drive(int r, int rmb)
{
    if (!track(&L.drv[r])) return;
    if (editmode) { dlg_drive(r); return; }
    if (!drv[r].path[0]) return;
    go_path(rmb ? DST : src, drv[r].path, 1);
}

void toggle_edit(void)
{
    editmode = !editmode;
    helpmode = 0;
    sel_summary();
    inval(&L.sbtn[3]);
}

void request_quit(void)
{
    if (jobs_running() &&
        form_alert(2, "[2][Programs started from ST-Opus|are still running.|Quit anyway?][Quit|Cancel]") != 1)
        return;
    if (cfg_dirty) {
        int a = form_alert(1, "[2][The configuration has|been changed.|Save it before quitting?][Save|Discard|Cancel]");
        if (a == 3) return;
        if (a == 1) { char f[PATHLEN]; cfg_path(f); cfg_save(f); }
    }
    quitting = 1;
}

/* ------------------------------------------------------------ iconify */
static void get_work(void)
{
    wind_get(mainwin, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
}

/* ------------------------------------------------------------ telling the desktop */
static unsigned long desk_drives;        /* drives changed since the last flush */

/* A file command changed something in this folder: remember its drive. */
void desk_changed(const char *path)
{
    int c = toupper((unsigned char)path[0]);
    if (c >= 'A' && c <= 'Z' && path[1] == ':') desk_drives |= 1UL << (c - 'A');
}

/* The desktop's application id, or -1: the shell from appl_search() if the
 * AES has it, else application 0 on a multitasking AES.  Never ourselves. */
static short desk_apid(void)
{
    short o1 = 0, o2 = 0, o3 = 0, o4 = 0, type, id;
    char name[10];
    if (_AESversion < 0x0400 && appl_find("?AGI") < 0) return -1;     /* plain TOS */
    if (appl_getinfo(4, &o1, &o2, &o3, &o4) && o3)
    {
        short mode = APP_FIRST;
        while (appl_search(mode, name, &type, &id))
        {
            if ((type & APP_SHELL) && id != gl_apid) return id;
            mode = APP_NEXT;
        }
        return -1;
    }
    return gl_apid ? 0 : -1;
}

/* Sends SH_WDRAW for each changed drive (word 3: 0 is A:), so the desktop
 * redraws its windows on them.  Called once per pass of the event loop. */
static void desk_flush(void)
{
    short m[8], id;
    int d;
    if (!desk_drives) return;
    id = desk_apid();
    for (d = 0; d < 26 && id >= 0; d++)
        if (desk_drives & (1UL << d))
        {
            m[0] = SH_WDRAW; m[1] = gl_apid; m[2] = 0; m[3] = d;
            m[4] = m[5] = m[6] = m[7] = 0;
            appl_write(id, 16, m);
        }
    desk_drives = 0;
}

/* Does the AES iconify windows itself? (AES 4.1, or appl_getinfo says so:
 * WF_ICONIFY in the wind_set modes and an iconifier gadget.) */
int aes_can_iconify(void)
{
    short o1 = 0, o2 = 0, o3 = 0, o4 = 0;
    if (_AESversion >= 0x0410) return 1;
    if (_AESversion < 0x0400 && appl_find("?AGI") < 0) return 0;
    if (!appl_getinfo(11, &o1, &o2, &o3, &o4)) return 0;
    return (o1 & 0x80) && (o3 & 1);
}

/* Without AES help, ST-Opus shrinks its window to a small "Opus" box at
 * the bottom left of the desk; a click (or the fuller) brings it back. */
void iconify(void)
{
    short w, h, d;
    if (iconified) return;
    if (native_icon) {
        short m[8];
        m[0] = WM_ICONIFY; m[1] = gl_apid; m[2] = 0; m[3] = mainwin;
        m[4] = -1; m[5] = -1; m[6] = 72; m[7] = 72;
        appl_write(gl_apid, 16, m);
        return;
    }
    if (pathedit >= 0) path_end(0);
    wind_get(mainwin, WF_CURRXYWH, &icon_saved.g_x, &icon_saved.g_y, &icon_saved.g_w, &icon_saved.g_h);
    wind_calc(WC_BORDER, NAME | CLOSER | FULLER | MOVER, 0, 0, 9 * gl_wchar, 2 * gl_hchar + 8, &d, &d, &w, &h);
    iconified = 1;
    pal_off();
    wind_set_str(mainwin, WF_NAME, "Opus");
    wind_set(mainwin, WF_CURRXYWH, desk.g_x, desk.g_y + desk.g_h - h, w, h);
    get_work();
    inval_all();
}

void uniconify(void)
{
    if (!iconified) return;
    if (native_icon) return;               /* the AES sends WM_UNICONIFY */
    iconified = 0;
    wind_set_str(mainwin, WF_NAME, " ST-Opus ");
    wind_set(mainwin, WF_CURRXYWH, icon_saved.g_x, icon_saved.g_y, icon_saved.g_w, icon_saved.g_h);
    get_work(); calc_layout(); inval_all();
    pal_check();
}

static void status_button(int k, int rmb)
{
    char buf[LABLEN];
    if (!track(&L.sbtn[k])) return;
    switch (k) {
    case 0: helpmode = !helpmode; editmode = 0; sel_summary(); break;
    case 1: {
        char a[200];
        sprintf(a, "[1][Last error:|%.30s|%.30s][ OK ]", lasterr, strlen(lasterr) > 30 ? lasterr + 30 : "");
        form_alert(1, a);
        break; }
    case 2:
        if (rmb || !prefs.filter[0]) {
            strcpy(buf, prefs.filter[0] ? prefs.filter : "*.*");
            if (!dlg_prompt("File filter", "Show files matching:", buf, LABLEN - 1)) break;
            strcpy(prefs.filter, buf);
            prefs.filteron = buf[0] != 0;
        } else
            prefs.filteron = !prefs.filteron;
        cfg_dirty = 1;
        read_dir(0); read_dir(1);
        inval_all();
        set_msg(prefs.filteron ? "Filter on: %s" : "Filter off", prefs.filter);
        break;
    case 3: toggle_edit(); break;
    case 4: iconify(); break;
    case 5: request_quit(); break;
    }
}

/* ------------------------------------------------------------ mouse */
static void handle_click(int mx, int my, int mb, int clicks)
{
    int i, r, c, rmb = (mb & 2) != 0;

    if (wind_find(mx, my) != mainwin)
        return;
    if (iconified) {
        if (!native_icon) uniconify();
        return;
    }

    if (pathedit >= 0 && !in_rect(mx, my, &L.ptxt[pathedit]))
        path_end(1);

    if (editmode && rmb) { toggle_edit(); return; }

    for (i = 0; i < 2; i++) {
        if (in_rect(mx, my, &L.list[i])) {
            set_source(i);
            if (editmode) { toggle_edit(); return; }
            click_list(i, mx, my, mb, clicks);
            return;
        }
        if (in_rect(mx, my, &L.title[i])) {
            set_source(i);
            if (clicks > 1) { read_dir(i); inval_lister(i); sel_summary(); }
            return;
        }
        if (in_rect(mx, my, &L.up[i])) { scroll_repeat(i, 1, -1); return; }
        if (in_rect(mx, my, &L.dn[i])) { scroll_repeat(i, 1, 1); return; }
        if (in_rect(mx, my, &L.vtr[i])) {
            GRECT k;
            vknob(i, &k);
            if (in_rect(mx, my, &k)) drag_vknob(i, my);
            else scroll_repeat(i, 1, my < k.g_y ? -(L.nlines - 1) : L.nlines - 1);
            return;
        }
        if (in_rect(mx, my, &L.hl[i])) { scroll_repeat(i, 0, -1); return; }
        if (in_rect(mx, my, &L.hr[i])) { scroll_repeat(i, 0, 1); return; }
        if (in_rect(mx, my, &L.htr[i])) {
            GRECT k;
            hknob(i, &k);
            if (in_rect(mx, my, &k)) drag_hknob(i, mx);
            else scroll_repeat(i, 0, mx < k.g_x ? -(L.cols[i] / 2) : L.cols[i] / 2);
            return;
        }
        if (in_rect(mx, my, &L.ptxt[i])) {
            set_source(i);
            if (pathedit != i) path_begin(i);
            return;
        }
        if (in_rect(mx, my, &L.pl[i])) { if (track(&L.pl[i])) hist_move(i, -1); return; }
        if (in_rect(mx, my, &L.pr[i])) { if (track(&L.pr[i])) hist_move(i, 1); return; }
    }

    if (in_rect(mx, my, &L.cB)) {
        if (track(&L.cB) && nrecent) {
            const char *items[RECENTMAX];
            int k, sel;
            for (k = 0; k < nrecent; k++) items[k] = recent[k];
            sel = dlg_pick("Directory buffers", items, nrecent);
            if (sel >= 0) go_path(src, recent[sel], 1);
        }
        return;
    }
    if (in_rect(mx, my, &L.cR)) { if (track(&L.cR)) do_internal("Reselect", 0); return; }
    if (in_rect(mx, my, &L.cS)) { if (track(&L.cS)) do_internal("Select", 0); return; }
    if (in_rect(mx, my, &L.cA)) { if (track(&L.cA)) do_internal("Execute", 0); return; }

    for (r = 0; r < BROWS; r++) {
        if (in_rect(mx, my, &L.drv[r])) { click_drive(r, rmb); return; }
        for (c = 0; c < BCOLS; c++)
            if (in_rect(mx, my, &L.btn[r][c])) { click_button(r, c, rmb); return; }
    }
    for (i = 0; i < 6; i++)
        if (in_rect(mx, my, &L.sbtn[i])) { status_button(i, rmb); return; }

    if (editmode) toggle_edit();
}

/* ------------------------------------------------------------ keyboard */
static int top_window(void)
{
    short t, d;
    wind_get(0, WF_TOP, &t, &d, &d, &d);
    return t;
}

/* Load our palette only while one of our windows is on top (MultiTOS friendly). */
void pal_check(void)
{
    int t = top_window();
    if (!iconified && (t == mainwin || tw_find(t) >= 0)) pal_on();
    else pal_off();
}

static void handle_key(int key, int ks)
{
    int c = key & 0xff, scan = (key >> 8) & 0xff, t;
    int topw = top_window();

    if ((t = tw_find(topw)) >= 0) {
        if ((ks & K_CTRL) && (c == 'w' - 96 || c == 'u' - 96)) { tw_close(t); return; }
        tw_key(t, key);
        return;
    }
    if (pathedit >= 0) { path_key(key); return; }

    if (ks & K_CTRL) {
        switch (c + 96) {
        case 'q': request_quit(); return;
        case 'r': read_dir(src); inval_lister(src); sel_summary(); return;
        case 'e': toggle_edit(); return;
        case 'o': dlg_output(); return;
        case 'p': dlg_options(); return;
        case 'a': select_all(src, 1); return;
        case 'n': select_all(src, 0); return;
        case 'x': do_internal("Execute", 0); return;
        case 's': { char f[PATHLEN]; cfg_path(f); if (cfg_save(f)) { cfg_dirty = 0; set_msg("Configuration saved"); } } return;
        }
    }
    switch (scan) {
    case 0x48: scroll_to(src, lst[src].top - ((ks & 3) ? L.nlines - 1 : 1)); return;   /* up    */
    case 0x50: scroll_to(src, lst[src].top + ((ks & 3) ? L.nlines - 1 : 1)); return;   /* down  */
    case 0x4b: hscroll_to(src, lst[src].hoff - 1); return;
    case 0x4d: hscroll_to(src, lst[src].hoff + 1); return;
    case 0x47: scroll_to(src, (ks & 3) ? 30000 : 0); return;                          /* Clr/Home */
    case 0x61: select_all(src, 0); return;                                            /* Undo  */
    case 0x62: helpmode = !helpmode; sel_summary(); return;                           /* Help  */
    }
    switch (c) {
    case 9:  set_source(DST); sel_summary(); return;                                   /* Tab   */
    case 27:
        if (editmode || helpmode) { editmode = helpmode = 0; sel_summary(); }
        else { read_dir(src); inval_lister(src); sel_summary(); }
        return;
    case 8:  go_parent(src); return;                                                   /* Backspace */
    case '\\': go_root(src); return;
    }
}

/* ------------------------------------------------------------ menu */
static void handle_menu(int title, int obj)
{
    char f[PATHLEN];
    switch (menu_item_id(obj)) {
    case MI_ABOUT:   dlg_about(); break;
    case MI_RESCAN:  read_dir(0); read_dir(1); inval_all(); sel_summary(); break;
    case MI_SWAP:    do_internal("Swap", 0); break;
    case MI_EXEC:    do_internal("Execute", 0); break;
    case MI_ICONIFY: iconify(); break;
    case MI_QUIT:    request_quit(); break;
    case MI_EDIT:    toggle_edit(); break;
    case MI_OUTPUT:  dlg_output(); break;
    case MI_OPTIONS: dlg_options(); break;
    case MI_LOAD:
        cfg_path(f);
        if (cfg_load(f)) { cfg_dirty = 0; calc_layout(); inval_all(); set_msg("Configuration loaded"); }
        else set_err("Can't load %s", f);
        break;
    case MI_SAVE:
        cfg_path(f);
        if (cfg_save(f)) { cfg_dirty = 0; set_msg("Configuration saved to %s", f); }
        else set_err("Can't write %s", f);
        break;
    }
    menu_tnormal(menu, title, 1);
}

/* ------------------------------------------------------------ window messages */
static void handle_msg(short *m)
{
    int t;
    if (port_message(m)) return;              /* a STREX command or REXXD */
    if (m[0] == MN_SELECTED) { handle_menu(m[3], m[4]); return; }
    if (m[0] == AP_TERM)                      /* shutdown or resolution change */
    {
        if (cfg_dirty &&
            form_alert(1, "[2][ST-Opus is being closed.|The configuration has|been changed: save it?][Save|Discard]") == 1)
        {
            char f[PATHLEN];
            cfg_path(f);
            cfg_save(f);
        }
        quitting = 1;
        return;
    }

    if (m[3] != mainwin) {
        if ((t = tw_find(m[3])) >= 0) tw_message(t, m);
        return;
    }
    switch (m[0]) {
    case WM_REDRAW: {
        GRECT r;
        r.g_x = m[4]; r.g_y = m[5]; r.g_w = m[6]; r.g_h = m[7];
        redraw_main(&r);
        break; }
    case WM_TOPPED:
        wind_set(mainwin, WF_TOP, 0, 0, 0, 0);
        pal_check();
        break;
    case WM_ONTOP:
    case WM_UNTOPPED: pal_check(); break;
    case WM_BOTTOMED: wind_set(mainwin, WF_BOTTOM, 0, 0, 0, 0); pal_check(); break;
    case WM_CLOSED:   request_quit(); break;
    case WM_FULLED: {
        GRECT c;
        if (iconified) { uniconify(); break; }
        wind_get(mainwin, WF_CURRXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
        if (c.g_w == desk.g_w && c.g_h == desk.g_h && prevsize.g_w)
            c = prevsize;
        else { prevsize = c; c = desk; }
        wind_set(mainwin, WF_CURRXYWH, c.g_x, c.g_y, c.g_w, c.g_h);
        get_work(); calc_layout(); inval_all();
        break; }
    case WM_SIZED:
    case WM_MOVED: {
        int w = m[6] < 320 ? 320 : m[6], h = m[7] < 160 ? 160 : m[7];
        if (iconified) {                       /* our own icon: just move it */
            short cw, ch, d;
            wind_get(mainwin, WF_CURRXYWH, &d, &d, &cw, &ch);
            wind_set(mainwin, WF_CURRXYWH, m[4], m[5], cw, ch);
            get_work();
            break;
        }
        w = m[6] < 320 ? 320 : m[6]; h = m[7] < 160 ? 160 : m[7];
        wind_set(mainwin, WF_CURRXYWH, m[4], m[5], w, h);
        get_work(); calc_layout();
        if (m[0] == WM_SIZED) inval_all();
        break; }
    case WM_ICONIFY:
    case WM_ALLICONIFY:
        wind_set(mainwin, WF_ICONIFY, m[4], m[5], m[6], m[7]);
        iconified = 1;
        get_work();
        pal_off();
        break;
    case WM_UNICONIFY:
        wind_set(mainwin, WF_UNICONIFY, m[4], m[5], m[6], m[7]);
        iconified = 0;
        get_work(); calc_layout(); inval_all();
        pal_check();
        break;
    }
}

/* ------------------------------------------------------------ clock */
/* The status line shows the time to the minute and free memory; it is
 * looked at every 10 seconds and redrawn only when what it says changed. */
static void tick(void)
{
    long now = time(NULL);
    pal_check();                      /* catches accessories and other apps topping */
    if (iconified || (now >= lastcheck && now - lastcheck < 10)) return;
    lastcheck = now;
    if (status_changed()) inval_status();
}

/* ------------------------------------------------------------ main */
int main(void)
{
    short m[8], mx, my, mb, ks, key, clicks;
    long cv;
    char cfg[PATHLEN];
    int kind;

    if (appl_init() < 0)
        return 1;
    multitask = _AESnumapps != 1;
    /* Tell the AES that ST-Opus takes long file names (0x0100) and quits
     * cleanly on AP_TERM (0x0001).  Only on AES 4: older ones would try to
     * start a nonsense program when ST-Opus quits. */
    if (_AESversion >= 0x0400)
        shel_write(9, 0x0101, 0, NULL, NULL);
    have_mint = Getcookie(C_MiNT, &cv) == C_FOUND;
    if (multitask)
        menu_register(gl_apid, "  ST-Opus ");
    graf_mouse(ARROW, NULL);

    homedir[0] = 'A' + Dgetdrv();
    homedir[1] = ':';
    Dgetpath(homedir + 2, 0);
    fix_path(homedir);

    tw_init();
    gfx_init();
    cfg_defaults();
    cfg_path(cfg);
    cfg_load(cfg);
    cfg_dirty = 0;

    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    menu = build_menu();
    menu_bar(menu, 1);

    /* no SIZER: on AES 4.0 it adds a bar down the right; the fuller
     * switches between full screen and the last position instead */
    native_icon = aes_can_iconify();
    kind = NAME | CLOSER | FULLER | MOVER;
    if (native_icon) kind |= SMALLER;
    mainwin = wind_create(kind, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    if (mainwin < 0) {
        form_alert(1, "[3][ST-Opus: no window|available.][ OK ]");
        menu_bar(menu, 0);
        gfx_exit();
        appl_exit();
        return 1;
    }
    wind_set_str(mainwin, WF_NAME, " ST-Opus ");

    lister_init(0, prefs.start[0][0] ? prefs.start[0] : homedir);
    lister_init(1, prefs.start[1][0] ? prefs.start[1] : homedir);
    src = 0;

    wind_open(mainwin, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    get_work();
    calc_layout();
    pal_on();
    busy(1);
    read_dir(0);
    read_dir(1);
    busy(0);
    inval_all();
    sel_summary();
    port_open();                              /* STOPUS.1, where STREX works */

    while (!quitting) {
        unsigned long tmo = port_pending() ? 0 : jobs_running() ? 250 : 2000;
        int ev = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | MU_TIMER,
                            258, 3, 0,
                            0, 0, 0, 0, 0,
                            0, 0, 0, 0, 0,
                            m, tmo, &mx, &my, &mb, &ks, &key, &clicks);
        if (ev & MU_MESAG)  handle_msg(m);
        if (ev & MU_BUTTON) handle_click(mx, my, mb, clicks);
        if (ev & MU_KEYBD)  handle_key(key, ks);
        if (ev & MU_TIMER) { jobs_poll(); tick(); }
        port_idle();
        desk_flush();
        tw_refresh_all();
    }

    port_close();
    for (kind = 0; kind < MAXTW; kind++)
        tw_close(kind);
    wind_close(mainwin);
    wind_delete(mainwin);
    menu_bar(menu, 0);
    pal_off();
    gfx_exit();
    appl_exit();
    return 0;
}
