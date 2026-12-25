/*
 * RUN.C - runs button functions: command templates, program search,
 * output capture and background jobs.
 *
 * Under MiNT (MultiTOS, MiNT+N.AES/XaAES) programs whose output goes to the
 * window, a file or nowhere are started with Pexec(PE_ASYNC_LOADGO) and
 * polled from the event loop, so ST-Opus stays responsive.  GEM programs and
 * "console" programs are handed to the AES with shel_write() when the AES
 * multitasks.  On plain single-tasking TOS everything runs synchronously.
 *
 * Command codes (Directory Opus style):
 *   {f}  first selected entry, full path      {F}  all selected entries, full paths
 *   {o}  first selected entry, name only      {O}  all selected entries, names only
 *   {s}  source directory                     {d}  destination directory
 *   {r}  ask for a string when the button runs
 *
 * Copyright (c) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT  (see LICENSE.TXT)
 */
#include "STOPUS.H"
#include <ctype.h>

#ifndef PE_ASYNC_LOADGO
#define PE_ASYNC_LOADGO 100
#endif

extern char **environ;

typedef struct {
    int active;
    long pid;
    int out;                    /* O_WINDOW / O_FILE / O_NONE */
    int deltmp;
    char tmp[PATHLEN];
    long pos;
    unsigned char flags;
    char prog[PATHLEN];
    /* per-file queue (F_EACH) */
    FUNC f;
    char spath[PATHLEN], dpath[PATHLEN];
    char (*names)[NAMELEN];
    int nnames, next;
    /* a STREX script waiting for this program (EXECUTE/SHELL) */
    void *ticket;
    char *cap;                  /* its output, for RESULT                */
    long caplen, capmax;
    long exitcode;              /* synchronous runs                      */
} JOB;

static JOB jobs[MAXJOBS];

/* Scripts: RXPORT.C sets run_ticket before running a command line; the
 * job started for it takes the ticket and answers when the program ends.
 * run_state says what happened; for a run that has already finished,
 * run_rc and run_out (malloc()ed, or NULL) are its exit code and output. */
void *run_ticket;
int   run_state;
long  run_rc;
char *run_out;
long  run_outlen;
#define CAPMAX 32768L           /* output kept for a script: RAM is short */

#define MAXARGS 96
static char argbuf[2048];
static char *argv_[MAXARGS];
static int argc_;
static char reply[CMDLEN];
static int asked;

/* ------------------------------------------------------------ helpers */
static int file_exists(const char *p)
{
    long a = Fattrib(p, 0, 0);
    return a >= 0 && !(a & FA_DIR);
}

static int find_prog(const char *name, char *out)
{
    static const char *ext[] = { "", ".TTP", ".TOS", ".PRG", ".APP", ".GTP", NULL };
    char dirs[1024], *d, *path;
    const char *dot = strrchr(name, '.');
    int i, hasdir = strchr(name, ':') || strchr(name, '\\') || strchr(name, '/');

    for (i = 0; ext[i]; i++) {
        if (i && dot && !strchr(dot, '\\')) break;
        if (hasdir) {
            sprintf(out, "%s%s", name, ext[i]);
            if (file_exists(out)) return 1;
        } else {
            sprintf(out, "%s%s%s", homedir, name, ext[i]);
            if (file_exists(out)) return 1;
        }
    }
    if (hasdir) return 0;

    path = getenv("PATH");
    if (!path) return 0;
    strncpy(dirs, path, sizeof(dirs) - 1);
    dirs[sizeof(dirs) - 1] = 0;
    for (d = strtok(dirs, ";,"); d; d = strtok(NULL, ";,")) {
        int n = strlen(d);
        for (i = 0; ext[i]; i++) {
            if (i && dot) break;
            sprintf(out, "%s%s%s%s", d, (n && (d[n - 1] == '\\' || d[n - 1] == '/')) ? "" : "\\", name, ext[i]);
            if (file_exists(out)) return 1;
        }
    }
    return 0;
}

