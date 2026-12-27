// Paper 3DS - downloads one of our own games from GitHub over HTTPS (used by the Games tab)
#ifndef DL_H
#define DL_H
#include <stdint.h>
enum { DL_IDLE, DL_CONNECT, DL_GET, DL_FINISH, DL_DONE, DL_ERROR };
extern volatile int dl_state, dl_got, dl_size, dl_stop;
extern char dl_err[64];
void dl_roots(const void *data, unsigned size);              // data/roots.bin
int  dl_run(const char *url, uint64_t title);                // blocking, run it on a thread. 1 = installed
// provided by the platform
int  sink_open(int size);                                    // 1 ok, 0 failed (fills dl_err)
int  sink_write(const void *d, int n, int off);
int  sink_close(int keep);                                   // keep = 0 throws everything away
int  plat_random(unsigned char *o, unsigned n);
#endif
