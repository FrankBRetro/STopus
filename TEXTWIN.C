/*
 * TEXTWIN.C - scrolling text windows: the command output window (slot 0)
 * and up to three file viewers (Read / HexRead).
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"

TEXTWIN tw[MAXTW];
static unsigned char dirty[MAXTW];
static int maxlen[MAXTW];

#define OUT_MAXLINES 3000
#define OUT_DROP     1000
#define LINEMAX      250

static int rows(TEXTWIN *w) { int r = w->work.g_h / fh; return r < 1 ? 1 : r; }
static int cols(TEXTWIN *w) { int c = (w->work.g_w - 4) / fw; return c < 1 ? 1 : c; }

int tw_find(int handle)
{
    int t;
    if (handle < 0) return -1;
    for (t = 0; t < MAXTW; t++) if (tw[t].handle == handle) return t;
    return -1;
}

static void get_work(TEXTWIN *w)
{
    wind_get(w->handle, WF_WORKXYWH, &w->work.g_x, &w->work.g_y, &w->work.g_w, &w->work.g_h);
}

static void sliders(int t)
{
    TEXTWIN *w = &tw[t];
    long n = w->nlines, r = rows(w), c = cols(w), m = maxlen[t];
    if (w->handle < 0 || w->iconified) return;
    wind_set(w->handle, WF_VSLSIZE, n > r ? (short)(1000L * r / n) : 1000, 0, 0, 0);
    wind_set(w->handle, WF_VSLIDE, n > r ? (short)(1000L * w->top / (n - r)) : 0, 0, 0, 0);
    wind_set(w->handle, WF_HSLSIZE, m > c ? (short)(1000L * c / m) : 1000, 0, 0, 0);
    wind_set(w->handle, WF_HSLIDE, m > c ? (short)(1000L * w->hoff / (m - c)) : 0, 0, 0, 0);
}

static void draw(const GRECT *clip, void *ctx)
{
    TEXTWIN *w = ctx;
    long k;
    int r = rows(w), c = cols(w);
    (void)clip;
    fill(&w->work, C_WHITE);
    if (w->iconified) {
        text_at(w->work.g_x + 2, w->work.g_y + 2, "Text", 4, C_BLACK);
        return;
    }
    for (k = 0; k <= r && w->top + k < w->nlines; k++) {
        const char *s = w->buf + w->line[w->top + k];
        if ((int)strlen(s) > w->hoff)
            text_at(w->work.g_x + 2, w->work.g_y + (int)k * fh, s + w->hoff, c, C_BLACK);
    }
}

static void redraw(int t)
{
    TEXTWIN *w = &tw[t];
    if (w->handle < 0) return;
    get_work(w);
    redraw_win(w->handle, &w->work, draw, w);
}

static void scroll(int t, long top, int hoff)
{
    TEXTWIN *w = &tw[t];
    long max = w->nlines - rows(w);
    int hmax = maxlen[t] - cols(w);
    if (max < 0) max = 0;
    if (hmax < 0) hmax = 0;
    if (top > max) top = max;
    if (top < 0) top = 0;
    if (hoff > hmax) hoff = hmax;
    if (hoff < 0) hoff = 0;
    if (top != w->top || hoff != w->hoff) {
        w->top = top;
        w->hoff = hoff;
        sliders(t);
        redraw(t);
    }
}

int tw_open(const char *title, int t)
{
    TEXTWIN *w = &tw[t];
    int kind = NAME | CLOSER | FULLER | MOVER | SIZER | UPARROW | DNARROW | VSLIDE |
               LFARROW | RTARROW | HSLIDE;
    GRECT r;

    if (_AESversion >= 0x0410) kind |= SMALLER;
    if (title) tw_settitle(t, title);
    if (w->handle >= 0) {
        wind_set(w->handle, WF_TOP, 0, 0, 0, 0);
        return t;
    }
    if (t == TW_OUT) {
        r.g_x = desk.g_x + desk.g_w / 8;
        r.g_y = desk.g_y + desk.g_h / 2;
        r.g_w = desk.g_w * 3 / 4;
        r.g_h = desk.g_h / 2 - 8;
    } else {
        r.g_x = desk.g_x + 16 * t;
        r.g_y = desk.g_y + 12 * t;
        r.g_w = desk.g_w * 3 / 4;
        r.g_h = desk.g_h * 3 / 4;
    }
    w->handle = wind_create(kind, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    if (w->handle < 0) {
        w->handle = -1;
        set_err("No more windows available");
        return -1;
    }
    w->iconified = 0;
    wind_set_str(w->handle, WF_NAME, w->title);
    wind_open(w->handle, r.g_x, r.g_y, r.g_w, r.g_h);
    get_work(w);
    sliders(t);
    return t;
}

void tw_settitle(int t, const char *title)
{
    TEXTWIN *w = &tw[t];
    strncpy(w->title, title, sizeof(w->title) - 1);
    w->title[sizeof(w->title) - 1] = 0;
    if (w->handle >= 0) wind_set_str(w->handle, WF_NAME, w->title);
}

void tw_clear(int t)
{
    TEXTWIN *w = &tw[t];
    w->used = 0;
    w->nlines = 0;
    w->partial = 0;
    w->top = 0;
    w->hoff = 0;
    maxlen[t] = 0;
    if (w->buf) w->buf[0] = 0;
    dirty[t] = 1;
}

static int room(TEXTWIN *w, long n)
{
    if (w->used + n + 1 > w->size) {
        long ns = w->size ? w->size * 2 : 8192;
        char *nb;
        while (ns < w->used + n + 1) ns *= 2;
        nb = realloc(w->buf, ns);
        if (!nb) return 0;
        w->buf = nb;
        w->size = ns;
    }
    return 1;
}

static void drop_old(TEXTWIN *w)
{
    long cut = w->line[OUT_DROP], k;
    memmove(w->buf, w->buf + cut, w->used - cut + 1);
    w->used -= cut;
    memmove(w->line, w->line + OUT_DROP, (w->nlines - OUT_DROP) * sizeof(long));
    w->nlines -= OUT_DROP;
    for (k = 0; k < w->nlines; k++) w->line[k] -= cut;
    w->top -= OUT_DROP;
    if (w->top < 0) w->top = 0;
}

static int new_line(int t)
{
    TEXTWIN *w = &tw[t];
    if (t == TW_OUT && w->nlines >= OUT_MAXLINES) drop_old(w);
    if (w->nlines >= w->maxlines) {
        long nm = w->maxlines ? w->maxlines * 2 : 256;
        long *nl = realloc(w->line, nm * sizeof(long));
        if (!nl) return 0;
        w->line = nl;
        w->maxlines = nm;
    }
    w->line[w->nlines++] = w->used;
    w->partial = 1;
    return 1;
}

void tw_append(int t, const char *s, long len)
{
    TEXTWIN *w = &tw[t];
    long k, oldn = w->nlines;
    int atend = w->top + rows(w) >= w->nlines;

    for (k = 0; k < len; k++) {
        int c = (unsigned char)s[k], col;
        if (c == '\r' || c == 0) continue;
        if (!w->partial && !new_line(t)) break;
        col = (int)(w->used - w->line[w->nlines - 1]);
        if (c == '\n' || col >= LINEMAX) {
            if (!room(w, 1)) break;
            if (col > maxlen[t]) maxlen[t] = col;
            w->buf[w->used++] = 0;
            w->partial = 0;
            if (c == '\n') continue;
            if (!new_line(t)) break;
            col = 0;
        }
        if (c == '\t') {
            int n = 8 - (col & 7);
            if (!room(w, n)) break;
            while (n--) w->buf[w->used++] = ' ';
        } else {
            if (!room(w, 1)) break;
            w->buf[w->used++] = c;
        }
    }
    if (w->buf) w->buf[w->used] = 0;
    if (w->partial && w->nlines) {
        int col = (int)(w->used - w->line[w->nlines - 1]);
        if (col > maxlen[t]) maxlen[t] = col;
    }
    if (atend && w->nlines != oldn && t == TW_OUT) {
        long nt = w->nlines - rows(w);
        w->top = nt < 0 ? 0 : nt;
    }
    dirty[t] = 1;
}

void tw_puts(int t, const char *s)
{
    tw_append(t, s, strlen(s));
}

void tw_refresh_all(void)
{
    int t;
    for (t = 0; t < MAXTW; t++)
        if (dirty[t]) {
            dirty[t] = 0;
            if (tw[t].handle >= 0) { sliders(t); redraw(t); }
        }
}

int tw_viewer(const char *title)
{
    int t, best = 1;
    for (t = 1; t < MAXTW; t++)
        if (tw[t].handle < 0) { best = t; break; }
    tw_clear(best);
    if (tw_open(title, best) < 0) return -1;
    return best;
}

void tw_close(int t)
{
    TEXTWIN *w = &tw[t];
    if (w->handle < 0) return;
    wind_close(w->handle);
    wind_delete(w->handle);
    w->handle = -1;
    if (t != TW_OUT) {                /* viewers forget their text; output keeps history */
        free(w->buf); free(w->line);
        w->buf = NULL; w->line = NULL;
        w->size = w->used = w->nlines = w->maxlines = 0;
    }
}

