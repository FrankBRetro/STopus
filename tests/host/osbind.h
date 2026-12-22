/* ST-Opus host tests: GEMDOS calls, done in tests/HOST.C over POSIX */
#ifndef STUB_OSBIND
#define STUB_OSBIND
typedef struct _dta { char dta_buf[21]; char dta_attribute; unsigned short dta_time; unsigned short dta_date; long dta_size; char dta_name[14]; } _DTA;
typedef struct { unsigned long b_free, b_total, b_secsiz, b_clsiz; } _DISKINFO;
typedef struct { unsigned short time; unsigned short date; } _DOSTIME;
#define FA_RDONLY 0x01
#define FA_HIDDEN 0x02
#define FA_SYSTEM 0x04
#define FA_LABEL 0x08
#define FA_DIR 0x10
#define FA_CHANGED 0x20
#define PE_ASYNC_LOADGO 100
long Fsfirst(const char *, short); long Fsnext(void); _DTA *Fgetdta(void); void Fsetdta(_DTA *);
long Dfree(_DISKINFO *, short); short Dgetdrv(void); long Dsetdrv(short); long Dgetpath(char *, short); long Dsetpath(const char *);
long Drvmap(void); long Fopen(const char *, short); long Fcreate(const char *, short); long Fclose(short);
long Fread(short, long, void *); long Fwrite(short, long, const void *); long Fseek(long, short, short);
long Fdelete(const char *); long Frename(short, const char *, const char *); long Fattrib(const char *, short, short);
long Fdatime(_DOSTIME *, short, short); long Dcreate(const char *); long Ddelete(const char *);
long Pexec(short, const char *, const void *, const void *); long Fdup(short); long Fforce(short, short);
void *Malloc(long); void *Mxalloc(long, short); long Mfree(void *);
unsigned short Tgetdate(void); unsigned short Tgettime(void);
long Cconws(const char *); long Crawcin(void); short Bcostat(short);
#endif
