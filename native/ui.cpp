// The bar, the overview and the words, drawn over the picture with Direct2D on the same graphics card. No state of its own except what moves and the small pictures.
// ui_at and ui_draw go by the same plan, so a button is always where it is drawn.
#include "ui.h"
#include <d2d1_1.h>
#include <dwrite.h>
#include <math.h>
#include <stdio.h>
typedef D2D1_RECT_F Rect; typedef D2D1_COLOR_F Color;
static Color rgb(unsigned c, float a = 1) { return D2D1::ColorF(c, a); }
static const unsigned INK = 0xF3F4F7, SOFT = 0x9BA1AF, DARK = 0x0F1014, PANEL = 0x1A1C22, RAISED = 0x282B34, RED = 0xFF5263;
static const float BAR = 44;

// ---- where everything is
struct Box { int id; Rect r; };
struct Plan { Box box[2 * UI_SCREENS + 16]; int n; Rect head, sub, keys, foot; float s; };
static Rect rect(float x, float y, float w, float h) { return D2D1::RectF(x, y, x + w, y + h); }
static bool in(const Rect &r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
static void add(Plan &p, int id, Rect r) { if (p.n < (int)ARRAYSIZE(p.box)) p.box[p.n++] = { id, r }; }
static bool extra(const UiState *s) { for (int i = 0; i < s->n; i++) if (s->list[i].marks & 2) return true; return false; }
int ui_page(const UiState *s) { return s->home || s->link != 1 || !s->current; }
int ui_top(const UiState *s) { return s->full ? 0 : (int)(BAR * s->scale); }
static Plan plan(const UiState *s, float w, float h) {
    Plan p = {}; float k = p.s = s->scale; bool page = ui_page(s); float b = BAR * k, x = w;
    if (page && s->link == 1 && s->n) {
        int cards = s->n; float top = b + 28 * k, more = extra(s) ? 0 : 72 * k, foot = 92 * k + more, gap = 20 * k, room = fminf(w - 64 * k, 1240 * k), high = h - top - 84 * k - foot; float cw = 0; int cols = 1;
        // As many next to each other as makes them largest.
        for (int c = 1; c <= cards; c++) { int rows = (cards + c - 1) / c; float by_w = (room - gap * (c - 1)) / c, by_h = ((high - gap * (rows - 1)) / rows - 56 * k) * 16 / 9, z = fminf(fminf(by_w, by_h), 560 * k); if (z >= cw) { cw = z; cols = c; } }
        cw = fmaxf(cw, 90 * k); float ch = cw * 9 / 16 + 56 * k; int rows = (cards + cols - 1) / cols; float all = rows * ch + (rows - 1) * gap, y0 = top + 84 * k + fmaxf(0, (high - all) * .42f); p.head = rect(32 * k, y0 - 84 * k, w - 64 * k, 38 * k); p.sub = rect(32 * k, y0 - 46 * k, w - 64 * k, 24 * k);
        for (int i = 0; i < cards; i++) { int row = i / cols, in_row = row == rows - 1 ? cards - row * cols : cols; float x0 = (w - in_row * cw - (in_row - 1) * gap) / 2; add(p, UI_CARD + i, rect(x0 + (i % cols) * (cw + gap), y0 + row * (ch + gap), cw, ch)); }
        if (more > 0) add(p, UI_NEW, rect(w / 2 - 190 * k, y0 + all + 20 * k, 380 * k, 52 * k));
        float ky = h - 76 * k, kw = 168 * k, sw = 112 * k, total = 2 * kw + 16 * k + sw, kx = (w - total) / 2; p.keys = rect(kx, ky, 2 * kw, 34 * k); add(p, UI_PC_KEYS, rect(kx, ky, kw, 34 * k)); add(p, UI_MAC_KEYS, rect(kx + kw, ky, kw, 34 * k)); add(p, UI_STATS, rect(kx + 2 * kw + 16 * k, ky, sw, 34 * k)); p.foot = rect(16 * k, h - 34 * k, w - 32 * k, 22 * k);
    }
    if (!s->full || s->bar || page) {
        const int own[] = { UI_CLOSE, UI_MAX, UI_MIN, UI_FULL }; for (int id : own) { if (id == UI_MAX && s->full) continue; x -= 46 * k; add(p, id, rect(x, 0, 46 * k, b)); }
        if (s->link == 1 && s->n) {
            float x0 = 10 * k, hw = w > 900 * k ? 124 * k : 38 * k; add(p, UI_HOME, rect(x0, 6 * k, hw, b - 12 * k)); x0 += hw + 14 * k; float room = x - x0 - (s->stats ? 150 : 40) * k, tw = fminf(178 * k, room / s->n - 4 * k);
            if (tw > 30 * k) for (int i = 0; i < s->n; i++) add(p, UI_TAB + i, rect(x0 + i * (tw + 4 * k), 6 * k, tw, b - 12 * k));
        }
    }
    return p;
}
int ui_at(const UiState *s, int w, int h, int x, int y) {
    Plan p = plan(s, (float)w, (float)h); for (int i = p.n; i--;) if (in(p.box[i].r, (float)x, (float)y)) return p.box[i].id;
    if (y < BAR * s->scale && (!s->full || s->bar || ui_page(s))) return UI_BAR; return ui_page(s) ? UI_BACK : UI_VIDEO;
}

// ---- the brushes
template <class T> static void drop(T *&p) { if (p) p->Release(); p = nullptr; }
static ID2D1DeviceContext *dc; static ID2D1Bitmap1 *target; static ID2D1SolidColorBrush *brush; static IDWriteFactory *words; static ID2D1Factory1 *factory;
struct Shot { uint32_t id; ID2D1Bitmap *b; }; static Shot shots[UI_SCREENS];
struct Font { float size; int weight, align, icon; IDWriteTextFormat *f; }; static Font fonts[24]; static int font_n;
int ui_start(ID3D11Device *dev) {
    ID2D1Device *d = nullptr; IDXGIDevice *g = nullptr; bool ok = SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&g)) && SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), nullptr, (void **)&factory)) && SUCCEEDED(factory->CreateDevice(g, &d)) && SUCCEEDED(d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc))
        && SUCCEEDED(dc->CreateSolidColorBrush(rgb(INK), &brush)) && SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&words)); drop(d); drop(g); return ok;
}
void ui_lost(void) { if (dc) dc->SetTarget(nullptr); drop(target); }
void ui_bind(IDXGISwapChain1 *chain) {
    if (!dc) return; IDXGISurface *f = nullptr; if (FAILED(chain->GetBuffer(0, __uuidof(IDXGISurface), (void **)&f))) return; D2D1_BITMAP_PROPERTIES1 p = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    if (SUCCEEDED(dc->CreateBitmapFromDxgiSurface(f, &p, &target))) dc->SetTarget(target); drop(f);
}
void ui_shot(uint32_t id, uint32_t w, uint32_t h, const uint8_t *px) {
    if (!dc) return; Shot *to = nullptr; for (Shot &s : shots) if (s.b && s.id == id) to = &s; if (!to) for (Shot &s : shots) if (!s.b) to = &s; if (!to) to = &shots[0]; D2D1_SIZE_U z = { w, h };
    if (to->b && (to->id != id || to->b->GetPixelSize().width != w || to->b->GetPixelSize().height != h)) drop(to->b); to->id = id; if (to->b) { to->b->CopyFromMemory(nullptr, px, w * 4); return; }
    dc->CreateBitmap(z, px, w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96), &to->b);
}
static void fill(Rect r, float round, Color c) { brush->SetColor(c); if (round > 0) dc->FillRoundedRectangle(D2D1::RoundedRect(r, round, round), brush); else dc->FillRectangle(r, brush); }
static void line(Rect r, float round, Color c, float wide) { brush->SetColor(c); float i = wide / 2; r.left += i; r.top += i; r.right -= i; r.bottom -= i; dc->DrawRoundedRectangle(D2D1::RoundedRect(r, round, round), brush, wide); }
static IDWriteTextFormat *font(float size, int weight, int align, int icon) {
    for (int i = 0; i < font_n; i++) { Font &f = fonts[i]; if (f.size == size && f.weight == weight && f.align == align && f.icon == icon) return f.f; }
    if (font_n == (int)ARRAYSIZE(fonts)) { for (Font &f : fonts) drop(f.f); font_n = 0; } IDWriteTextFormat *t = nullptr; if (FAILED(words->CreateTextFormat(icon ? L"Segoe Fluent Icons" : L"Segoe UI Variable Text", nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &t))) return nullptr;
    t->SetTextAlignment((DWRITE_TEXT_ALIGNMENT)align); t->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); t->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); IDWriteInlineObject *dots = nullptr; DWRITE_TRIMMING cut = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 }; if (!icon && SUCCEEDED(words->CreateEllipsisTrimmingSign(t, &dots))) { t->SetTrimming(&cut, dots); drop(dots); }
    fonts[font_n++] = { size, weight, align, icon, t }; return t;
}
enum { LEFT = DWRITE_TEXT_ALIGNMENT_LEADING, RIGHT = DWRITE_TEXT_ALIGNMENT_TRAILING, MID = DWRITE_TEXT_ALIGNMENT_CENTER };
static void text(const WCHAR *t, Rect r, float size, int weight, Color c, int align = LEFT) { IDWriteTextFormat *f = font(size, weight, align, 0); if (!f) return; brush->SetColor(c); dc->DrawText(t, (UINT32)wcslen(t), f, r, brush, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
static void icon(WCHAR g, Rect r, float size, Color c) { IDWriteTextFormat *f = font(size, 400, MID, 1); if (!f) return; brush->SetColor(c); dc->DrawText(&g, 1, f, r, brush); }

// ---- what one sees
static double now(void) { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart / f.QuadPart; }
/// Goes softly to where it should be, the same on every screen however many pictures it makes.
static bool ease(float &v, float to, float dt) { v += (to - v) * (1 - expf(-dt * 16)); if (fabsf(to - v) < .004f) v = to; return v != to; }
static void dot(float x, float y, float r, Color c) { brush->SetColor(c); dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), brush); }
static void card(const UiState *s, const Box &b, float a, float k) {
    Rect r = b.r; bool hot = s->hover == b.id; float cap = 56 * k, round = 12 * k; if (hot && s->down == b.id) { r.left += k; r.top += k; r.right -= k; r.bottom -= k; }
    if (b.id == UI_NEW) {
        fill(r, round, rgb(hot ? RAISED : PANEL, a)); line(r, round, rgb(hot ? SOFT : RAISED, a), 1.5f * k); icon(0xE710, { r.left + 8 * k, r.top, r.left + 52 * k, r.bottom }, 16 * k, rgb(hot ? INK : SOFT, a));
        text(L"Add an extra screen", { r.left + 54 * k, r.top, r.left + 210 * k, r.bottom }, 14 * k, 600, rgb(INK, a)); text(L"4K, only for this PC", { r.left + 210 * k, r.top, r.right - 18 * k, r.bottom }, 12.5f * k, 400, rgb(SOFT, a), RIGHT); return;
    }
    const UiScreen &z = s->list[b.id - UI_CARD]; bool mine = z.id == s->current; fill(r, round, rgb(hot ? RAISED : PANEL, a)); Rect t = { r.left + 6 * k, r.top + 6 * k, r.right - 6 * k, r.bottom - cap }; fill(t, 8 * k, rgb(DARK, a));
    ID2D1Bitmap *bm = nullptr; for (Shot &q : shots) if (q.b && q.id == z.id) bm = q.b; if (bm) {
        ID2D1BitmapBrush *bb = nullptr; D2D1_SIZE_F q = bm->GetSize(); float f = fminf((t.right - t.left) / q.width, (t.bottom - t.top) / q.height), bw = q.width * f, bh = q.height * f; Rect to = rect((t.left + t.right - bw) / 2, (t.top + t.bottom - bh) / 2, bw, bh);
        if (SUCCEEDED(dc->CreateBitmapBrush(bm, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR), D2D1::BrushProperties(a, D2D1::Matrix3x2F::Scale(f, f) * D2D1::Matrix3x2F::Translation(to.left, to.top)), &bb))) { dc->FillRoundedRectangle(D2D1::RoundedRect(to, 8 * k, 8 * k), bb); drop(bb); }
    } else icon(0xE7F4, t, 26 * k, rgb(SOFT, a * .6f));
    if (mine) line(r, round, rgb(RED, a), 2 * k); else if (hot) line(r, round, rgb(SOFT, a * .7f), 1.5f * k);
    WCHAR about[96]; swprintf(about, 96, L"%u \u00D7 %u  \u00B7  %u Hz%ls", z.wide, z.high, z.hz, z.marks & 1 ? L"  \u00B7  main screen" : z.marks & 2 ? L"  \u00B7  goes when you leave" : L""); float y = r.bottom - cap, tw = r.right - r.left - 28 * k;
    text(z.name, rect(r.left + 14 * k, y + 7 * k, tw - (mine ? 64 * k : 0), 22 * k), 15 * k, 600, rgb(INK, a)); text(about, rect(r.left + 14 * k, y + 28 * k, tw, 20 * k), 12.5f * k, 400, rgb(SOFT, a)); if (mine) text(L"Showing", rect(r.right - 80 * k, y + 7 * k, 66 * k, 22 * k), 12.5f * k, 600, rgb(RED, a), RIGHT);
}
static void choice(const UiState *s, const Box &b, const WCHAR *t, bool on, float a, float k) { bool hot = s->hover == b.id; if (on || hot) fill(b.r, 8 * k, rgb(RAISED, on ? a : a * .5f)); text(t, b.r, 13 * k, on ? 600 : 400, rgb(on || hot ? INK : SOFT, a), MID); }
int ui_draw(const UiState *s, int wide, int high) {
    if (!dc || !target) return 0; static float page, bar, pill; static double last; static int began; double t = now(); float dt = began ? (float)fmin(.05, t - last) : 0; last = t; float w = (float)wide, h = (float)high, k = s->scale; bool covered = ui_page(s) != 0; if (!began) { began = 1; page = covered; }
    bool moves = ease(page, covered, dt); moves |= ease(bar, !s->full || s->bar || covered, dt); moves |= ease(pill, s->full && s->near_top && !s->bar && !covered, dt); if (!s->full) bar = 1; if (page <= 0 && bar <= 0 && pill <= 0) return moves;
    Plan p = plan(s, w, h); dc->BeginDraw(); dc->SetTransform(D2D1::Matrix3x2F::Identity());
    if (page > 0) {
        fill(rect(0, 0, w, h), 0, rgb(DARK, s->current && s->link == 1 ? page : 1));
        if (covered && s->link == 1 && s->n) {
            float a = page; text(L"Which screen?", p.head, 28 * k, 600, rgb(INK, a), MID); WCHAR sub[160]; swprintf(sub, 160, L"Live from %ls", s->mac); text(sub, p.sub, 14 * k, 400, rgb(SOFT, a), MID); fill({ p.keys.left - 4 * k, p.keys.top - 4 * k, p.keys.right + 4 * k, p.keys.bottom + 4 * k }, 11 * k, rgb(PANEL, a));
            for (int i = 0; i < p.n; i++) { const Box &b = p.box[i]; if (b.id >= UI_CARD || b.id == UI_NEW) card(s, b, a, k); else if (b.id == UI_PC_KEYS) choice(s, b, L"Ctrl works as Cmd", !s->mac_keys, a, k); else if (b.id == UI_MAC_KEYS) choice(s, b, L"Win works as Cmd", s->mac_keys, a, k); else if (b.id == UI_STATS) { fill({ b.r.left, b.r.top - 4 * k, b.r.right, b.r.bottom + 4 * k }, 11 * k, rgb(PANEL, a)); choice(s, b, s->stats ? L"Hide fps" : L"Show fps", false, a, k); } }
            text(L"Win+Space: Spotlight    Alt+Tab: Mac apps    Ctrl+Alt+Shift with 1-9: screen, S: this page, F: full screen, Z: keys stay on the PC, Q: quit", p.foot, 12 * k, 400, rgb(SOFT, a * .9f), MID);
        } else if (covered) {
            float cy = h * .46f; if (s->link != 2) { for (int i = 0; i < 8; i++) { float g = i * .7854f; int on = (int)(t * 10) % 8; dot(w / 2 + cosf(g) * 15 * k, cy - 62 * k + sinf(g) * 15 * k, 2.6f * k, rgb(RED, page * (.15f + .85f * (float)((i - on + 8) % 8 == 0 ? 1 : ((i - on + 8) % 8) / 8.f)))); } moves = true; } else icon(0xE7BA, rect(0, cy - 84 * k, w, 44 * k), 30 * k, rgb(RED, page));
            const WCHAR *head = s->link == 1 ? L"Opening the picture" : s->text; text(head, rect(24 * k, cy - 26 * k, w - 48 * k, 34 * k), 22 * k, 600, rgb(INK, page), MID); if (s->link != 1) text(s->hint, rect(24 * k, cy + 12 * k, w - 48 * k, 24 * k), 14 * k, 400, rgb(SOFT, page), MID);
        }
    }
    if (bar > 0) {
        float b = BAR * k; dc->SetTransform(D2D1::Matrix3x2F::Translation(0, -(1 - bar) * b)); fill(rect(0, 0, w, b), 0, rgb(0x15161B)); fill(rect(0, b - 1, w, 1), 0, rgb(RAISED)); UiState o = *s; o.bar = 1; Plan q = plan(&o, w, h); float right = w;
        for (int i = 0; i < q.n; i++) {
            const Box &x = q.box[i]; bool hot = s->hover == x.id, down = hot && s->down == x.id; if (x.id >= UI_MIN && x.id <= UI_CLOSE || x.id == UI_FULL) {
                right = fminf(right, x.r.left); if (hot) fill(x.r, 0, x.id == UI_CLOSE ? rgb(0xE5323F, down ? .8f : 1) : rgb(RAISED, down ? .7f : 1)); icon(x.id == UI_CLOSE ? 0xE8BB : x.id == UI_MIN ? 0xE921 : x.id == UI_MAX ? (s->zoomed ? 0xE923 : 0xE922) : s->full ? 0xE73F : 0xE740, x.r, (x.id == UI_FULL ? 13 : 10) * k, rgb(INK));
            } else if (x.id == UI_HOME) { fill(x.r, 8 * k, rgb(hot || s->home ? RAISED : PANEL)); bool words_ = x.r.right - x.r.left > 60 * k; icon(0xE7C4, rect(x.r.left, x.r.top, 38 * k, x.r.bottom - x.r.top), 14 * k, rgb(INK)); if (words_) text(L"All screens", { x.r.left + 36 * k, x.r.top, x.r.right - 6 * k, x.r.bottom }, 13 * k, 600, rgb(INK));
            } else if (x.id >= UI_TAB && x.id < UI_CARD) { const UiScreen &z = s->list[x.id - UI_TAB]; bool on = z.id == s->current; if (on || hot) fill(x.r, 8 * k, rgb(RAISED, on ? 1 : .5f)); if (on) dot(x.r.left + 14 * k, (x.r.top + x.r.bottom) / 2, 3 * k, rgb(RED)); text(z.name, { x.r.left + (on ? 25 : 14) * k, x.r.top, x.r.right - 8 * k, x.r.bottom }, 13 * k, on ? 600 : 400, rgb(on || hot ? INK : SOFT)); }
        }
        if (s->link != 1) text(L"Bloodsekai", rect(16 * k, 0, 200 * k, b), 13 * k, 600, rgb(INK)); else if (s->stats && s->current) { WCHAR f[64]; swprintf(f, 64, L"%d fps  \u00B7  %d Mbit/s", s->fps, s->mbit); text(f, rect(right - 158 * k, 0, 146 * k, b), 12.5f * k, 400, rgb(SOFT), RIGHT); } dc->SetTransform(D2D1::Matrix3x2F::Identity());
    }
    if (pill > 0) fill(rect(w / 2 - 60 * k, 0, 120 * k, 5 * k), 2.5f * k, rgb(RED, pill * .95f));
    if (dc->EndDraw() == D2DERR_RECREATE_TARGET) ui_lost(); return moves;
}