static void tmp_name(int slot, char *out)
{
    const char *t = getenv("TMPDIR");
    if (!t) t = getenv("TEMP");
    if (!t && have_mint && Fattrib("U:\\TMP", 0, 0) >= 0) t = "U:\\TMP";
    if (t) {
        int n = strlen(t);
        sprintf(out, "%s%sSTOPUS%d.OUT", t, (t[n - 1] == '\\' || t[n - 1] == '/') ? "" : "\\", slot);
    } else
        sprintf(out, "%sSTOPUS%d.OUT", homedir, slot);
}

static void set_dir(const char *p)
{
    char t[PATHLEN];
    int n;
    strcpy(t, p);
    n = strlen(t);
    if (n > 3 && t[n - 1] == '\\') t[n - 1] = 0;
    Dsetdrv(toupper((unsigned char)t[0]) - 'A');
    Dsetpath(t + 2);
}

static void restore_dir(void)
{
    set_dir(homedir);
}

/* ------------------------------------------------------------ template expansion */
static int uses_files(const char *t)
{
    return strstr(t, "{f}") || strstr(t, "{F}") || strstr(t, "{o}") || strstr(t, "{O}");
}

static char *ab_ptr;

static int add_arg(const char *s)
{
    int n = strlen(s) + 1;
    if (argc_ >= MAXARGS - 1 || ab_ptr + n > argbuf + sizeof(argbuf)) return 0;
    strcpy(ab_ptr, s);
    argv_[argc_++] = ab_ptr;
    ab_ptr += n;
    argv_[argc_] = NULL;
    return 1;
}

/* expand one token (no whitespace) into dst */
static int expand_token(const char *tok, char *dst, int max,
                        const char *sp, const char *dp, char (*names)[NAMELEN], int n)
{
    char *o = dst, *end = dst + max - 1;
    int k;
    while (*tok && o < end) {
        if (tok[0] == '{' && tok[1] && tok[2] == '}') {
            char c = tok[1], tmp[PATHLEN];
            tmp[0] = 0;
            switch (c) {
            case 'f': if (n) sprintf(tmp, "%s%s", sp, names[0]); break;
            case 'o': if (n) strcpy(tmp, names[0]); break;
            case 's': strcpy(tmp, sp); break;
            case 'd': strcpy(tmp, dp); break;
            case 'r':
                if (!asked) {
                    reply[0] = 0;
                    if (!dlg_prompt("Enter a value", "Text for {r}:", reply, CMDLEN - 2)) return 0;
                    asked = 1;
                }
                strcpy(tmp, reply);
                break;
            case 'F': case 'O':
                for (k = 0; k < n && o < end; k++) {
                    int l;
                    if (k) *o++ = ' ';
                    if (c == 'F') sprintf(tmp, "%s%s", sp, names[k]); else strcpy(tmp, names[k]);
                    l = strlen(tmp);
                    if (o + l > end) l = end - o;
                    memcpy(o, tmp, l);
                    o += l;
                }
                tmp[0] = 0;
                break;
            default:
                tmp[0] = '{'; tmp[1] = c; tmp[2] = '}'; tmp[3] = 0;
            }
            k = strlen(tmp);
            if (o + k > end) k = end - o;
            memcpy(o, tmp, k);
            o += k;
            tok += 3;
        } else
            *o++ = *tok++;
    }
    *o = 0;
    return 1;
}

