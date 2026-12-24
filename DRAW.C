/*
 * DRAW.C - VDI set-up, palette handling, layout and all main-window drawing.
 *
 * Everything is drawn through the window's AES rectangle list, inside
 * wind_update(BEG_UPDATE), so ST-Opus coexists with other applications
 * under MultiTOS / N.AES / XaAES / MagiC.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"
#include <time.h>

extern int path_cursor(void);

/* Directory Opus 4 default palette, VDI 0..1000 */
static const short opus_rgb[NCOL][3] = {
    { 667, 667, 667 },      /* grey     */
    {   0,   0,   0 },      /* black    */
    {1000,1000,1000 },      /* white    */
    {   0, 333, 733 },      /* blue     */
    { 867, 133,   0 },      /* red      */
    { 467,   0, 467 },      /* purple   */
    { 933, 667, 267 },      /* orange   */
    { 333, 333, 333 },      /* dk grey  */
};
static const char *cnames[NCOL] = {
    "Grey", "Black", "White", "Blue", "Red", "Purple", "Orange", "Dk grey"
};

static const short stdpen[NCOL] = { 8, 1, 0, 4, 2, 7, 6, 9 };      /* GEM standard pens */
static const short x16pen[NCOL] = { 10, 1, 0, 11, 12, 13, 14, 15 };
static const short x256pen[NCOL] = { 16, 1, 0, 17, 18, 19, 20, 21 };

/*
 * 4 colours (ST medium): the AmigaOS 2.04 Workbench palette, loaded into
 * VDI pens 0-3 while ST-Opus is on top:  grey, black, white, blue.
 * The Opus colours fold onto it the way DOpus does on a 4 colour screen.
 * When another application is on top the standard ST pens are restored and
 * a fallback mapping onto white/black/red/green is used.
 */
static const short amiga_rgb[4][3] = {
    { 667, 667, 667 },      /* pen 0  grey  #AAA */
    {   0,   0,   0 },      /* pen 1  black #000 */
    {1000,1000,1000 },      /* pen 2  white #FFF */
    { 400, 533, 733 },      /* pen 3  blue  #68B */
};
/*                         grey blk wht blu red pur org dkg */
static const short amiga4[NCOL] = { 0, 1, 2, 3, 3, 3, 2, 1 };
static const short std4[NCOL]   = { 0, 1, 0, 3, 2, 2, 0, 1 };   /* white black red green */

/* With the Amiga palette, the Opus colours it hasn't got are drawn as a
 * 50% checker of two of its pens, the way Workbench mixes shades:
 *   red -> light blue (blue/white), purple -> dark blue (blue/black),
 *   orange -> light grey (grey/white), dark grey -> grey/black.
 * over < 0: a plain pen.  light: text on it is drawn black, else white. */
static const struct { short base, over, light; } shade4[NCOL] = {
    { 0, -1, 1 }, { 1, -1, 0 }, { 2, -1, 1 }, { 3, -1, 0 },
    { 3,  2, 1 }, { 3,  1, 0 }, { 0,  2, 1 }, { 0,  1, 0 },
};
static short checker[16] = {
    0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA,
    0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA, 0x5555, (short)0xAAAA,
};

static int palset;
static int shaded(int c)
{
    return planes == 2 && palset && c >= 0 && c < NCOL && shade4[c].over >= 0;
}

#define MAXPAL 8
static short pal_pen[MAXPAL], saved_rgb[MAXPAL][3];
static const short *pal_rgb[MAXPAL];
static int npal;
static const GRECT *pressed;

const char *colname(int c) { return (c >= 0 && c < NCOL) ? cnames[c] : "?"; }

/* ------------------------------------------------------------ pens */
static const short *xpens(void) { return planes > 4 ? x256pen : x16pen; }

int pen(int c)
{
    if (colmode == 0)
        return (c == C_WHITE || c == C_GREY || c == C_ORANGE) ? 0 : 1;
    if (planes == 2)
        return palset ? amiga4[c] : std4[c];
    if (palset || planes > 8)
        return xpens()[c];
    return stdpen[c];
}