void tw_key(int t, int key)
{
    TEXTWIN *w = &tw[t];
    int scan = (key >> 8) & 0xff, r = rows(w);
    switch (scan) {
    case 0x48: scroll(t, w->top - 1, w->hoff); break;
    case 0x50: scroll(t, w->top + 1, w->hoff); break;
    case 0x49: case 0x5c: scroll(t, w->top - r + 1, w->hoff); break;
    case 0x51: case 0x5b: scroll(t, w->top + r - 1, w->hoff); break;
    case 0x4b: scroll(t, w->top, w->hoff - 4); break;
    case 0x4d: scroll(t, w->top, w->hoff + 4); break;
    case 0x47: scroll(t, w->top ? 0 : w->nlines, 0); break;    /* Clr/Home toggles top/bottom */
    default:
        if ((key & 0xff) == ' ') scroll(t, w->top + r - 1, w->hoff);
        else if ((key & 0xff) == 27) tw_close(t);
    }
}

void tw_message(int t, short *m)
{
    TEXTWIN *w = &tw[t];
    GRECT r;
    static GRECT prev[MAXTW];
    switch (m[0]) {
    case WM_REDRAW:
        r.g_x = m[4]; r.g_y = m[5]; r.g_w = m[6]; r.g_h = m[7];
        get_work(w);
        redraw_win(w->handle, &r, draw, w);
        break;
    case WM_TOPPED:  wind_set(w->handle, WF_TOP, 0, 0, 0, 0); pal_check(); break;
    case WM_BOTTOMED: wind_set(w->handle, WF_BOTTOM, 0, 0, 0, 0); pal_check(); break;
    case WM_ONTOP:
    case WM_UNTOPPED: pal_check(); break;
    case WM_CLOSED:  tw_close(t); break;
    case WM_FULLED: {
        GRECT c;
        wind_get(w->handle, WF_CURRXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
        if (c.g_w == desk.g_w && c.g_h == desk.g_h && prev[t].g_w) c = prev[t];
        else { prev[t] = c; c = desk; }
        wind_set(w->handle, WF_CURRXYWH, c.g_x, c.g_y, c.g_w, c.g_h);
        get_work(w); scroll(t, w->top, w->hoff); sliders(t); redraw(t);
        break; }
    case WM_SIZED:
    case WM_MOVED:
        wind_set(w->handle, WF_CURRXYWH, m[4], m[5], m[6] < 120 ? 120 : m[6], m[7] < 60 ? 60 : m[7]);
        get_work(w);
        scroll(t, w->top, w->hoff);
        sliders(t);
        if (m[0] == WM_SIZED) redraw(t);
        break;
    case WM_ARROWED: {
        int rr = rows(w), cc = cols(w);
        switch (m[4]) {
        case 0: scroll(t, w->top - rr + 1, w->hoff); break;
        case 1: scroll(t, w->top + rr - 1, w->hoff); break;
        case 2: scroll(t, w->top - 1, w->hoff); break;
        case 3: scroll(t, w->top + 1, w->hoff); break;
        case 4: scroll(t, w->top, w->hoff - cc + 1); break;
        case 5: scroll(t, w->top, w->hoff + cc - 1); break;
        case 6: scroll(t, w->top, w->hoff - 1); break;
        case 7: scroll(t, w->top, w->hoff + 1); break;
        }
        break; }
    case WM_VSLID: {
        long max = w->nlines - rows(w);
        scroll(t, max > 0 ? max * m[4] / 1000 : 0, w->hoff);
        break; }
    case WM_HSLID: {
        long max = maxlen[t] - cols(w);
        scroll(t, w->top, max > 0 ? (int)(max * m[4] / 1000) : 0);
        break; }
    case WM_ICONIFY:
    case WM_ALLICONIFY:
        wind_set(w->handle, WF_ICONIFY, m[4], m[5], m[6], m[7]);
        w->iconified = 1;
        get_work(w);
        break;
    case WM_UNICONIFY:
        wind_set(w->handle, WF_UNICONIFY, m[4], m[5], m[6], m[7]);
        w->iconified = 0;
        get_work(w);
        sliders(t);
        break;
    }
}

/* called once at start-up */
void tw_init(void)
{
    int t;
    for (t = 0; t < MAXTW; t++) tw[t].handle = -1;
}