static int expand(const char *tmpl, const char *sp, const char *dp,
                  char (*names)[NAMELEN], int n)
{
    char tok[CMDLEN * 2], val[1024];
    const char *p = tmpl;
    int k;

    argc_ = 0;
    ab_ptr = argbuf;
    argv_[0] = NULL;
    while (*p) {
        char *t = tok;
        int q = 0;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        while (*p && (q || (*p != ' ' && *p != '\t'))) {
            if (*p == '"') { q = !q; p++; continue; }
            if (t < tok + sizeof(tok) - 1) *t++ = *p;
            p++;
        }
        *t = 0;
        if (!strcmp(tok, "{F}") || !strcmp(tok, "{O}")) {      /* one argument per entry */
            for (k = 0; k < n; k++) {
                if (tok[1] == 'F') sprintf(val, "%s%s", sp, names[k]);
                else strcpy(val, names[k]);
                if (!add_arg(val)) return 0;
            }
        } else {
            if (!expand_token(tok, val, sizeof(val), sp, dp, names, n)) return 0;
            if (!add_arg(val)) return 0;
        }
    }
    return argc_ > 0;
}

/* joins argv[from..] into a TOS command tail (quoted where needed) */
static int join_args(int from, char *out, int max)
{
    int k, len = 0;
    out[0] = 0;
    for (k = from; k < argc_; k++) {
        int sp = strchr(argv_[k], ' ') != NULL, l = strlen(argv_[k]) + (sp ? 2 : 0) + (len ? 1 : 0);
        if (len + l >= max) return -1;
        if (len) out[len++] = ' ';
        if (sp) out[len++] = '"';
        strcpy(out + len, argv_[k]);
        len += strlen(argv_[k]);
        if (sp) out[len++] = '"';
        out[len] = 0;
    }
    return len;
}

/* builds the Pexec tail; if it doesn't fit, an ARGV environment is returned */
static char *make_tail(const char *prog, char *tail)
{
    char line[1024];
    int len = join_args(1, line, sizeof(line));
    char *env, *e;
    long need = 16;
    int k, spaces = 0;

    /* A name with a space can't be told from two names on a plain command
     * line, so then (and for long lines) the arguments go in ARGV, which
     * MiNTLib programs read for main(argc, argv). */
    for (k = 1; k < argc_; k++)
        if (strchr(argv_[k], ' '))
            spaces = 1;
    if (len >= 0 && len <= 124 && !spaces) {
        tail[0] = len;
        strcpy(tail + 1, line);
        return NULL;
    }
    /* ARGV scheme */
    for (k = 0; environ && environ[k]; k++) need += strlen(environ[k]) + 1;
    need += strlen(prog) + 1;
    for (k = 1; k < argc_; k++) need += strlen(argv_[k]) + 1;
    env = e = malloc(need);
    if (!env) { tail[0] = 0; tail[1] = 0; return NULL; }
    for (k = 0; environ && environ[k]; k++) {
        if (!strncmp(environ[k], "ARGV=", 5)) continue;
        strcpy(e, environ[k]);
        e += strlen(e) + 1;
    }
    strcpy(e, "ARGV="); e += 6;
    strcpy(e, prog); e += strlen(prog) + 1;
    for (k = 1; k < argc_; k++) { strcpy(e, argv_[k]); e += strlen(e) + 1; }
    *e = 0;
    tail[0] = 127;                      /* "look in ARGV"; the quoted line */
    if (len < 0) len = 0;               /* too, cut, for older programs   */
    if (len > 125) len = 125;
    memcpy(tail + 1, line, len);
    tail[1 + len] = 0;
    return env;
}

/* ------------------------------------------------------------ redirection */
static long sv0 = -1, sv1 = -1, sv2 = -1, nul0 = -1;

static long redirect_begin(const char *file, int append)
{
    long h = -1;
    if (append && (h = Fopen(file, 1)) >= 0) Fseek(0L, (short)h, 2);
    if (h < 0) h = Fcreate(file, 0);
    if (h < 0) return h;
    sv1 = Fdup(1);
    Fforce(1, (short)h);
    if (have_mint) {
        sv2 = Fdup(2);
        Fforce(2, (short)h);
        if ((nul0 = Fopen("U:\\DEV\\NULL", 0)) >= 0) {
            sv0 = Fdup(0);
            Fforce(0, (short)nul0);
        }
    }
    return h;
}