/* pick a readable text colour for a given background */
int text_on(int fg, int bg)
{
    if (shaded(bg))
        return shade4[bg].light ? C_BLACK : C_WHITE;
    if (planes == 2 && palset && pen(fg) == 3 && pen(bg) == 0)
        return C_BLACK;                  /* Amiga blue on grey is too faint */
    if (pen(fg) != pen(bg)) return fg;
    return pen(bg) == pen(C_BLACK) ? C_WHITE : C_BLACK;
}

static int wants_pal(void)
{
    if (colmode == 0 || planes > 8) return 0;   /* mono, or true colour (set once, private) */
    if (planes == 2) return 1;                  /* medium: Amiga 2.04 palette while on top  */
    if (planes >= 8) return 1;                  /* 256 colours: use free pens 16..21        */
    return prefs.exactpal;                      /* 16 colours: only if the user asks        */
}

static void build_pal(void)
{
    int c;
    npal = 0;
    if (planes == 2) {
        for (c = 0; c < 4; c++) { pal_pen[npal] = c; pal_rgb[npal++] = amiga_rgb[c]; }
        return;
    }
    for (c = 0; c < NCOL; c++) {
        int p = xpens()[c];
        if (p < 2) continue;                    /* never touch pens 0 and 1 */
        pal_pen[npal] = p;
        pal_rgb[npal++] = opus_rgb[c];
    }
}

void pal_on(void)
{
    int k;
    if (!wants_pal() || palset) return;
    build_pal();
    for (k = 0; k < npal; k++) {
        vq_color(vh, pal_pen[k], 0, saved_rgb[k]);
        vs_color(vh, pal_pen[k], pal_rgb[k]);
    }
    palset = 1;
    if (mainwin >= 0 && !iconified) inval_all();
}

void pal_off(void)
{
    int k;
    if (!palset) return;
    for (k = 0; k < npal; k++)
        vs_color(vh, pal_pen[k], saved_rgb[k]);
    palset = 0;
    if (mainwin >= 0 && !iconified && !quitting) inval_all();
}

/* ------------------------------------------------------------ init */
void gfx_init(void)
{
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57], ext[57], d;

    vh = graf_handle(&gl_wchar, &gl_hchar, &gl_wbox, &gl_hbox);
    v_opnvwk(wi, &vh, wo);
    ncolours = wo[13];
    vq_extnd(vh, 1, ext);
    planes = ext[4];
    colmode = planes >= 2 ? 1 : 0;      /* 4 colours and up are drawn in colour */
    if (planes > 8) {                 /* true colour: pens are private to our workstation */
        int c;
        for (c = 0; c < NCOL; c++)
            if (x256pen[c] >= 2) vs_color(vh, x256pen[c], opus_rgb[c]);
    }
    vst_alignment(vh, 0, 5, &d, &d);  /* left, top */
    vswr_mode(vh, MD_TRANS);
    vsf_udpat(vh, checker, 1);        /* for the 4 colour shades          */
    vsf_interior(vh, 1);
    vsf_perimeter(vh, 0);
    vsl_type(vh, 1);
    vsl_width(vh, 1);
    fw = 8; fh = 8;
}

void gfx_exit(void)
{
    pal_off();
    v_clsvwk(vh);
}

/* ------------------------------------------------------------ primitives */
int rc_and(const GRECT *a, GRECT *b)
{
    int x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
    int y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
    int x2 = (a->g_x + a->g_w < b->g_x + b->g_w) ? a->g_x + a->g_w : b->g_x + b->g_w;
    int y2 = (a->g_y + a->g_h < b->g_y + b->g_h) ? a->g_y + a->g_h : b->g_y + b->g_h;
    b->g_x = x1; b->g_y = y1; b->g_w = x2 - x1; b->g_h = y2 - y1;
    return b->g_w > 0 && b->g_h > 0;
}

int in_rect(int x, int y, const GRECT *r)
{
    return x >= r->g_x && y >= r->g_y && x < r->g_x + r->g_w && y < r->g_y + r->g_h;
}

static void set_clip(const GRECT *r)
{
    short p[4];
    p[0] = r->g_x; p[1] = r->g_y; p[2] = r->g_x + r->g_w - 1; p[3] = r->g_y + r->g_h - 1;
    vs_clip(vh, 1, p);
}

