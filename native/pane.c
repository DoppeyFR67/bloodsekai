// The PC's window, played on the Mac: so that everything of the PC's program except win.c can be tried here (tools/rehearse.sh). Shows nothing, says what it was told.
// FAR_SICK=1: the decoder breaks at the fiftieth picture and has to get well again. FAR_SECONDS: when the window is closed.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "far.h"
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t more = PTHREAD_COND_INITIALIZER; static WinEvent list[256]; static unsigned head, count, pictures, keys, skipped; static time_t end;
static void put(WinEvent e) { pthread_mutex_lock(&lock); if (count < 256) list[(head + count++) % 256] = e; pthread_cond_signal(&more); pthread_mutex_unlock(&lock); }
int32_t win_open(const uint8_t *t, size_t n, uint32_t full) { (void)full; fprintf(stderr, "[%.*s]\n", (int)n, t); end = time(NULL) + atoi(getenv("FAR_SECONDS") ?: "5"); return 1; }
int32_t win_video(uint32_t w, uint32_t h, uint32_t hz) { fprintf(stderr, "[video %ux%u %u Hz]\n", w, h, hz); put((WinEvent){ .kind = WIN_MOVE, .x = .4f, .y = .3f }); put((WinEvent){ .kind = WIN_KEY, .a = 0x2A, .b = 1 }); return 1; }
int32_t win_show(const uint8_t *d, size_t n, uint32_t key, uint32_t seq) { int start = n > 4 && !memcmp(d, "\0\0\0\1", 4); pictures++; keys += key; put((WinEvent){ .kind = WIN_ACK, .a = seq }); if (!start) { fprintf(stderr, "[not a picture]\n"); return -1; } return pictures == 50 && getenv("FAR_SICK") ? -1 : 1; }
void win_skip(uint32_t seq) { skipped++; put((WinEvent){ .kind = WIN_ACK, .a = seq }); }
int32_t win_cursor(const uint8_t *p, size_t n, uint32_t w, uint32_t h, int32_t x, int32_t y) { (void)p; fprintf(stderr, "[pointer %ux%u, tip %d,%d, %s]\n", w, h, x, y, n == (size_t)w * h * 4 ? "whole" : "WRONG SIZE"); return 1; }
int32_t win_event(WinEvent *out, uint32_t wait) { if (time(NULL) >= end) { fprintf(stderr, "[closed: %u pictures, %u key, %u skipped]\n", pictures, keys, skipped); return -1; } struct timespec t = { wait / 1000, wait % 1000 * 1000000L }; pthread_mutex_lock(&lock); if (!count) pthread_cond_timedwait_relative_np(&more, &lock, &t); int r = 0; if (count) { *out = list[head]; head = (head + 1) % 256; count--; r = 1; } pthread_mutex_unlock(&lock); return r; }
void win_drop(void) { pthread_mutex_lock(&lock); count = 0; pthread_mutex_unlock(&lock); }
void win_say(const uint8_t *t, size_t n) { fprintf(stderr, "[%.*s]\n", (int)n, t); }