static void redirect_end(long h)
{
    if (sv1 >= 0) { Fforce(1, (short)sv1); Fclose((short)sv1); sv1 = -1; }
    if (sv2 >= 0) { Fforce(2, (short)sv2); Fclose((short)sv2); sv2 = -1; }
    if (sv0 >= 0) { Fforce(0, (short)sv0); Fclose((short)sv0); sv0 = -1; }
    if (nul0 >= 0) { Fclose((short)nul0); nul0 = -1; }
    if (h >= 0) Fclose((short)h);
}

/* ------------------------------------------------------------ screen handling for single-TOS */
static void full_redraw(void)
{
    short w = 0, h = 0, d;
    wind_get(0, WF_CURRXYWH, &d, &d, &w, &h);
    form_dial(FMD_FINISH, 0, 0, 0, 0, 0, 0, desk.g_x + desk.g_w, desk.g_y + desk.g_h);
    menu_bar(menu, 1);
    (void)w; (void)h;
}

/* ------------------------------------------------------------ starting programs */
static void show_cmd(void)
{
    char line[300];
    int k, n = 0;
    line[0] = 0;
    for (k = 0; k < argc_ && n < 280; k++)
        n += sprintf(line + n, "%s%.*s", k ? " " : "> ", 280 - n, argv_[k]);
    strcat(line, "\n");
    tw_puts(TW_OUT, line);
}

static int launch_aes(const char *prog, int gem, const char *cwd)
{
    SHELW sw;
    char tail[130], *env;
    int r;
    env = make_tail(prog, tail);
    sw.newcmd = (char *)prog;
    sw.psetlimit = sw.prenice = 0;
    sw.defdir = (char *)cwd;
    sw.env = env;
    r = shel_write(SWM_LAUNCHNOW | SW_DEFDIR | (env ? SW_ENVIRON : 0), gem, 1, (void *)&sw, tail);
    free(env);
    if (r == 0) { set_err("The AES could not start %s", prog); return -1; }
    set_msg("Started %s", prog);
    return 0;
}

static int free_slot(void)
{
    int k;
    for (k = 0; k < MAXJOBS; k++) if (!jobs[k].active) return k;
    return -1;
}

static void finish_func(unsigned char flags)
{
    if (flags & F_RESCANS) { read_dir(src); inval_lister(src); desk_changed(lst[src].path); }
    if (flags & F_RESCAND) { read_dir(DST); inval_lister(DST); desk_changed(lst[DST].path); }
}

/*
 * Runs argv_ (already expanded).  Returns 1 if a background job was started
 * (job slot filled in *slot), 0 if finished, -1 on error.
 */
