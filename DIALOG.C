/*
 * DIALOG.C - menu bar and dialogs, built at run time (no .RSC file needed).
 * Dialogs are classic modal form_do() boxes, which every AES supports.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"

/* ------------------------------------------------------------ object builder */
#define MAXOBJ  140
#define MAXTED  24
#define TLEN    (CMDLEN + 2)

static OBJECT ob[MAXOBJ];
static int nob;
static TEDINFO ted[MAXTED];
static int nted;
static char tpl[MAXTED][TLEN], val[MAXTED][TLEN];
static int rowh;
static GRECT dr;

/* AES character cell (not the box size, which is wider) */
#define CW gl_wchar
#define CH gl_hchar

static int scr_cols(void) { return (desk.g_x + desk.g_w) / CW; }
static int dlg_cols(void) { int c = scr_cols() - 2; return c > 78 ? 78 : c; }

static int d_add(int parent, int type, int flags, int state, long spec, int x, int y, int w, int h)
{
    OBJECT *o = &ob[nob];
    if (nob >= MAXOBJ - 1) return parent;
    memset(o, 0, sizeof(*o));
    o->ob_next = o->ob_head = o->ob_tail = -1;
    o->ob_type = type;
    o->ob_flags = flags;
    o->ob_state = state;
    o->ob_spec.index = spec;
    o->ob_x = x; o->ob_y = y; o->ob_width = w; o->ob_height = h;
    if (parent >= 0) {
        if (ob[parent].ob_head < 0) ob[parent].ob_head = nob;
        else ob[ob[parent].ob_tail].ob_next = nob;
        ob[parent].ob_tail = nob;
        o->ob_next = parent;
    }
    return nob++;
}

static int d_new(int wchars, int nrows)
{
    nob = nted = 0;
    rowh = CH + (CH >= 16 ? 6 : 3);
    return d_add(-1, G_BOX, 0, OS_OUTLINED, 0x00021100L, 0, 0, wchars * CW, nrows * rowh + CH / 2);
}

static int Y(int row) { return CH / 2 + row * rowh; }

static int d_str(int p, int col, int row, const char *s)
{
    return d_add(p, G_STRING, 0, 0, (long)s, col * CW, Y(row), strlen(s) * CW, CH);
}

static int d_btn(int p, int col, int row, int w, const char *s, int flags)
{
    return d_add(p, G_BUTTON, OF_SELECTABLE | OF_EXIT | flags, 0, (long)s, col * CW, Y(row), w * CW, CH);
}

static int d_tog(int p, int col, int row, int w, const char *s, int on)
{
    return d_add(p, G_BUTTON, OF_SELECTABLE, on ? OS_SELECTED : 0, (long)s, col * CW, Y(row), w * CW, CH);
}

static int d_radio(int box, int col, int w, const char *s, int on)
{
    return d_add(box, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, on ? OS_SELECTED : 0, (long)s, col * CW, 0, w * CW, CH);
}

static int d_group(int p, int col, int row, int w)
{
    return d_add(p, G_IBOX, 0, 0, 0L, col * CW, Y(row), w * CW, CH);
}

static int d_edit(int p, int col, int row, int len, char *buf)
{
    TEDINFO *t = &ted[nted];
    if (nted >= MAXTED) return p;
    if (len > TLEN - 2) len = TLEN - 2;
    memset(tpl[nted], '_', len); tpl[nted][len] = 0;
    memset(val[nted], 'X', len); val[nted][len] = 0;
    buf[len] = 0;
    memset(t, 0, sizeof(*t));
    t->te_ptext = buf;
    t->te_ptmplt = tpl[nted];
    t->te_pvalid = val[nted];
    t->te_font = IBM;
    t->te_just = TE_LEFT;
    t->te_color = 0x1180;
    t->te_thickness = -1;
    t->te_txtlen = len + 1;
    t->te_tmplen = len + 1;
    nted++;
    return d_add(p, G_FBOXTEXT, OF_EDITABLE, 0, (long)t, col * CW, Y(row), len * CW, CH);
}

static void d_finish(void)
{
    ob[nob - 1].ob_flags |= OF_LASTOB;
}

static int sel(int o) { return (ob[o].ob_state & OS_SELECTED) != 0; }