void fill(const GRECT *r, int c)
{
    short p[4];
    if (r->g_w <= 0 || r->g_h <= 0) return;
    p[0] = r->g_x; p[1] = r->g_y; p[2] = r->g_x + r->g_w - 1; p[3] = r->g_y + r->g_h - 1;
    if (shaded(c)) {                    /* plain pen, then the checker over it */
        vsf_color(vh, shade4[c].base);
        vr_recfl(vh, p);
        vsf_interior(vh, 4);            /* FIS_USER: the checker below      */
        vsf_color(vh, shade4[c].over);
        vr_recfl(vh, p);                /* MD_TRANS: only its set dots      */
        vsf_interior(vh, 1);
        return;
    }
    vsf_color(vh, pen(c));
    vr_recfl(vh, p);
}

static void fillxy(int x, int y, int w, int h, int c)
{
    GRECT r;
    r.g_x = x; r.g_y = y; r.g_w = w; r.g_h = h;
    fill(&r, c);
}

static void line(int x1, int y1, int x2, int y2, int c)
{
    short p[4];
    p[0] = x1; p[1] = y1; p[2] = x2; p[3] = y2;
    vsl_color(vh, pen(c));
    v_pline(vh, 2, p);
}

static void frame(const GRECT *r, int c)
{
    short p[10];
    p[0] = p[6] = p[8] = r->g_x;
    p[1] = p[3] = p[9] = r->g_y;
    p[2] = p[4] = r->g_x + r->g_w - 1;
    p[5] = p[7] = r->g_y + r->g_h - 1;
    vsl_color(vh, pen(c));
    v_pline(vh, 5, p);
}

static void bevel(const GRECT *r, int light, int dark)
{
    int x2 = r->g_x + r->g_w - 1, y2 = r->g_y + r->g_h - 1;
    line(r->g_x, r->g_y, x2, r->g_y, light);
    line(r->g_x, r->g_y, r->g_x, y2, light);
    line(r->g_x, y2, x2, y2, dark);
    line(x2, r->g_y, x2, y2, dark);
}

void text_at(int x, int y, const char *s, int maxch, int c)
{
    char buf[256];
    int n = strlen(s);
    if (maxch <= 0) return;
    if (n > maxch) n = maxch;
    if (n > 255) n = 255;
    memcpy(buf, s, n);
    buf[n] = 0;
    vst_color(vh, pen(c));
    v_gtext(vh, x, y, buf);
}

static void text_centre(const GRECT *r, const char *s, int c)
{
    int max = (r->g_w - 2) / fw, n = strlen(s);
    if (n > max) n = max;
    text_at(r->g_x + (r->g_w - n * fw) / 2, r->g_y + (r->g_h - fh) / 2, s, n, c);
}

/* ------------------------------------------------------------ layout */
static void set_font(void)
{
    short cw, ch, bw, bh;
    int h = (gl_hchar >= 16 && !prefs.smallfont) ? 13 : 6;
    vst_height(vh, h, &cw, &ch, &bw, &bh);
    fw = bw;
    fh = bh;
}

static void rset(GRECT *r, int x, int y, int w, int h)
{
    r->g_x = x; r->g_y = y; r->g_w = w; r->g_h = h;
}