static int launch(int type, int out, unsigned char flags, const char *cwd, int *slot)
{
    char prog[PATHLEN], tail[130], *env;
    long r, h;
    int gem = type == T_GEMAPP;

    run_state = RUN_FAILED;
    if (type == T_SHELL) {
        char line[1024];
        const char *sh = prefs.shell[0] ? prefs.shell : getenv("SHELL");
        if (!sh) { set_err("No shell set - see Prefs > Options or $SHELL"); return -1; }
        if (join_args(0, line, sizeof(line)) < 0) { set_err("Command line too long"); return -1; }
        argc_ = 0; ab_ptr = argbuf;
        add_arg(sh); add_arg("-c"); add_arg(line);
    }
    if (!find_prog(argv_[0], prog)) { set_err("Can't find program %s", argv_[0]); return -1; }

    if (out == O_WINDOW) {
        tw_open(" Output ", TW_OUT);
        if (prefs.clearwin && !jobs_running()) tw_clear(TW_OUT);
        show_cmd();
    }

    /* GEM programs and console programs under a multitasking AES */
    if (multitask && (gem || out == O_CONSOLE)) {
        r = launch_aes(prog, gem, cwd);
        if (r == 0) run_state = RUN_STARTED;   /* the AES runs it: no waiting */
        return (int)r;
    }

    if (cwd) set_dir(cwd);

    if (gem || out == O_CONSOLE) {
        /* single-tasking: hand the whole screen over */
        env = make_tail(prog, tail);
        wind_update(BEG_UPDATE);
        graf_mouse(M_OFF, NULL);
        if (!gem) Cconws("\033E\033e");
        if (gem) { wind_update(END_UPDATE); graf_mouse(M_ON, NULL); }
        r = Pexec(0, prog, tail, env);
        if (!gem) {
            if (flags & F_WAIT) { Cconws("\r\n-- press a key --"); Crawcin(); }
            Cconws("\033f");
            graf_mouse(M_ON, NULL);
            wind_update(END_UPDATE);
        }
        free(env);
        restore_dir();
        full_redraw();
        if (r < 0) { set_err("Can't run %s (error %ld)", prog, r); return -1; }
        set_msg("%s finished, exit code %ld", prog, r);
        run_state = RUN_DONE;
        run_rc = r;
        return 0;
    }

    /* window / file / none: capture the output */
    {
        int k = free_slot();
        JOB *j;
        if (k < 0) { restore_dir(); set_err("Too many programs running"); return -1; }
        j = &jobs[k];
        memset(j, 0, sizeof(*j));
        j->out = out;
        j->flags = flags;
        strcpy(j->prog, prog);
        if (out == O_FILE && prefs.outfile[0]) strcpy(j->tmp, prefs.outfile);
        else { tmp_name(k, j->tmp); j->deltmp = 1; }
        h = redirect_begin(j->tmp, out == O_FILE && prefs.append);
        if (h < 0) { restore_dir(); set_err("Can't create output file %s", j->tmp); return -1; }
        if (out == O_FILE && prefs.append) j->pos = Fseek(0L, (short)h, 1);
        env = make_tail(prog, tail);
        if (have_mint) {
            r = Pexec(PE_ASYNC_LOADGO, prog, tail, env);
            redirect_end(h);
            free(env);
            restore_dir();
            if (r < 0) { set_err("Can't run %s (error %ld)", prog, r); if (j->deltmp) Fdelete(j->tmp); return -1; }
            j->pid = r;
            j->active = 1;
            j->ticket = run_ticket;            /* a script waits for it */
            if (run_ticket) { run_ticket = NULL; run_state = RUN_WAITING; }
            else run_state = RUN_STARTED;
            *slot = k;
            set_msg("Running %s", prog);
            return 1;
        }
        busy(1);
        r = Pexec(0, prog, tail, env);
        busy(0);
        redirect_end(h);
        free(env);
        restore_dir();
        j->active = 1;             /* so jobs_poll() can collect the output once */
        j->pid = 0;
        j->exitcode = r;
        j->ticket = run_ticket;
        run_ticket = NULL;
        *slot = k;
        if (r < 0) set_err("Can't run %s (error %ld)", prog, r);
        else set_msg("%s finished, exit code %ld", prog, r);
        run_state = RUN_DONE;
        run_rc = r < 0 ? RXS_RC_ERROR : r;
        jobs_poll();
        return r < 0 ? -1 : 0;
    }
}

/* ------------------------------------------------------------ jobs */
static void capture(JOB *j, const char *buf, long n)
{
    if (j->caplen + n > CAPMAX) n = CAPMAX - j->caplen;
    if (n <= 0) return;
    if (j->caplen + n + 1 > j->capmax) {
        long m = j->capmax ? j->capmax * 2 : 2048;
        char *c;
        while (m < j->caplen + n + 1) m *= 2;
        if (m > CAPMAX + 1) m = CAPMAX + 1;
        if (!(c = realloc(j->cap, m))) return;
        j->cap = c;
        j->capmax = m;
    }
    memcpy(j->cap + j->caplen, buf, n);
    j->caplen += n;
    j->cap[j->caplen] = 0;
}

