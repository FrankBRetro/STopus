/*
 * CONFIG.C - default button bank and the STOPUS.INF text configuration.
 *
 * STOPUS.INF lives next to the program.  It is plain text and can be
 * edited by hand; see STOPUS.TXT for the format.
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"

void cfg_path(char *out)
{
    sprintf(out, "%s%s", homedir, CFGNAME);
}

static void setf(FUNC *f, int type, const char *cmd, int out, int flags)
{
    f->type = type;
    f->out = out;
    f->flags = flags;
    strncpy(f->cmd, cmd, CMDLEN - 1);
}

static void setb(int r, int c, const char *label, int fg, int bg, const char *lcmd, const char *rcmd)
{
    BUTTON *b = &btn[r][c];
    memset(b, 0, sizeof(*b));
    strncpy(b->label, label, LABLEN - 1);
    b->fg = fg;
    b->bg = bg;
    if (lcmd) setf(&b->lmb, T_INTERNAL, lcmd, O_DEFAULT, 0);
    if (rcmd) setf(&b->rmb, T_INTERNAL, rcmd, O_DEFAULT, 0);
}

static void clear_bank(void)
{
    int r, c;
    for (r = 0; r < BROWS; r++) {
        memset(&drv[r], 0, sizeof(drv[r]));
        for (c = 0; c < BCOLS; c++) {
            memset(&btn[r][c], 0, sizeof(BUTTON));
            btn[r][c].fg = C_BLACK;
            btn[r][c].bg = C_GREY;
        }
    }
}

void cfg_defaults(void)
{
    long map = Drvmap();
    int d, r = 0;

    memset(&prefs, 0, sizeof(prefs));
    prefs.defout = O_WINDOW;
    prefs.clearwin = 1;
    prefs.confdel = 1;
    prefs.confover = 1;
    prefs.smallfont = 1;
    sprintf(prefs.outfile, "%sSTOPUS.LOG", homedir);

    clear_bank();
    for (d = 0; d < 26 && r < BROWS; d++)
        if (map & (1L << d)) {
            sprintf(drv[r].label, "%c:", 'A' + d);
            sprintf(drv[r].path, "%c:\\", 'A' + d);
            r++;
        }

    /* column 0 - selection & navigation (blue) */
    setb(0, 0, "All",       C_WHITE,  C_BLUE,   "All", "Toggle");
    setb(1, 0, "None",      C_WHITE,  C_BLUE,   "None", NULL);
    setb(2, 0, "Parent",    C_WHITE,  C_BLUE,   "Parent", NULL);
    setb(3, 0, "Root",      C_WHITE,  C_BLUE,   "Root", NULL);
    /* column 1 - copy & move (purple) */
    setb(0, 1, "Copy",      C_ORANGE, C_PURPLE, "Copy", "CopyAs");
    setb(1, 1, "Move",      C_ORANGE, C_PURPLE, "Move", "MoveAs");
    setb(2, 1, "Rename",    C_ORANGE, C_PURPLE, "Rename", NULL);
    setb(5, 1, "DELETE",    C_WHITE,  C_RED,    "Delete", NULL);
    /* column 2 - directories & sizes (orange) */
    setb(0, 2, "Makedir",   C_PURPLE, C_ORANGE, "Makedir", NULL);
    setb(1, 2, "Clone",     C_PURPLE, C_ORANGE, "Clone", NULL);
    setb(2, 2, "Check Fit", C_PURPLE, C_ORANGE, "CheckFit", NULL);
    setb(3, 2, "GetSizes",  C_PURPLE, C_ORANGE, "GetSizes", "ClearSizes");
    /* column 3 - finding (black) */
    setb(0, 3, "Hunt",      C_ORANGE, C_BLACK,  "Hunt", NULL);
    setb(1, 3, "Search",    C_WHITE,  C_BLACK,  "Search", NULL);
    /* column 4 - running */
    setb(0, 4, "Run",       C_PURPLE, C_ORANGE, "Run", "RunArgs");
    /* column 5 - file attributes (grey) */
    setb(0, 5, "Info",      C_PURPLE, C_GREY,   "Info", NULL);
    setb(1, 5, "Datestamp", C_PURPLE, C_GREY,   "Datestamp", NULL);
    setb(2, 5, "Protect",   C_PURPLE, C_GREY,   "Protect", NULL);
    setb(3, 5, "Hidden",    C_PURPLE, C_GREY,   "Hidden", NULL);
    setb(4, 5, "Arc Ext",   C_PURPLE, C_GREY,   NULL, NULL);
    setf(&btn[4][5].lmb, T_PROGRAM, "unzip -o {f} -d {d}", O_WINDOW, F_EACH | F_RESCAND);
    setb(5, 5, "PrintDir",  C_PURPLE, C_GREY,   "PrintDir", NULL);
    /* column 6 - viewing (red) */
    setb(0, 6, "Read",      C_WHITE,  C_RED,    "Read", "HexRead");
    setb(1, 6, "Hex Read",  C_WHITE,  C_RED,    "HexRead", NULL);
    setb(2, 6, "Show",      C_WHITE,  C_RED,    NULL, NULL);
    setf(&btn[2][6].lmb, T_GEMAPP, "", O_DEFAULT, 0);
    setb(3, 6, "Play",      C_WHITE,  C_RED,    NULL, NULL);
    setf(&btn[3][6].lmb, T_GEMAPP, "", O_DEFAULT, 0);
    setb(4, 6, "Edit",      C_WHITE,  C_RED,    NULL, NULL);
    setf(&btn[4][6].lmb, T_GEMAPP, "", O_DEFAULT, 0);
    setb(5, 6, "Print",     C_WHITE,  C_RED,    "Print", NULL);
}