static void d_open(void)
{
    form_center(ob, &dr.g_x, &dr.g_y, &dr.g_w, &dr.g_h);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, dr.g_x, dr.g_y, dr.g_w, dr.g_h);
    objc_draw(ob, 0, 8, dr.g_x, dr.g_y, dr.g_w, dr.g_h);
}

static int d_run(int edit)
{
    int r = form_do(ob, edit) & 0x7fff;
    ob[r].ob_state &= ~OS_SELECTED;
    return r;
}

static void d_redraw(int o)
{
    objc_draw(ob, o, 8, dr.g_x, dr.g_y, dr.g_w, dr.g_h);
}

static void d_close(void)
{
    form_dial(FMD_FINISH, 0, 0, 0, 0, dr.g_x, dr.g_y, dr.g_w, dr.g_h);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
}

static int first_edit(void)
{
    int k;
    for (k = 0; k < nob; k++) if (ob[k].ob_flags & OF_EDITABLE) return k;
    return 0;
}

static void trim(char *s)
{
    int n = strlen(s);
    while (n && s[n - 1] == ' ') s[--n] = 0;
}

/* ------------------------------------------------------------ prompt */
int dlg_prompt(const char *title, const char *label, char *buf, int maxlen)
{
    static char edit[TLEN], t1[80], t2[80];
    int W = dlg_cols(), flen = maxlen, root, ok, r;    /* up to 78 wide: long names */
    if (flen > W - 4) flen = W - 4;
    if (flen < 1) flen = 1;
    strncpy(t1, title, 60); t1[60] = 0;
    strncpy(t2, label, W - 4); t2[W - 4] = 0;
    strncpy(edit, buf, flen); edit[flen] = 0;
    root = d_new(W, 5);
    d_str(root, 2, 0, t1);
    d_str(root, 2, 1, t2);
    d_edit(root, 2, 2, flen, edit);
    d_btn(root, W - 22, 4, 8, "Cancel", 0);
    ok = d_btn(root, W - 12, 4, 8, "OK", OF_DEFAULT);
    d_finish();
    d_open();
    r = d_run(first_edit());
    d_close();
    if (r != ok) return 0;
    trim(edit);
    strcpy(buf, edit);
    return 1;
}

/* ------------------------------------------------------------ picker */
int dlg_pick(const char *title, const char **items, int n)
{
    static char lab[60][36];
    int W = dlg_cols(), iw = 4, cols, rows, k, root, cancel, first, r;
    if (n > 60) n = 60;
    for (k = 0; k < n; k++) { int l = strlen(items[k]); if (l > iw) iw = l; }
    if (iw > W - 6) iw = W - 6;
    if (iw > 34) iw = 34;
    cols = (W - 2) / (iw + 2);
    if (cols > 4) cols = 4;
    if (cols < 1) cols = 1;
    rows = (n + cols - 1) / cols;
    W = cols * (iw + 2) + 2;
    if (W < 24) W = 24;
    root = d_new(W, rows + 3);
    d_str(root, 2, 0, title);
    first = nob;
    for (k = 0; k < n; k++) {
        int l = strlen(items[k]);
        if (l > iw) sprintf(lab[k], "..%s", items[k] + l - iw + 2);
        else strcpy(lab[k], items[k]);
        d_btn(root, 2 + (k % cols) * (iw + 2), 1 + k / cols, iw, lab[k], 0);
    }
    cancel = d_btn(root, W - 10, rows + 2, 8, "Cancel", OF_DEFAULT);
    d_finish();
    d_open();
    r = d_run(0);
    d_close();
    if (r == cancel || r < first || r >= first + n) return -1;
    return r - first;
}

/* ------------------------------------------------------------ button editor */
static const char *type_lab[NTYPES] = { "None", "Internal", "Program", "GEM app", "Shell" };
static const char *out_lab[NOUTS]   = { "Default", "None", "Window", "File", "Console" };
static const char *flag_lab[5]      = { "Each file", "Rescan src", "Rescan dst", "CD source", "Wait key" };
static const unsigned char flag_bit[5] = { F_EACH, F_RESCANS, F_RESCAND, F_CDSRC, F_WAIT };