static void job_read(JOB *j)
{
    long h, n;
    char buf[1024];
    if (j->out != O_WINDOW && !j->ticket) return;
    if ((h = Fopen(j->tmp, 0)) < 0) return;
    Fseek(j->pos, (short)h, 0);
    while ((n = Fread((short)h, sizeof(buf), buf)) > 0) {
        if (j->out == O_WINDOW) tw_append(TW_OUT, buf, n);
        if (j->ticket) capture(j, buf, n);
        j->pos += n;
    }
    Fclose((short)h);
}

/* the script's answer: the exit code is RC; RESULT is the output */
static void job_answer(JOB *j, long code)
{
    const char *n;
    if (!j->ticket) return;
    while (j->caplen && (j->cap[j->caplen - 1] == '\n' || j->cap[j->caplen - 1] == '\r'))
        j->cap[--j->caplen] = 0;            /* RESULT without the last newline */
    if (code) {
        n = strrchr(j->prog, '\\');
        set_err("%s ended with exit code %ld", n ? n + 1 : j->prog, code);
    }
    if (j->pid > 0)
        port_reply(j->ticket, code, j->cap, j->caplen);
    else {                              /* synchronous: the handler answers */
        run_state = RUN_DONE;
        run_rc = code;
        run_out = j->cap;
        run_outlen = j->caplen;
        j->cap = NULL;
    }
    free(j->cap);
    j->cap = NULL;
    j->caplen = j->capmax = 0;
    j->ticket = NULL;
}

static void job_next(JOB *j, int k);

void jobs_poll(void)
{
    int k;
    for (k = 0; k < MAXJOBS; k++) {
        JOB *j = &jobs[k];
        long r = 0;
        if (!j->active) continue;
        job_read(j);
        if (j->pid > 0) {
            r = Pwaitpid((short)j->pid, 1, NULL);   /* WNOHANG */
            if (r == 0) continue;               /* still running */
            job_read(j);
            if (r > 0) set_msg("%s finished, exit code %d", j->prog, (int)(short)(r & 0xffff));
            job_answer(j, r > 0 ? (long)(short)(r & 0xffff) : RXS_RC_ERROR);
        } else
            job_answer(j, j->exitcode < 0 ? RXS_RC_ERROR : j->exitcode);
        if (j->deltmp) Fdelete(j->tmp);
        j->active = 0;
        if (j->pid <= 0) continue;          /* synchronous run: caller tidies up */
        if (j->names && j->next < j->nnames) { job_next(j, k); continue; }
        free(j->names);
        j->names = NULL;
        finish_func(j->flags);
    }
}

int jobs_running(void)
{
    int k, n = 0;
    for (k = 0; k < MAXJOBS; k++) if (jobs[k].active && jobs[k].pid > 0) n++;
    return n;
}

void jobs_kill(void)
{
    int k;
    for (k = 0; k < MAXJOBS; k++)
        if (jobs[k].active && jobs[k].pid > 0) Pkill((short)jobs[k].pid, 15);
}

/* start the next queued file of an F_EACH background job */
static void job_next(JOB *j, int k)
{
    FUNC f = j->f;
    char sp[PATHLEN], dp[PATHLEN];
    char (*names)[NAMELEN] = j->names;
    int nn = j->nnames, next = j->next, slot = -1, out = j->out;
    unsigned char flags = j->flags;
    (void)k;

    strcpy(sp, j->spath);
    strcpy(dp, j->dpath);
    j->names = NULL;
    while (next < nn) {
        int r;
        if (!expand(f.cmd, sp, dp, &names[next], 1)) break;
        next++;
        r = launch(f.type, out, flags, (flags & F_CDSRC) ? sp : NULL, &slot);
        if (r == 1) {                 /* hand the rest of the queue to the new job */
            JOB *nj = &jobs[slot];
            nj->f = f;
            strcpy(nj->spath, sp);
            strcpy(nj->dpath, dp);
            nj->names = names;
            nj->nnames = nn;
            nj->next = next;
            return;
        }
        if (r < 0) break;
    }
    free(names);
    finish_func(flags);
}

