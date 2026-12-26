// The whole border between Blood and the two operating systems. mac.m has the far_ functions, win.c the win_ ones.
#pragma once
#include <stddef.h>
#include <stdint.h>
enum { FAR_NOTHING = 0, FAR_FRAME = 1, FAR_CURSOR = 2, FAR_PONG = 3 };
typedef struct {
    uint32_t kind, key, seq, size;     // size: bytes written into the buffer
    uint64_t at;                       // microseconds on the Mac's clock: when macOS handed over the picture; for FAR_PONG what the other side had sent
    uint32_t width, height;            // of the pointer's picture
    int32_t hot_x, hot_y;
} FarPacket;
// ---- Mac
uint64_t far_now(void);                // microseconds
int32_t far_allowed(void);             // 1 may record the screen, 2 may move mouse and type
int32_t far_ask(void);                 // lets macOS ask for what is missing
uint32_t far_plug(uint32_t wide, uint32_t high, uint32_t hz);   // a screen of its own, the Mac's desktop moves onto it; 0 if macOS refuses
void far_unplug(void);
int32_t far_start(uint32_t wide, uint32_t high, uint32_t mbit);
void far_stop(void);                   // far_next then gives -1
int32_t far_next(uint8_t *out, size_t n, FarPacket *p, uint32_t wait_ms);   // 1 something, 0 nothing in time, -1 over
void far_ack(uint32_t seq);            // the other side has shown this picture
void far_want_key(void);
void far_pong(uint64_t at);
void far_mouse(uint32_t type, float x, float y, uint32_t button, uint32_t clicks, uint64_t flags);   // x, y: 0 to 1 over the screen
void far_wheel(int32_t dx, int32_t dy, uint32_t smooth, uint64_t flags);
void far_press(uint32_t code, uint32_t down, uint32_t repeat, uint64_t flags);
// ---- Windows
enum { WIN_MOVE = 16, WIN_BUTTON = 17, WIN_WHEEL = 18, WIN_KEY = 19, WIN_RELEASE = 20, WIN_ACK = 21, WIN_PING = 22, WIN_WANT_KEY = 23 };
typedef struct { uint32_t kind; float x, y; uint32_t a, b, c; int32_t dx, dy; uint64_t at; } WinEvent;
int32_t win_open(const uint8_t *title, size_t n, uint32_t fullscreen);
int32_t win_video(uint32_t wide, uint32_t high, uint32_t hz);
int32_t win_show(const uint8_t *data, size_t n, uint32_t key, uint32_t seq);   // 1 shown, 0 nothing came out, -1 broken: ask for a new start
int32_t win_cursor(const uint8_t *rgba, size_t n, uint32_t w, uint32_t h, int32_t hot_x, int32_t hot_y);
int32_t win_event(WinEvent *out, uint32_t wait_ms);    // 1 event, 0 nothing in time, -1 the window was closed
void win_skip(uint32_t seq);            // a picture that is not shown, so that the Mac does not wait for it
void win_drop(void);                   // forget what is waiting (a new connection starts clean)
void win_say(const uint8_t *text, size_t n);           // title of the window