typedef struct { int types, ty[NTYPES], cmd, pick, outs, ou[NOUTS], fl[5]; } FUNCOBJ;

static void func_section(int root, int row, int flen, const FUNC *f, char *cmdbuf, FUNCOBJ *fo, const char *head)
{
    int k, g;
    d_str(root, 1, row, head);
    d_str(root, 2, row + 1, "Type:");
    g = d_group(root, 11, row + 1, NTYPES * 10);
    for (k = 0; k < NTYPES; k++) fo->ty[k] = d_radio(g, k * 10, 9, type_lab[k], f->type == k);
    fo->types = g;
    d_str(root, 2, row + 2, "Command:");
    strcpy(cmdbuf, f->cmd);
    fo->cmd = d_edit(root, 11, row + 2, flen, cmdbuf);
    fo->pick = d_btn(root, 11 + flen + 1, row + 2, 6, "Pick", 0);
    d_str(root, 2, row + 3, "Output:");
    g = d_group(root, 11, row + 3, NOUTS * 10);
    for (k = 0; k < NOUTS; k++) fo->ou[k] = d_radio(g, k * 10, 9, out_lab[k], f->out == k);
    fo->outs = g;
    for (k = 0; k < 5; k++) fo->fl[k] = d_tog(root, 11 + k * 12, row + 4, 11, flag_lab[k], f->flags & flag_bit[k]);
}

static void func_read(FUNC *f, const FUNCOBJ *fo, const char *cmdbuf)
{
    int k;
    for (k = 0; k < NTYPES; k++) if (sel(fo->ty[k])) f->type = k;
    for (k = 0; k < NOUTS; k++) if (sel(fo->ou[k])) f->out = k;
    f->flags = 0;
    for (k = 0; k < 5; k++) if (sel(fo->fl[k])) f->flags |= flag_bit[k];
    strncpy(f->cmd, cmdbuf, CMDLEN - 1);
    f->cmd[CMDLEN - 1] = 0;
    trim(f->cmd);
    if (f->type == T_INTERNAL && !is_internal(f->cmd)) f->type = f->cmd[0] ? T_PROGRAM : T_NONE;
}

/* closes the editor, shows the internal command list; returns the choice or -1 */
static int pick_internal(void)
{
    int n;
    for (n = 0; internal_names[n]; n++) ;
    d_close();
    return dlg_pick("Internal commands", internal_names, n);
}