void calc_layout(void)
{
    int x = work.g_x, y = work.g_y, w = work.g_w, h = work.g_h;
    int rowh, ph, bh, sh, sbw, cc, lw[2], lx[2], cx, i, r, c;
    int y1, ly, hy, py, by, dw, rem;

    set_font();
    rowh = fh + 2;
    ph   = fh + 4;
    bh   = fh + 3;
    sh   = fh + 4;
    sbw  = fw + 4;
    cc   = 2 * sbw;

    rset(&L.msg, x, y, w, fh + 3);
    y1 = y + fh + 3;
    rset(&L.status, x, y + h - sh, w, sh);
    by = y + h - sh - BROWS * bh;
    py = by - ph;
    hy = py - rowh;
    ly = y1 + rowh;
    if (hy - ly < fh) {               /* window too small - squeeze the lists */
        hy = ly + fh;
        py = hy + rowh;
        by = py + ph;
    }
    L.nlines = (hy - ly) / fh;
    if (L.nlines < 1) L.nlines = 1;

    lw[0] = (w - cc) / 2;
    lw[1] = w - cc - lw[0];
    lx[0] = x;
    lx[1] = x + lw[0] + cc;
    cx = x + lw[0];

    for (i = 0; i < 2; i++) {
        int sx = cx + i * sbw;
        rset(&L.title[i], lx[i], y1, lw[i], rowh);
        rset(&L.list[i], lx[i], ly, lw[i], hy - ly);
        rset(&L.up[i], sx, ly, sbw, fh + 2);
        rset(&L.dn[i], sx, hy - (fh + 2), sbw, fh + 2);
        rset(&L.vtr[i], sx, ly + fh + 2, sbw, hy - ly - 2 * (fh + 2));
        rset(&L.hs[i], lx[i], hy, lw[i], rowh);
        rset(&L.hl[i], lx[i], hy, sbw, rowh);
        rset(&L.hr[i], lx[i] + lw[i] - sbw, hy, sbw, rowh);
        rset(&L.htr[i], lx[i] + sbw, hy, lw[i] - 2 * sbw, rowh);
        rset(&L.path[i], lx[i], py, lw[i], ph);
        rset(&L.pl[i], lx[i], py, sbw, ph);
        rset(&L.pr[i], lx[i] + lw[i] - sbw, py, sbw, ph);
        rset(&L.ptxt[i], lx[i] + sbw, py, lw[i] - 2 * sbw, ph);
        L.cols[i] = (lw[i] - 4) / fw;
        if (L.cols[i] < 4) L.cols[i] = 4;
    }
    rset(&L.ctop, cx, y1, cc, rowh);
    rset(&L.cB, cx, hy, sbw, rowh);
    rset(&L.cR, cx + sbw, hy, sbw, rowh);
    rset(&L.cS, cx, py, sbw, ph);
    rset(&L.cA, cx + sbw, py, sbw, ph);

    rset(&L.bank, x, by, w, BROWS * bh);
    dw = fw * 5 + 4;
    rem = w - dw;
    for (r = 0; r < BROWS; r++) {
        rset(&L.drv[r], x, by + r * bh, dw, bh);
        for (c = 0; c < BCOLS; c++) {
            int bx = x + dw + (int)((long)c * rem / BCOLS);
            int bx2 = x + dw + (int)((long)(c + 1) * rem / BCOLS);
            rset(&L.btn[r][c], bx, by + r * bh, bx2 - bx, bh);
        }
    }
    for (i = 0; i < 6; i++)
        rset(&L.sbtn[i], x + w - (6 - i) * (fw + 6), L.status.g_y, fw + 6, sh);

    for (i = 0; i < 2; i++) {         /* keep scroll positions valid */
        scroll_to(i, lst[i].top);
        hscroll_to(i, lst[i].hoff);
    }
}

/* ------------------------------------------------------------ scroll knobs */
void vknob(int i, GRECT *k)
{
    GRECT t = L.vtr[i];
    int n = lst[i].n, nl = L.nlines;
    *k = t;
    if (n > nl && t.g_h > 4) {
        int kh = (int)((long)t.g_h * nl / n);
        if (kh < fh) kh = fh;
        if (kh > t.g_h) kh = t.g_h;
        k->g_h = kh;
        k->g_y = t.g_y + (int)((long)(t.g_h - kh) * lst[i].top / (n - nl));
    }
}

void hknob(int i, GRECT *k)
{
    GRECT t = L.htr[i];
    int n = line_len(i), nc = L.cols[i];
    *k = t;
    k->g_y += 2; k->g_h -= 4;
    if (n > nc && t.g_w > 4) {
        int kw = (int)((long)t.g_w * nc / n);
        if (kw < fw) kw = fw;
        if (kw > t.g_w) kw = t.g_w;
        k->g_w = kw;
        k->g_x = t.g_x + (int)((long)(t.g_w - kw) * lst[i].hoff / (n - nc));
    }
}

/* ------------------------------------------------------------ pieces */
static void small_button(const GRECT *r, const char *s, int on)
{
    int dn = on || r == pressed;
    if (colmode) {
        fill(r, dn ? C_BLACK : C_GREY);
        bevel(r, dn ? C_DKGREY : C_WHITE, C_BLACK);
        text_centre(r, s, dn ? C_WHITE : C_BLACK);
    } else {
        fill(r, dn ? C_BLACK : C_WHITE);
        frame(r, C_BLACK);
        text_centre(r, s, dn ? C_WHITE : C_BLACK);
    }
}

