/* ST-Opus host tests: the few GEM names the core files use (not gemlib). */
#ifndef HOST_GEM_H
#define HOST_GEM_H
typedef struct { short g_x, g_y, g_w, g_h; } GRECT;
typedef struct object { short ob_next; } OBJECT;
typedef struct { char *newcmd; long psetlimit, prenice; char *defdir; char *env; } SHELW;
typedef struct mfstr { short x; } MFORM;
extern short gl_apid, aes_global[16];
#define _AESversion (aes_global[0])
#define BEG_UPDATE 1
#define END_UPDATE 0
#define BEG_MCTRL 3
#define END_MCTRL 2
#define ARROW 0
#define BUSYBEE 2
#define FLAT_HAND 4
#define M_OFF 256
#define M_ON 257
#define FMD_FINISH 3
#define WF_TOP 10
#define WF_CURRXYWH 5
#define SWM_LAUNCHNOW 1
#define SW_DEFDIR 0x400
#define SW_ENVIRON 0x800
#define MU_KEYBD 1
#define MU_TIMER 32
short wind_update(short m);
short wind_set(short h, short f, short a, short b, short c, short d);
short wind_get(short h, short f, short *a, short *b, short *c, short *d);
short shel_write(short m, short g, short c, void *a, const void *b);
short menu_bar(OBJECT *t, short m);
short graf_mouse(short m, const MFORM *f);
short graf_mkstate(short *x, short *y, short *b, short *k);
short form_dial(short f, short a, short b, short c, short d, short e, short g, short h, short i);
short form_alert(short d, const char *s);
short evnt_timer(unsigned long ms);
#endif
