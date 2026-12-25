/*
 * ST-Opus - a Directory Opus 4 style dual-lister file manager for GEM.
 * Runs on TOS 1.x .. 4.x, MultiTOS / MiNT + N.AES / XaAES, MagiC.
 *
 * Build: m68k-atari-mint-gcc + mintlib + gemlib (see Makefile)
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#ifndef STOPUS_H
#define STOPUS_H

#include <gem.h>
#include <osbind.h>
#include <mintbind.h>
#include <mint/cookie.h>
#include "rexxst.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define APPNAME   "ST-Opus"
#define VERSION   "1.1"
#define CFGNAME   "STOPUS.INF"

/* ---------------------------------------------------------------- sizes */
#define PATHLEN   256
#define NAMELEN   128         /* 8.3 under TOS; long names (up to 127) under MiNT */
#define DIRMAX    (PATHLEN - NAMELEN - 2)   /* a lister's folder: then folder + name always fits */
#define LABLEN    16
#define CMDLEN    128
#define BROWS     6           /* button bank rows    */
#define BCOLS     7           /* button bank columns */
#define HISTMAX   10
#define RECENTMAX 12
#define MAXJOBS   4
#define MAXTW     4           /* text windows (output + viewers) */

/* ---------------------------------------------------------------- colours
 * Logical colour slots.  Mapped to VDI pens in DRAW.C:
 *   256+ colours : exact Opus palette in pens 16..23 (never touches system pens)
 *   16 colours   : nearest standard VDI pens (or exact palette while topped,
 *                  if the "exact palette" option is set)
 *   < 16 colours : monochrome rendering, button colours ignored
 */
enum { C_GREY, C_BLACK, C_WHITE, C_BLUE, C_RED, C_PURPLE, C_ORANGE, C_DKGREY, NCOL };

/* ---------------------------------------------------------------- functions */
enum { T_NONE, T_INTERNAL, T_PROGRAM, T_GEMAPP, T_SHELL, NTYPES };
enum { O_DEFAULT, O_NONE, O_WINDOW, O_FILE, O_CONSOLE, NOUTS };

#define F_EACH     0x01       /* run once for each selected entry   */
#define F_RESCANS  0x02       /* re-read source lister afterwards   */
#define F_RESCAND  0x04       /* re-read destination lister after   */
#define F_CDSRC    0x08       /* run with current dir = source dir  */
#define F_WAIT     0x10       /* console: wait for a key afterwards */

typedef struct {
    unsigned char type, out, flags, pad;
    char cmd[CMDLEN];
} FUNC;

typedef struct {
    char label[LABLEN];
    unsigned char fg, bg;
    FUNC lmb, rmb;
} BUTTON;

typedef struct {
    char label[8];
    char path[PATHLEN];
} DRVBTN;

/* ---------------------------------------------------------------- listers */
typedef struct {
    char name[NAMELEN];
    long size;                /* files: bytes; dirs: -1 until GetSizes */
    unsigned short date, time;
    unsigned char attr;
    unsigned char sel;
} ENTRY;

#define ISDIR(e) ((e)->attr & FA_DIR)

typedef struct {
    char path[PATHLEN];       /* always ends in '\\' */
    char label[NAMELEN];
    ENTRY *ent;
    int n, cap;
    int top, hoff;
    int namew;                /* longest name shown: the name column's width */
    long freek;
    int ok;                   /* directory read without error */
    char hist[HISTMAX][PATHLEN];
    int hn, hpos;
} LISTER;

/* ---------------------------------------------------------------- prefs */
typedef struct {
    unsigned char defout;     /* output used when a button says "Default" */
    unsigned char append;     /* append to output file                    */
    unsigned char clearwin;   /* clear output window before each command  */
    unsigned char hidden;     /* show hidden/system files                 */
    unsigned char confdel, confover;
    unsigned char exactpal;   /* 16 colours: load exact palette while topped */
    unsigned char smallfont;  /* use 8x8 font in high resolutions         */
    unsigned char filteron;
    char filter[LABLEN];
    char outfile[PATHLEN];
    char shell[PATHLEN];      /* used by Shell type; blank = $SHELL       */
    char start[2][PATHLEN];
} PREFS;