void dlg_button(int r, int c)
{
    static char label[LABLEN + 2], lcmd[TLEN], rcmd[TLEN], fgl[16], bgl[16], pos[40];
    BUTTON *b = &btn[r][c];
    BUTTON nb = *b;
    FUNCOBJ lf, rf;
    int W = dlg_cols(), flen, root, ofg, obg, ok, cancel, clear, res, done = 0, lab;

    if (W < 74) {
        form_alert(1, "[1][The button editor needs a|640 pixel wide screen.|In low resolution edit|STOPUS.INF instead.][ OK ]");
        return;
    }
    flen = W - 20;
    if (flen > CMDLEN - 1) flen = CMDLEN - 1;

    for (;;) {
        root = d_new(W, 16);
        sprintf(pos, "Edit button  (row %d, column %d)", r + 1, c + 1);
        d_str(root, 2, 0, pos);
        d_str(root, 2, 1, "Label:");
        strcpy(label, nb.label);
        lab = d_edit(root, 11, 1, LABLEN - 1, label);
        d_str(root, 31, 1, "Text:");
        sprintf(fgl, "%s", colname(nb.fg));
        ofg = d_btn(root, 37, 1, 9, fgl, 0);
        d_str(root, 48, 1, "Back:");
        sprintf(bgl, "%s", colname(nb.bg));
        obg = d_btn(root, 54, 1, 9, bgl, 0);
        func_section(root, 2, flen, &nb.lmb, lcmd, &lf, "Left mouse button:");
        func_section(root, 7, flen, &nb.rmb, rcmd, &rf, "Right mouse button (shown with a dog-ear):");
        d_str(root, 2, 13, "Codes: {f} file  {F} all files  {o} name  {O} all names");
        d_str(root, 2, 14, "       {s} source dir  {d} destination dir  {r} ask");
        clear = d_btn(root, 2, 15, 8, "Clear", 0);
        cancel = d_btn(root, W - 22, 15, 8, "Cancel", 0);
        ok = d_btn(root, W - 12, 15, 8, "OK", OF_DEFAULT);
        d_finish();
        d_open();
        for (;;) {
            res = d_run(lab);
            if (res == ofg || res == obg) {
                /* cycle the colour, keep the dialog up */
                if (res == ofg) { nb.fg = (nb.fg + 1) % NCOL; strcpy(fgl, colname(nb.fg)); }
                else            { nb.bg = (nb.bg + 1) % NCOL; strcpy(bgl, colname(nb.bg)); }
                d_redraw(res);
                continue;
            }
            break;
        }
        /* collect fields */
        strncpy(nb.label, label, LABLEN - 1);
        nb.label[LABLEN - 1] = 0;
        trim(nb.label);
        if (res == lf.pick || res == rf.pick) {
            FUNC *f = res == lf.pick ? &nb.lmb : &nb.rmb;
            int k;
            func_read(&nb.lmb, &lf, lcmd);
            func_read(&nb.rmb, &rf, rcmd);
            if ((k = pick_internal()) >= 0) {
                f->type = T_INTERNAL;
                strcpy(f->cmd, internal_names[k]);
            }
            continue;                         /* rebuild the dialog */
        }
        d_close();
        if (res == clear) {
            memset(&nb, 0, sizeof(nb));
            nb.fg = C_BLACK; nb.bg = C_GREY;
            continue;
        }
        if (res == ok) {
            func_read(&nb.lmb, &lf, lcmd);
            func_read(&nb.rmb, &rf, rcmd);
            *b = nb;
            cfg_dirty = 1;
            done = 1;
        }
        break;
    }
    (void)cancel;
    if (done) inval(&L.btn[r][c]);
}

/* ------------------------------------------------------------ drive buttons */
void dlg_drive(int r)
{
    static char label[8], path[TLEN], head[40];
    int W = dlg_cols(), flen, root, ok, clear, res;
    if (W > 64) W = 64;
    flen = W - 12;
    sprintf(head, "Drive button %d", r + 1);
    strcpy(label, drv[r].label);
    strncpy(path, drv[r].path, flen); path[flen] = 0;
    root = d_new(W, 5);
    d_str(root, 2, 0, head);
    d_str(root, 2, 1, "Label:");
    d_edit(root, 9, 1, 5, label);
    d_str(root, 2, 2, "Path:");
    d_edit(root, 9, 2, flen, path);
    clear = d_btn(root, 2, 4, 8, "Clear", 0);
    d_btn(root, W - 22, 4, 8, "Cancel", 0);
    ok = d_btn(root, W - 12, 4, 8, "OK", OF_DEFAULT);
    d_finish();
    d_open();
    res = d_run(first_edit());
    d_close();
    if (res == clear) { drv[r].label[0] = drv[r].path[0] = 0; }
    else if (res == ok) {
        trim(label); trim(path);
        strcpy(drv[r].label, label);
        strcpy(drv[r].path, path);
        if (path[0]) fix_path(drv[r].path);
    } else return;
    cfg_dirty = 1;
    inval(&L.drv[r]);
}

/* ------------------------------------------------------------ output settings */
void dlg_output(void)
{
    static char file[TLEN];
    static const char *lab[4] = { "None", "Window", "File", "Console" };
    int W = dlg_cols(), flen, root, g, k, rb[4], app, clr, ok, res;
    if (W > 66) W = 66;
    flen = W - 17;
    strncpy(file, prefs.outfile, flen); file[flen] = 0;
    root = d_new(W, 8);
    d_str(root, 2, 0, "Output settings");
    d_str(root, 2, 1, "Where program output goes when a button says \"Default\":");
    g = d_group(root, 4, 2, 44);
    for (k = 0; k < 4; k++) rb[k] = d_radio(g, k * 11, 10, lab[k], prefs.defout == k + O_NONE);
    d_str(root, 2, 3, "Output file:");
    d_edit(root, 15, 3, flen, file);
    app = d_tog(root, 4, 4, 30, "Append to the output file", prefs.append);
    clr = d_tog(root, 4, 5, 38, "Clear output window for each command", prefs.clearwin);
    d_str(root, 2, 6, "Programs run in the background under MiNT/MultiTOS.");
    d_btn(root, W - 22, 7, 8, "Cancel", 0);
    ok = d_btn(root, W - 12, 7, 8, "OK", OF_DEFAULT);
    d_finish();
    d_open();
    res = d_run(first_edit());
    d_close();
    if (res != ok) return;
    for (k = 0; k < 4; k++) if (sel(rb[k])) prefs.defout = k + O_NONE;
    trim(file);
    strcpy(prefs.outfile, file);
    prefs.append = sel(app);
    prefs.clearwin = sel(clr);
    cfg_dirty = 1;
}