/* ------------------------------------------------------------ entry points */
void run_func(const FUNC *f, int rmb)
{
    int out, n = 0, k, s = src, slot = -1, r;
    char (*names)[NAMELEN] = NULL;
    char sp[PATHLEN], dp[PATHLEN];
    (void)rmb;

    if (f->type == T_NONE) { set_msg("Nothing is assigned to that button"); return; }
    if (f->type == T_INTERNAL) { do_internal(f->cmd, rmb); return; }
    if (!f->cmd[0]) { set_msg("This button has no command yet - Prefs > Edit buttons"); return; }

    out = f->out == O_DEFAULT ? prefs.defout : f->out;
    if (f->type == T_GEMAPP) out = O_CONSOLE;
    strcpy(sp, lst[s].path);
    strcpy(dp, lst[DST].path);
    asked = 0;

    if (uses_files(f->cmd)) {
        int t = nsel(s, NULL, NULL);
        if (!t) { set_msg("No files selected"); return; }
        names = malloc((long)t * NAMELEN);
        if (!names) { set_err("Not enough memory"); return; }
        for (k = 0; k < lst[s].n; k++)
            if (lst[s].ent[k].sel) {
                strcpy(names[n++], lst[s].ent[k].name);
                lst[s].ent[k].sel = 0;
            }
        inval(&L.list[s]);
    }

    if ((f->flags & F_EACH) && n > 1) {
        for (k = 0; k < n; k++) {
            if (!expand(f->cmd, sp, dp, &names[k], 1)) break;
            r = launch(f->type, out, f->flags, (f->flags & F_CDSRC) ? sp : NULL, &slot);
            if (r == 1) {             /* background: queue the rest */
                JOB *j = &jobs[slot];
                j->f = *f;
                strcpy(j->spath, sp);
                strcpy(j->dpath, dp);
                j->names = names;
                j->nnames = n;
                j->next = k + 1;
                return;
            }
            if (r < 0) break;
        }
        free(names);
        finish_func(f->flags);
        return;
    }

    if (expand(f->cmd, sp, dp, names, n)) {
        r = launch(f->type, out, f->flags, (f->flags & F_CDSRC) ? sp : NULL, &slot);
        free(names);
        if (r != 1) finish_func(f->flags);
        return;
    }
    free(names);
}

void run_cmdline(const char *line, int out)
{
    run_line(line, T_PROGRAM, out);
}

/* a command line as a Program or Shell function, {codes} and all */
void run_line(const char *line, int type, int out)
{
    FUNC f;
    if (type == T_PROGRAM && is_internal(line)) { do_internal(line, 0); return; }
    memset(&f, 0, sizeof(f));
    f.type = type;
    f.out = out;
    f.flags = F_CDSRC | F_RESCANS | F_WAIT;
    strncpy(f.cmd, line, CMDLEN - 1);
    run_func(&f, 0);
}

void run_file(const char *path, int askargs)
{
    const char *x = strrchr(path, '.');
    char args[CMDLEN] = "", dir[PATHLEN], *s;
    int gem = 1, slot;

    if (x && (!strcmp(x, ".TOS") || !strcmp(x, ".TTP"))) gem = 0;
    if (askargs || (x && (!strcmp(x, ".TTP") || !strcmp(x, ".GTP")))) {
        if (!dlg_prompt("Parameters", path, args, CMDLEN - 2)) return;
    }
    strcpy(dir, path);
    if ((s = strrchr(dir, '\\')) != NULL) s[1] = 0;

    argc_ = 0;
    ab_ptr = argbuf;
    add_arg(path);
    {   /* split the parameter line */
        char *p = args, tok[CMDLEN];
        while (*p) {
            char *t = tok;
            int q = 0;
            while (*p == ' ') p++;
            if (!*p) break;
            while (*p && (q || *p != ' ')) { if (*p == '"') q = !q; else *t++ = *p; p++; }
            *t = 0;
            add_arg(tok);
        }
    }
    launch(gem ? T_GEMAPP : T_PROGRAM, O_CONSOLE, F_WAIT, dir, &slot);
}