/* ------------------------------------------------------------ load */
static void chomp(char *s)
{
    int n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0;
}

static void read_func(const char *rest, FUNC *f)
{
    int t, o, fl, n = 0;
    if (sscanf(rest, "%d %d %d %n", &t, &o, &fl, &n) < 3) return;
    f->type = (t >= 0 && t < NTYPES) ? t : T_NONE;
    f->out = (o >= 0 && o < NOUTS) ? o : O_DEFAULT;
    f->flags = fl;
    strncpy(f->cmd, rest + n, CMDLEN - 1);
    f->cmd[CMDLEN - 1] = 0;
}

int cfg_load(const char *file)
{
    FILE *fp = fopen(file, "r");
    char line[400], key[16];
    int n, r, c, a, b;

    if (!fp) return 0;
    clear_bank();
    while (fgets(line, sizeof(line), fp)) {
        chomp(line);
        if (!line[0] || line[0] == ';' || sscanf(line, "%15s %n", key, &n) < 1) continue;
        {
            char *rest = line + n;
            if (!strcmp(key, "OUTPUT") && sscanf(rest, "%d %d %d", &a, &b, &c) == 3) {
                prefs.defout = a; prefs.append = b; prefs.clearwin = c;
            } else if (!strcmp(key, "OUTFILE")) strncpy(prefs.outfile, rest, PATHLEN - 1);
            else if (!strcmp(key, "OPTIONS")) {
                int h, cd, co, xp, sf, fo;
                if (sscanf(rest, "%d %d %d %d %d %d", &h, &cd, &co, &xp, &sf, &fo) == 6) {
                    prefs.hidden = h; prefs.confdel = cd; prefs.confover = co;
                    prefs.exactpal = xp; prefs.smallfont = sf; prefs.filteron = fo;
                }
            }
            else if (!strcmp(key, "FILTER")) strncpy(prefs.filter, rest, LABLEN - 1);
            else if (!strcmp(key, "SHELL"))  strncpy(prefs.shell, rest, PATHLEN - 1);
            else if (!strcmp(key, "START0")) strncpy(prefs.start[0], rest, PATHLEN - 1);
            else if (!strcmp(key, "START1")) strncpy(prefs.start[1], rest, PATHLEN - 1);
            else if (!strcmp(key, "DRIVE") && sscanf(rest, "%d %n", &r, &n) >= 1 && r >= 0 && r < BROWS) {
                char *bar = strchr(rest + n, '|');
                if (bar) {
                    *bar = 0;
                    strncpy(drv[r].label, rest + n, sizeof(drv[r].label) - 1);
                    strncpy(drv[r].path, bar + 1, PATHLEN - 1);
                }
            }
            else if (!strcmp(key, "BUTTON") && sscanf(rest, "%d %d %d %d %n", &r, &c, &a, &b, &n) >= 4 &&
                     r >= 0 && r < BROWS && c >= 0 && c < BCOLS) {
                btn[r][c].fg = (a >= 0 && a < NCOL) ? a : C_BLACK;
                btn[r][c].bg = (b >= 0 && b < NCOL) ? b : C_GREY;
                strncpy(btn[r][c].label, rest + n, LABLEN - 1);
            }
            else if ((!strcmp(key, "LMB") || !strcmp(key, "RMB")) &&
                     sscanf(rest, "%d %d %n", &r, &c, &n) >= 2 && r >= 0 && r < BROWS && c >= 0 && c < BCOLS)
                read_func(rest + n, key[0] == 'L' ? &btn[r][c].lmb : &btn[r][c].rmb);
        }
    }
    fclose(fp);
    if (prefs.defout == O_DEFAULT || prefs.defout >= NOUTS) prefs.defout = O_WINDOW;
    return 1;
}