/* ------------------------------------------------------------ options */
void dlg_options(void)
{
    static char shell[TLEN], s0[TLEN], s1[TLEN], filt[LABLEN + 2];
    int W = dlg_cols(), flen, root, hid, cd, co, xp, sf, fon, ok, res;
    int oldfont = prefs.smallfont, oldpal = prefs.exactpal;
    if (W > 66) W = 66;
    flen = W - 16;
    strncpy(shell, prefs.shell, flen); shell[flen] = 0;
    strncpy(s0, prefs.start[0], flen); s0[flen] = 0;
    strncpy(s1, prefs.start[1], flen); s1[flen] = 0;
    strcpy(filt, prefs.filter);
    root = d_new(W, 11);
    d_str(root, 2, 0, "Options");
    hid = d_tog(root, 4, 1, 28, "Show hidden/system files", prefs.hidden);
    cd  = d_tog(root, 4, 2, 18, "Confirm deletes", prefs.confdel);
    co  = d_tog(root, 24, 2, 20, "Confirm overwrites", prefs.confover);
    xp  = d_tog(root, 4, 3, 40, "Exact Opus palette in 16 colours", prefs.exactpal);
    sf  = d_tog(root, 4, 4, 40, "Small 8x8 font in high resolution", prefs.smallfont);
    d_str(root, 2, 5, "Shell:");
    d_edit(root, 15, 5, flen, shell);
    d_str(root, 2, 6, "Start left:");
    d_edit(root, 15, 6, flen, s0);
    d_str(root, 2, 7, "Start right:");
    d_edit(root, 15, 7, flen, s1);
    d_str(root, 2, 8, "Filter:");
    d_edit(root, 15, 8, LABLEN - 1, filt);
    fon = d_tog(root, 33, 8, 12, "Filter on", prefs.filteron);
    d_btn(root, W - 22, 10, 8, "Cancel", 0);
    ok = d_btn(root, W - 12, 10, 8, "OK", OF_DEFAULT);
    d_finish();
    d_open();
    res = d_run(first_edit());
    d_close();
    if (res != ok) return;
    prefs.hidden = sel(hid);
    prefs.confdel = sel(cd);
    prefs.confover = sel(co);
    prefs.exactpal = sel(xp);
    prefs.smallfont = sel(sf);
    prefs.filteron = sel(fon);
    trim(shell); trim(s0); trim(s1); trim(filt);
    strcpy(prefs.shell, shell);
    strcpy(prefs.start[0], s0);
    strcpy(prefs.start[1], s1);
    strcpy(prefs.filter, filt);
    if (!filt[0]) prefs.filteron = 0;
    cfg_dirty = 1;
    if (oldpal != prefs.exactpal) { if (prefs.exactpal) pal_on(); else pal_off(); }
    if (oldfont != prefs.smallfont) calc_layout();
    read_dir(0);
    read_dir(1);
    inval_all();
    sel_summary();
}

void dlg_about(void)
{
    char a[200];
    const char *p = port_name();
    sprintf(a, "[1][ST-Opus " VERSION "|A Directory Opus 4 style|file manager for GEM,|TOS and MultiTOS.|%s%s][ OK ]",
            *p ? "STREX port: " : "", *p ? p : "Francis C Bullen 2026");
    form_alert(1, a);
}

/* ------------------------------------------------------------ menu */
#define MAXMENU 40
static OBJECT mob[MAXMENU];
static int nmob;
static int item_id[MAXMENU];