static void draw_msg(void)
{
    GRECT r = L.msg;
    fill(&r, C_WHITE);
    line(r.g_x, r.g_y + r.g_h - 1, r.g_x + r.g_w - 1, r.g_y + r.g_h - 1, C_BLACK);
    r.g_h--;
    text_centre(&r, msgline, C_BLACK);
}

static void draw_title(int i)
{
    GRECT r = L.title[i];
    LISTER *l = &lst[i];
    char right[24], left[NAMELEN + 8], sz[16];
    int act = i == src, bg, fg, maxl;
    const char *p;

    if (colmode) {
        bg = act ? (planes == 2 ? C_BLUE : C_RED) : C_GREY;    /* solid blue: easier to read */
        fg = act ? C_WHITE : C_BLACK;
    }
    else         { bg = act ? C_BLACK : C_WHITE; fg = act ? C_WHITE : C_BLACK; }
    fill(&r, bg);
    if (!colmode) frame(&r, C_BLACK);

    /* left: volume label at a root, otherwise the directory name */
    if (strlen(l->path) <= 3)
        strcpy(left, l->label[0] ? l->label : l->path);
    else {
        char tmp[PATHLEN];
        strcpy(tmp, l->path);
        tmp[strlen(tmp) - 1] = 0;
        p = strrchr(tmp, '\\');
        strncpy(left, p ? p + 1 : tmp, NAMELEN);
        left[NAMELEN - 1] = 0;
    }
    if (l->ok) {
        fmt_kb(l->freek, sz);
        if (strlen(l->path) <= 3) sprintf(right, "%s", sz);
        else sprintf(right, "(%s)", sz);
    } else
        strcpy(right, "");
    maxl = (r.g_w - 4) / fw - strlen(right) - 1;
    text_at(r.g_x + 2, r.g_y + 1, left, maxl, fg);
    text_at(r.g_x + r.g_w - 2 - strlen(right) * fw, r.g_y + 1, right, 20, fg);
}

static void draw_list(int i, const GRECT *clip)
{
    LISTER *l = &lst[i];
    GRECT r = L.list[i], c = L.list[i];
    char buf[NAMELEN + 64];
    int j, bg = colmode ? C_GREY : C_WHITE;

    if (!rc_and(clip, &c)) return;
    set_clip(&c);
    fill(&r, bg);
    if (!l->ok) {
        GRECT t = r;
        t.g_h = fh * 2;
        text_centre(&t, "Can't read directory", C_BLACK);
    }
    for (j = 0; j < L.nlines; j++) {
        int idx = l->top + j, y = r.g_y + j * fh, fg;
        ENTRY *e;
        if (idx >= l->n) break;
        if (y + fh < c.g_y || y > c.g_y + c.g_h) continue;
        e = &l->ent[idx];
        format_entry(i, e, buf, sizeof(buf));
        fg = colmode ? (ISDIR(e) ? ((planes == 2 && palset) ? C_WHITE : C_BLUE) : C_BLACK) : C_BLACK;
        if (!colmode && ISDIR(e)) vst_effects(vh, 1);
        if (e->sel) {
            fillxy(r.g_x, y, r.g_w, fh, fg);
            fg = bg;
        }
        if ((int)strlen(buf) > l->hoff)
            text_at(r.g_x + 2, y, buf + l->hoff, L.cols[i], fg);
        if (!colmode) vst_effects(vh, 0);
    }
    set_clip(clip);
}

static void draw_arrow(const GRECT *r, int ch)
{
    char s[2];
    s[0] = ch; s[1] = 0;
    small_button(r, s, 0);
}

static void draw_vscroll(int i)
{
    GRECT k, t = L.vtr[i];
    draw_arrow(&L.up[i], 1);
    draw_arrow(&L.dn[i], 2);
    fill(&t, colmode ? C_GREY : C_WHITE);
    frame(&t, C_BLACK);
    vknob(i, &k);
    k.g_x += 2; k.g_w -= 4;
    fill(&k, C_BLACK);
    if (colmode && k.g_w > 2) frame(&k, C_WHITE);
}