/* ------------------------------------------------------------ save */
int cfg_save(const char *file)
{
    FILE *fp = fopen(file, "w");
    int r, c;
    if (!fp) return 0;
    fprintf(fp, "; ST-Opus %s configuration\n", VERSION);
    fprintf(fp, "; BUTTON row col textcolour backcolour label\n");
    fprintf(fp, "; LMB/RMB row col type output flags command\n");
    fprintf(fp, ";   type: 0 none 1 internal 2 program 3 GEM app 4 shell\n");
    fprintf(fp, ";   output: 0 default 1 none 2 window 3 file 4 console\n");
    fprintf(fp, ";   flags: 1 each file 2 rescan src 4 rescan dst 8 cd source 16 wait key\n");
    fprintf(fp, ";   colours: 0 grey 1 black 2 white 3 blue 4 red 5 purple 6 orange 7 dk grey\n");
    fprintf(fp, "OUTPUT %d %d %d\n", prefs.defout, prefs.append, prefs.clearwin);
    fprintf(fp, "OUTFILE %s\n", prefs.outfile);
    fprintf(fp, "OPTIONS %d %d %d %d %d %d\n", prefs.hidden, prefs.confdel, prefs.confover,
            prefs.exactpal, prefs.smallfont, prefs.filteron);
    fprintf(fp, "FILTER %s\n", prefs.filter);
    fprintf(fp, "SHELL %s\n", prefs.shell);
    fprintf(fp, "START0 %s\n", prefs.start[0]);
    fprintf(fp, "START1 %s\n", prefs.start[1]);
    for (r = 0; r < BROWS; r++)
        if (drv[r].label[0] || drv[r].path[0])
            fprintf(fp, "DRIVE %d %s|%s\n", r, drv[r].label, drv[r].path);
    for (r = 0; r < BROWS; r++)
        for (c = 0; c < BCOLS; c++) {
            BUTTON *b = &btn[r][c];
            if (!b->label[0] && b->lmb.type == T_NONE && b->rmb.type == T_NONE) continue;
            fprintf(fp, "BUTTON %d %d %d %d %s\n", r, c, b->fg, b->bg, b->label);
            if (b->lmb.type != T_NONE)
                fprintf(fp, "LMB %d %d %d %d %d %s\n", r, c, b->lmb.type, b->lmb.out, b->lmb.flags, b->lmb.cmd);
            if (b->rmb.type != T_NONE)
                fprintf(fp, "RMB %d %d %d %d %d %s\n", r, c, b->rmb.type, b->rmb.out, b->rmb.flags, b->rmb.cmd);
        }
    fclose(fp);
    return 1;
}