static int m_add(int parent, int type, int flags, int state, long spec, int x, int y, int w, int h)
{
    OBJECT *o = &mob[nmob];
    memset(o, 0, sizeof(*o));
    o->ob_next = o->ob_head = o->ob_tail = -1;
    o->ob_type = type; o->ob_flags = flags; o->ob_state = state;
    o->ob_spec.index = spec;
    o->ob_x = x; o->ob_y = y; o->ob_width = w; o->ob_height = h;
    if (parent >= 0) {
        if (mob[parent].ob_head < 0) mob[parent].ob_head = nmob;
        else mob[mob[parent].ob_tail].ob_next = nmob;
        mob[parent].ob_tail = nmob;
        o->ob_next = parent;
    }
    item_id[nmob] = 0;
    return nmob++;
}

typedef struct { const char *text; int id; } MITEM;

static const MITEM m_desk[] = {
    { "  About ST-Opus...    ", MI_ABOUT }, { "----------------------", -1 },
    { "1", 0 }, { "2", 0 }, { "3", 0 }, { "4", 0 }, { "5", 0 }, { "6", 0 }, { NULL, 0 } };
static const MITEM m_file[] = {
    { "  Rescan both     ^R ", MI_RESCAN }, { "  Swap listers        ", MI_SWAP },
    { "  Execute...      ^X ", MI_EXEC }, { "  Iconify             ", MI_ICONIFY },
    { "---------------------", -1 },
    { "  Quit            ^Q ", MI_QUIT }, { NULL, 0 } };
static const MITEM m_prefs[] = {
    { "  Edit buttons...  ^E ", MI_EDIT }, { "  Output...        ^O ", MI_OUTPUT },
    { "  Options...       ^P ", MI_OPTIONS }, { "----------------------", -1 },
    { "  Load config         ", MI_LOAD }, { "  Save config     ^S  ", MI_SAVE }, { NULL, 0 } };

static void m_drop(int screen, int title_x, const MITEM *it)
{
    int n, k, w = 0, box, x, sw = desk.g_x + desk.g_w;
    for (n = 0; it[n].text; n++) { int l = strlen(it[n].text); if (l > w) w = l; }
    if (it == m_desk) w = 22;
    x = title_x;
    if (x + w * CW > sw) x = sw - w * CW - CW;
    box = m_add(screen, G_BOX, 0, 0, 0x00FF1100L, x, 0, w * CW, n * CH);
    for (k = 0; k < n; k++) {
        int o = m_add(box, G_STRING, 0, it[k].id < 0 ? OS_DISABLED : 0, (long)it[k].text, 0, k * CH, w * CW, CH);
        item_id[o] = it[k].id;
    }
}

OBJECT *build_menu(void)
{
    static const char *titles[3] = { " Desk ", " File ", " Prefs " };
    int sw = desk.g_x + desk.g_w, root, bar, act, screen, k, x = 0, tx[3];

    nmob = 0;
    root = m_add(-1, G_IBOX, 0, 0, 0L, 0, 0, sw, desk.g_y + desk.g_h);
    bar = m_add(root, G_BOX, 0, 0, 0x00001100L, 0, 0, sw, CH + 2);
    act = m_add(bar, G_IBOX, 0, 0, 0L, 2 * CW, 0, 0, CH + 3);
    for (k = 0; k < 3; k++) {                  /* objects 3, 4, 5 = MT_DESK, MT_FILE, MT_PREFS */
        int w = strlen(titles[k]) * CW;
        m_add(act, G_TITLE, 0, 0, (long)titles[k], x, 0, w, CH + 3);
        tx[k] = x + 2 * CW;
        x += w;
    }
    mob[act].ob_width = x;
    screen = m_add(root, G_IBOX, 0, 0, 0L, 0, CH + 3, sw, 19 * CH);
    m_drop(screen, tx[0], m_desk);
    m_drop(screen, tx[1], m_file);
    m_drop(screen, tx[2], m_prefs);
    mob[nmob - 1].ob_flags |= OF_LASTOB;
    return mob;
}

int menu_item_id(int obj)
{
    return (obj >= 0 && obj < nmob) ? item_id[obj] : 0;
}