/* ---------------------------------------------------------------- layout */
typedef struct {
    GRECT msg;
    GRECT title[2], list[2], up[2], dn[2], vtr[2];
    GRECT hs[2], hl[2], hr[2], htr[2];
    GRECT path[2], pl[2], pr[2], ptxt[2];
    GRECT ctop, cB, cR, cS, cA;
    GRECT bank, drv[BROWS], btn[BROWS][BCOLS];
    GRECT status, sbtn[6];
    int nlines, cols[2];
} LAYOUT;

/* ---------------------------------------------------------------- text windows */
typedef struct {
    int handle;               /* -1 = closed */
    char title[80];
    char *buf; long used, size;
    long *line; long nlines, maxlines;
    long top; int hoff;
    int partial;              /* last line has no newline yet */
    GRECT work;
    int iconified;
} TEXTWIN;

/* ---------------------------------------------------------------- globals */
extern short vh, gl_wchar, gl_hchar, gl_wbox, gl_hbox, fw, fh, planes, ncolours;
extern int colmode;            /* 0 mono (2 colours), 1 colour (4 colours and up) */
extern int multitask, have_mint;
extern int mainwin, iconified;
extern GRECT desk, work;
extern LAYOUT L;
extern LISTER lst[2];
extern int src;                /* active (source) lister */
#define DST (1 - src)
extern BUTTON btn[BROWS][BCOLS];
extern DRVBTN drv[BROWS];
extern PREFS prefs;
extern char msgline[128];
extern char lasterr[128];
extern char homedir[PATHLEN];
extern int editmode, helpmode, quitting;
extern OBJECT *menu;
extern char recent[RECENTMAX][PATHLEN];
extern int nrecent;
extern TEXTWIN tw[MAXTW];
extern int cfg_dirty;
extern int pathedit;            /* lister whose path field is being edited, -1 none */
extern char pathbuf[PATHLEN];

/* MAIN.C */
void set_msg(const char *fmt, ...);
void sel_summary(void);
void set_err(const char *fmt, ...);
int  esc_pressed(void);
void busy(int on);
void toggle_edit(void);
void iconify(void);
int  aes_can_iconify(void);
void desk_changed(const char *path);
void uniconify(void);
void request_quit(void);

/* DRAW.C */
void gfx_init(void);
void gfx_exit(void);
void pal_on(void);
void pal_off(void);
void calc_layout(void);
void redraw_main(const GRECT *area);
void inval(const GRECT *r);
void inval_lister(int i);
void inval_all(void);
void inval_bank(void);
void inval_status(void);
int  status_changed(void);
void draw_pressed(const GRECT *r, int on);
int  pen(int c);
int  text_on(int fg, int bg);
void pal_check(void);
void fill(const GRECT *r, int c);
void text_at(int x, int y, const char *s, int maxch, int c);
int  rc_and(const GRECT *a, GRECT *b);
int  in_rect(int x, int y, const GRECT *r);
void redraw_win(int handle, const GRECT *area, void (*fn)(const GRECT *clip, void *ctx), void *ctx);
const char *colname(int c);
void vknob(int i, GRECT *k);
void hknob(int i, GRECT *k);
void draw_iconified(const GRECT *clip);

