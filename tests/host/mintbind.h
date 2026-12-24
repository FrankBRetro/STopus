/* ST-Opus host tests: MiNT calls, in tests/HOST.C */
#ifndef HOST_MINTBIND
#define HOST_MINTBIND
long Pwaitpid(short, short, long *); long Pkill(short, short);
long Dpathconf(const char *, short); long Dopendir(const char *, short); long Dreaddir(short, long, char *);
long Dclosedir(long); long Fxattr(short, const char *, void *);
#endif
