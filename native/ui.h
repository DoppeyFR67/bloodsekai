// What Bloodsekai draws itself on the PC: the bar with the Mac's screens, the overview, the words when there is no Mac. ui.cpp draws (Direct2D), win.c decides.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/// What is under the pointer. UI_VIDEO belongs to the Mac.
enum { UI_VIDEO = 0, UI_BAR, UI_BACK, UI_HOME, UI_FULL, UI_MIN, UI_MAX, UI_CLOSE, UI_PC_KEYS, UI_MAC_KEYS, UI_STATS, UI_NEW, UI_TAB = 100, UI_CARD = 200 };
#define UI_SCREENS 12
typedef struct { uint32_t id, wide, high, hz, marks; WCHAR name[64]; } UiScreen;   // marks: 1 the main one, 2 the extra one
typedef struct {
    int link;                          // 0 looking for the Mac, 1 there, 2 something has to be done first
    WCHAR text[160], hint[260], mac[80];
    UiScreen list[UI_SCREENS]; int n; uint32_t current;   // current: 0 until there is a picture
    int home, full, zoomed, bar, near_top, hover, down, mac_keys, stats, fps, mbit; float scale;
} UiState;
int ui_page(const UiState *s);         // does the overview (or the words) cover the picture?
int ui_top(const UiState *s);          // height of the bar when it has a place of its own
int ui_at(const UiState *s, int w, int h, int x, int y);
int ui_start(ID3D11Device *dev);
void ui_lost(void);                    // before the pictures of the window change their size
void ui_bind(IDXGISwapChain1 *chain);
void ui_shot(uint32_t id, uint32_t w, uint32_t h, const uint8_t *bgra);
int ui_draw(const UiState *s, int w, int h);   // 1 while something still moves
#ifdef __cplusplus
}
#endif