static void draw_hscroll(int i)
{
    GRECT k, t = L.htr[i];
    draw_arrow(&L.hl[i], 4);
    draw_arrow(&L.hr[i], 3);
    fill(&t, colmode ? C_GREY : C_WHITE);
    hknob(i, &k);
    fill(&k, C_BLACK);
}

static void draw_path(int i)
{
    GRECT t = L.ptxt[i];
    int maxc = (t.g_w - 4) / fw, editing = pathedit == i;
    const char *s = editing ? pathbuf : lst[i].path;
    int n = strlen(s), start = 0;

    draw_arrow(&L.pl[i], 4);
    draw_arrow(&L.pr[i], 3);
    fill(&t, editing ? C_WHITE : (colmode ? C_GREY : C_WHITE));
    frame(&t, C_BLACK);
    if (editing) {
        int cur = path_cursor();
        if (cur >= maxc) start = cur - maxc + 1;
        text_at(t.g_x + 2, t.g_y + (t.g_h - fh) / 2, s + start, maxc, C_BLACK);
        fillxy(t.g_x + 2 + (cur - start) * fw, t.g_y + 2, 2, t.g_h - 4, C_BLACK);
    } else {
        if (n > maxc) start = n - maxc;
        text_at(t.g_x + 2, t.g_y + (t.g_h - fh) / 2, s + start, maxc, C_BLACK);
    }
}

static void draw_one_button(int r, int c)
{
    GRECT b = L.btn[r][c];
    BUTTON *bt = &btn[r][c];
    int dn = &L.btn[r][c] == pressed;
    int fg = bt->fg, bg = bt->bg, x2 = b.g_x + b.g_w - 1, k;

    if (!bt->label[0] && bt->lmb.type == T_NONE) { fg = C_BLACK; bg = C_GREY; }
    if (!colmode) { fg = C_BLACK; bg = C_WHITE; }
    fg = text_on(fg, bg);
    if (dn) { int t = fg; fg = bg; bg = t; }

    fill(&b, bg);
    if (colmode) bevel(&b, C_WHITE, C_BLACK);
    else frame(&b, C_BLACK);
    if (bt->label[0])
        text_centre(&b, bt->label, fg);
    if (bt->rmb.type != T_NONE)                 /* dog-ear: has a right-button function */
        for (k = 0; k < 4; k++)
            line(x2 - 4 + k, b.g_y + k, x2, b.g_y + k, (colmode && bg != C_WHITE) ? C_WHITE : C_BLACK);
    if (editmode && colmode) {                  /* show that buttons are editable */
        GRECT in = b;
        in.g_x++; in.g_y++; in.g_w -= 2; in.g_h -= 2;
        frame(&in, C_ORANGE);
    }
}

static void draw_drive(int r)
{
    GRECT b = L.drv[r];
    int dn = &L.drv[r] == pressed;
    if (colmode) {
        fill(&b, dn ? C_WHITE : C_BLACK);
        bevel(&b, C_DKGREY, C_GREY);
        text_centre(&b, drv[r].label, dn ? C_BLACK : C_WHITE);
    } else {
        fill(&b, dn ? C_BLACK : C_WHITE);
        frame(&b, C_BLACK);
        text_centre(&b, drv[r].label, dn ? C_WHITE : C_BLACK);
    }
}