/* LISTER.C */
void lister_init(int i, const char *path);
int  read_dir(int i);
void go_path(int i, const char *path, int addhist);
void go_parent(int i);
void go_root(int i);
void hist_move(int i, int d);
int  nsel(int i, int *files, int *dirs);
int  first_sel(int i);
void select_all(int i, int state);
void toggle_all(int i);
void select_pattern(int i, const char *pat);
void save_reselect(int i);
void reselect(int i);
void scroll_to(int i, int top);
void hscroll_to(int i, int h);
int  line_len(int i);
void format_entry(int i, const ENTRY *e, char *out, int len);
int  wildmatch(const char *pat, const char *s);
int  name_cmp(const char *a, const char *b);
int  ext_is(const char *x, const char *want);
long name_max(const char *dir);
int  name_fits(const char *dir, const char *name);
int  dir_list(const char *dir, ENTRY **pv, int *pn);
void add_recent(const char *path);
void fix_path(char *p);
void fmt_size(long bytes, char *out);
void fmt_kb(long kb, char *out);
void click_list(int i, int mx, int my, int mb, int clicks);

/* FILEOPS.C */
void do_internal(const char *cmd, int rmb);
int  is_internal(const char *cmd);
extern const char *internal_names[];
void fop_copy(int move, int ask);
void fop_delete(void);
void fop_makedir(void);
void fop_rename(void);
void fop_clone(void);
void fop_getsizes(int clear);
void fop_checkfit(void);
void fop_hunt(const char *arg);
void fop_search(const char *arg);
void fop_info(void);
void fop_datestamp(void);
void fop_attr(int bit);
void fop_attr_set(int bit, int mode);
long fop_makedir_named(const char *nm);
long fop_rename_named(const char *old, const char *nm);
long fop_clone_named(const char *old, const char *nm);
const char *dos_err(long e);
extern int script_mode, script_over;
extern int fop_ok, fop_bad, fop_skip;
extern void (*fop_sink)(const char *line);
void fop_print(void);
void fop_printdir(void);
void fop_read(int hex);
void fop_run(int askargs);
long dir_size(const char *path);
void view_file(const char *path, int hex);

/* RUN.C */
void run_func(const FUNC *f, int rmb);
void run_cmdline(const char *line, int out);
void run_line(const char *line, int type, int out);
enum { RUN_NONE, RUN_FAILED, RUN_STARTED, RUN_WAITING, RUN_DONE };
extern void *run_ticket;
extern int   run_state;
extern long  run_rc;
extern char *run_out;
extern long  run_outlen;
void run_file(const char *path, int askargs);
void jobs_poll(void);
int  jobs_running(void);
void jobs_kill(void);

/* TEXTWIN.C */
int  tw_open(const char *title, int which);
void tw_clear(int t);
void tw_append(int t, const char *s, long len);
void tw_puts(int t, const char *s);
int  tw_find(int handle);
void tw_message(int t, short *m);
void tw_key(int t, int key);
void tw_close(int t);
void tw_settitle(int t, const char *title);
int  tw_viewer(const char *title);
void tw_refresh_all(void);
void tw_init(void);
#define TW_OUT 0

/* DIALOG.C */
int  dlg_prompt(const char *title, const char *label, char *buf, int maxlen);
void dlg_button(int r, int c);
void dlg_drive(int r);
void dlg_output(void);
void dlg_options(void);
int  dlg_pick(const char *title, const char **items, int n);
void dlg_about(void);
OBJECT *build_menu(void);
enum { MT_DESK = 3, MT_FILE, MT_PREFS };
enum { MI_ABOUT = 1, MI_RESCAN, MI_SWAP, MI_EXEC, MI_QUIT,
       MI_EDIT, MI_OUTPUT, MI_OPTIONS, MI_LOAD, MI_SAVE, MI_ICONIFY };
int  menu_item_id(int obj);

/* RXPORT.C - the STREX port */
void port_open(void);
void port_close(void);
int  port_message(short *msg);
int  port_pending(void);
void port_idle(void);
void port_reply(void *ticket, long rc, const char *s, long len);
const char *port_name(void);

/* CONFIG.C */
void cfg_defaults(void);
int  cfg_load(const char *file);
int  cfg_save(const char *file);
void cfg_path(char *out);

#endif