/* memory and time, to the minute */
static void status_text(char *s)
{
    char st[16], tt[16], tot[16];
    long a, b;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    static const char *mon[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
    int hr;

    a = (long)Mxalloc(-1L, 0);
    if (a < 0) { a = (long)Malloc(-1L); b = 0; }
    else { b = (long)Mxalloc(-1L, 1); if (b < 0) b = 0; }
    sprintf(st, "%ldK", a / 1024);
    sprintf(tt, "%ldK", b / 1024);
    sprintf(tot, "%ldK", (a + b) / 1024);
    hr = tm->tm_hour % 12;
    if (hr == 0) hr = 12;
    sprintf(s, "ST:%s  TT:%s  TOTAL:%s  %02d-%s-%02d %2d:%02d%cM",
            st, tt, tot, tm->tm_mday, mon[tm->tm_mon], tm->tm_year % 100,
            hr, tm->tm_min, tm->tm_hour < 12 ? 'A' : 'P');
}

static char shown_status[100];

/* 1 if the status line would now read differently */
int status_changed(void)
{
    char s[100];
    status_text(s);
    return strcmp(s, shown_status) != 0;
}

static void draw_status(void)
{
    static const char *sb = "?EFCIQ";
    GRECT r = L.status;
    int i;

    fill(&r, colmode ? C_GREY : C_WHITE);
    line(r.g_x, r.g_y, r.g_x + r.g_w - 1, r.g_y, C_BLACK);
    status_text(shown_status);
    text_at(r.g_x + 4, r.g_y + (r.g_h - fh) / 2 + 1, shown_status, (L.sbtn[0].g_x - r.g_x - 8) / fw, C_BLACK);

    for (i = 0; i < 6; i++) {
        char c[2];
        int on = (i == 0 && helpmode) || (i == 2 && prefs.filteron) || (i == 3 && editmode);
        c[0] = sb[i]; c[1] = 0;
        small_button(&L.sbtn[i], c, on);
    }
}

void draw_iconified(const GRECT *clip)
{
    GRECT w;
    (void)clip;
    wind_get(mainwin, WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h);
    fill(&w, colmode ? C_RED : C_WHITE);
    text_centre(&w, "Opus", colmode ? text_on(C_WHITE, C_RED) : C_BLACK);
}

/* ------------------------------------------------------------ redraw */
static int hits(const GRECT *a, const GRECT *clip)
{
    GRECT t = *a;
    return rc_and(clip, &t);
}

static void draw_main(const GRECT *clip, void *ctx)
{
    int i, r, c;
    (void)ctx;
    if (iconified) { draw_iconified(clip); return; }

    fill(clip, colmode ? C_GREY : C_WHITE);
    if (hits(&L.msg, clip)) draw_msg();
    for (i = 0; i < 2; i++) {
        if (hits(&L.title[i], clip)) draw_title(i);
        if (hits(&L.list[i], clip))  draw_list(i, clip);
        if (hits(&L.up[i], clip) || hits(&L.dn[i], clip) || hits(&L.vtr[i], clip)) draw_vscroll(i);
        if (hits(&L.hs[i], clip))    draw_hscroll(i);
        if (hits(&L.path[i], clip))  draw_path(i);
    }
    if (hits(&L.cB, clip)) small_button(&L.cB, "B", 0);
    if (hits(&L.cR, clip)) small_button(&L.cR, "R", 0);
    if (hits(&L.cS, clip)) small_button(&L.cS, "S", 0);
    if (hits(&L.cA, clip)) small_button(&L.cA, "A", 0);
    if (hits(&L.bank, clip)) {
        for (r = 0; r < BROWS; r++) {
            if (hits(&L.drv[r], clip)) draw_drive(r);
            for (c = 0; c < BCOLS; c++)
                if (hits(&L.btn[r][c], clip)) draw_one_button(r, c);
        }
    }
    if (hits(&L.status, clip)) draw_status();
}

void redraw_win(int handle, const GRECT *area,
                void (*fn)(const GRECT *clip, void *ctx), void *ctx)
{
    GRECT r, a = *area;
    if (handle < 0) return;
    if (!rc_and(&desk, &a)) return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(handle, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h) {
        if (rc_and(&a, &r)) {
            set_clip(&r);
            fn(&r, ctx);
        }
        wind_get(handle, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    vs_clip(vh, 0, NULL);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

void redraw_main(const GRECT *area)
{
    redraw_win(mainwin, area, draw_main, NULL);
}

void inval(const GRECT *r)
{
    if (mainwin >= 0) redraw_main(r);
}

void inval_lister(int i)
{
    GRECT r = L.title[i];
    r.g_h = L.path[i].g_y + L.path[i].g_h - r.g_y;
    inval(&r);
    inval(&L.up[i]);
    inval(&L.dn[i]);
    inval(&L.vtr[i]);
}

void inval_all(void)
{
    if (iconified) {
        GRECT w;
        wind_get(mainwin, WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h);
        inval(&w);
    } else
        inval(&work);
}

void inval_bank(void)   { inval(&L.bank); }
void inval_status(void) { inval(&L.status); }

void draw_pressed(const GRECT *r, int on)
{
    pressed = on ? r : NULL;
    inval(r);
}
