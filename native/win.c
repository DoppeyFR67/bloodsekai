// The PC's side: a window, the graphics card's video decoder (Media Foundation), pictures on the screen the moment they are ready (Direct3D 11, tearing allowed), mouse and keys of this window.
// Two threads: `ui` owns the window and its messages; whoever calls win_show decodes and draws. What the hands do waits in a small list until win_event takes it.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define CINTERFACE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "far.h"
#define DROP(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)

// ---- what the hands did
#define ROOM 1024
static CRITICAL_SECTION lock, gfx; static CONDITION_VARIABLE some; static WinEvent list[ROOM]; static unsigned head, count; static int closed;
static void put(WinEvent e) {
    EnterCriticalSection(&lock); WinEvent *last = count ? &list[(head + count - 1) % ROOM] : NULL;
    if (e.kind == WIN_MOVE && last && last->kind == WIN_MOVE) *last = e;   // (only the newest place counts)
    else if (count < ROOM) list[(head + count++) % ROOM] = e;
    LeaveCriticalSection(&lock); WakeConditionVariable(&some);
}
int32_t win_event(WinEvent *out, uint32_t wait_ms) {
    EnterCriticalSection(&lock); if (!count && !closed) SleepConditionVariableCS(&some, &lock, wait_ms); int r = 0;
    if (count) { *out = list[head]; head = (head + 1) % ROOM; count--; r = 1; } else if (closed) r = -1; LeaveCriticalSection(&lock); return r;
}
void win_skip(uint32_t seq) { put((WinEvent){ .kind = WIN_ACK, .a = seq }); }
void win_drop(void) { EnterCriticalSection(&lock); count = 0; LeaveCriticalSection(&lock); }

// ---- the window
static HWND win; static HCURSOR pointer; static int hold = 1, full, width, height, vw = 3840, vh = 2160; static RECT before; static BYTE down[512]; static HHOOK hook; static HANDLE ready; static int resized;
static void let_go(void) { memset(down, 0, sizeof down); put((WinEvent){ .kind = WIN_RELEASE }); }
/// Where in the window the picture is: as large as fits, black around it.
static RECT place(void) { int w = width, h = height; if (w * (long long)vh > (long long)h * vw) w = (int)((long long)h * vw / vh); else h = (int)((long long)w * vh / vw); RECT r = { (width - w) / 2, (height - h) / 2, (width - w) / 2 + w, (height - h) / 2 + h }; return r; }
static WinEvent at(uint32_t kind, int x, int y) { RECT r = place(); float fx = (x - r.left + .5f) / max(1, r.right - r.left), fy = (y - r.top + .5f) / max(1, r.bottom - r.top); return (WinEvent){ .kind = kind, .x = min(1, max(0, fx)), .y = min(1, max(0, fy)) }; }
static void fill(int on) {
    if (on == full) return; full = on;
    if (on) { GetWindowRect(win, &before); MONITORINFO m = { sizeof m }; GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m); SetWindowLongPtrW(win, GWL_STYLE, WS_POPUP | WS_VISIBLE); SetWindowPos(win, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED); }
    else { SetWindowLongPtrW(win, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE); SetWindowPos(win, HWND_TOP, before.left, before.top, before.right - before.left, before.bottom - before.top, SWP_FRAMECHANGED); }
}
/// Every key while the window is in front, also those Windows would keep (Windows key, Alt+Tab). Ctrl+Alt+Shift with F: window or whole screen, Z: keys and mouse stay here until one clicks into the picture, Q: the end.
static LRESULT CALLBACK keys(int code, WPARAM w, LPARAM l) {
    if (code != HC_ACTION || !hold || GetForegroundWindow() != win) return CallNextHookEx(NULL, code, w, l);
    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)l; int on = w == WM_KEYDOWN || w == WM_SYSKEYDOWN; if (k->scanCode == 0x21D) return 1;   // (the Ctrl that Windows makes up for AltGr)
    uint32_t scan = (k->scanCode & 0xFF) | (k->flags & LLKHF_EXTENDED ? 0xE000 : 0); if (scan == 0xE036) scan = 0x36; /* (Windows calls the right Shift an extended key, no other place does) */ int i = (scan & 0xFF) | (scan & 0xE000 ? 256 : 0); int ctrl = down[0x1D] | down[0x11D], alt = down[0x38] | down[0x138], shift = down[0x2A] | down[0x36];
    if (on && ctrl && alt && shift && (k->vkCode == 'F' || k->vkCode == 'Z' || k->vkCode == 'Q')) { let_go(); if (k->vkCode == 'F') PostMessageW(win, WM_APP + 1, 0, 0); else if (k->vkCode == 'Q') PostMessageW(win, WM_CLOSE, 0, 0); else hold = 0; return 1; }
    int again = on && down[i]; if (!on && !down[i]) return CallNextHookEx(NULL, code, w, l);   // (pressed before the window was in front: Windows gets the end of it)
    down[i] = (BYTE)on; put((WinEvent){ .kind = WIN_KEY, .a = scan, .b = on, .c = again }); return 1;
}
static void draw(void);
static void button(uint32_t n, int on, LPARAM l) {
    if (on && !hold) { hold = 1; return; } if (!hold) return; static int held; if (on) { if (!held++) SetCapture(win); } else if (held && !--held) ReleaseCapture();
    WinEvent e = at(WIN_BUTTON, GET_X_LPARAM(l), GET_Y_LPARAM(l)); e.a = n; e.b = on; put(e);
}
static LRESULT CALLBACK message(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_MOUSEMOVE: if (hold) put(at(WIN_MOVE, GET_X_LPARAM(l), GET_Y_LPARAM(l))); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: button(0, m == WM_LBUTTONDOWN, l); return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: button(1, m == WM_RBUTTONDOWN, l); return 0;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: button(2, m == WM_MBUTTONDOWN, l); return 0;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: button(GET_XBUTTON_WPARAM(w) == XBUTTON1 ? 3 : 4, m == WM_XBUTTONDOWN, l); return TRUE;
    case WM_MOUSEWHEEL: if (hold) put((WinEvent){ .kind = WIN_WHEEL, .dy = GET_WHEEL_DELTA_WPARAM(w) }); return 0;
    case WM_MOUSEHWHEEL: if (hold) put((WinEvent){ .kind = WIN_WHEEL, .dx = GET_WHEEL_DELTA_WPARAM(w) }); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(hold && pointer ? pointer : LoadCursorW(NULL, (LPCWSTR)IDC_ARROW)); return TRUE; } break;
    case WM_APP: { HCURSOR old = pointer; pointer = (HCURSOR)w; POINT p; GetCursorPos(&p); if (WindowFromPoint(p) == h && hold) SetCursor(pointer); if (old) DestroyCursor(old); return 0; }
    case WM_APP + 1: fill(!full); return 0;
    case WM_KILLFOCUS: let_go(); return 0;
    case WM_SIZE: if (w != SIZE_MINIMIZED) { width = max(1, LOWORD(l)); height = max(1, HIWORD(l)); resized = 1; SetTimer(h, 1, 20, NULL); } return 0;
    case WM_TIMER: /* A still picture has to fit the new size as well. Never waits for the other thread: that one may be waiting for this one. */ if (TryEnterCriticalSection(&gfx)) { KillTimer(h, 1); draw(); LeaveCriticalSection(&gfx); } return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CLOSE: let_go(); EnterCriticalSection(&lock); closed = 1; LeaveCriticalSection(&lock); WakeAllConditionVariable(&some); ShowWindow(h, SW_HIDE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static WCHAR first_title[200]; static int start_full, opened;
static int device(void);
static DWORD WINAPI ui(void *x) {
    (void)x; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); HINSTANCE me = GetModuleHandleW(NULL); WNDCLASSW c = { .style = CS_HREDRAW | CS_VREDRAW, .lpfnWndProc = message, .hInstance = me, .lpszClassName = L"farscreen", .hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH) }; RegisterClassW(&c);
    win = CreateWindowExW(0, L"farscreen", first_title, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1600, 940, NULL, NULL, me, NULL); if (win) { RECT r; GetClientRect(win, &r); width = max(1, r.right); height = max(1, r.bottom); opened = device(); }
    if (opened) { if (getenv("FARSCREEN_LOG")) SetWindowPos(win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); else { ShowWindow(win, SW_SHOW); SetForegroundWindow(win); } if (start_full) fill(1); hook = SetWindowsHookExW(WH_KEYBOARD_LL, keys, me, 0); } SetEvent(ready); if (!opened) return 0;
    for (MSG m; GetMessageW(&m, NULL, 0, 0) > 0;) { TranslateMessage(&m); DispatchMessageW(&m); } return 0;
}
int32_t win_open(const uint8_t *title, size_t n, uint32_t fullscreen) {
    InitializeCriticalSection(&lock); InitializeCriticalSection(&gfx); InitializeConditionVariable(&some); ready = CreateEventW(NULL, TRUE, FALSE, NULL); int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)title, (int)n, first_title, 199); first_title[k] = 0; start_full = fullscreen; timeBeginPeriod(1);
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS); CreateThread(NULL, 0, ui, NULL, 0, NULL); WaitForSingleObject(ready, INFINITE); return opened;
}
/// The title; with FARSCREEN_LOG set also a line on stderr, to follow it from elsewhere (the window then opens behind the others and takes no keys).
void win_say(const uint8_t *text, size_t n) { if (getenv("FARSCREEN_LOG")) { fprintf(stderr, "%.*s\n", (int)n, (const char *)text); fflush(stderr); } WCHAR t[200]; int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)n, t, 199); t[k] = 0; if (win) SetWindowTextW(win, t); }
int32_t win_cursor(const uint8_t *p, size_t n, uint32_t w, uint32_t h, int32_t hx, int32_t hy) {
    if (!w || !h || w > 512 || h > 512 || n != (size_t)w * h * 4) return 0; RECT r = place(); float k = (float)(r.right - r.left) / vw; int W = max(1, (int)(w * k + .5f)), H = max(1, (int)(h * k + .5f)); if (W > 512 || H > 512) return 0;
    BITMAPINFO b = { .bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB } }; void *bits = NULL; HBITMAP color = CreateDIBSection(NULL, &b, DIB_RGB_COLORS, &bits, NULL, 0); if (!color) return 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {   // the Mac's colours are already multiplied by how solid they are, Windows wants them plain; and in the size of the picture here (mean of what falls into a pixel)
        int x0 = (int)(x / k), y0 = (int)(y / k), x1 = min((int)w, max(x0 + 1, (int)((x + 1) / k))), y1 = min((int)h, max(y0 + 1, (int)((y + 1) / k))); unsigned s[4] = { 0 }, c = 0; for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++, c++) for (int q = 0; q < 4; q++) s[q] += p[(j * w + i) * 4 + q];
        BYTE *o = (BYTE *)bits + (y * W + x) * 4; unsigned a = s[3]; o[3] = (BYTE)(c ? a / c : 0); for (int q = 0; q < 3; q++) o[2 - q] = (BYTE)(a ? min(255, s[q] * 255 / a) : 0); }
    size_t row = (size_t)((W + 15) / 16) * 2; BYTE *zero = calloc(row, H); HBITMAP mask = CreateBitmap(W, H, 1, 1, zero); free(zero); ICONINFO i = { FALSE, (DWORD)min(W - 1, max(0, (int)(hx * k))), (DWORD)min(H - 1, max(0, (int)(hy * k))), mask, color }; HICON icon = CreateIconIndirect(&i); DeleteObject(color); DeleteObject(mask);
    if (!icon) return 0; PostMessageW(win, WM_APP, (WPARAM)icon, 0); return 1;
}

// ---- the graphics card (always inside `gfx`)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx; static IDXGISwapChain1 *chain; static ID3D11RenderTargetView *target; static ID3D11VertexShader *vs; static ID3D11PixelShader *ps; static ID3D11SamplerState *smooth; static ID3D11Buffer *uni; static int tearing;
static ID3D11Texture2D *mine; static ID3D11ShaderResourceView *luma, *chroma; static UINT mw, mh; static int have;
static const char SHADER[] =
    "cbuffer C : register(b0) { float2 part; float2 size; };"
    "struct V { float4 p : SV_Position; float2 t : TEXCOORD0; };"
    "V v(uint i : SV_VertexID) { V o; float2 t = float2(i & 1, i >> 1); o.p = float4(t.x * 2 - 1, 1 - t.y * 2, 0, 1); o.t = t * part; return o; }"
    "Texture2D<float> Y : register(t0); Texture2D<float2> C2 : register(t1); SamplerState s : register(s0);"
    // BT.709, 16 to 235. (The half pixel the colours lie to the left is made up for.)
    "float4 p(V i) : SV_Target { float y = (Y.Sample(s, i.t) * 255 - 16) / 219; float2 c = (C2.Sample(s, i.t + float2(.5 / size.x, 0)) * 255 - 128) / 224;"
    " return float4(saturate(float3(y + 1.5748 * c.y, y - 0.1873 * c.x - 0.4681 * c.y, y + 1.8556 * c.x)), 1); }";
static int device(void) {
    IDXGIFactory2 *f = NULL; IDXGIFactory5 *f5 = NULL; if (FAILED(CreateDXGIFactory2(0, &IID_IDXGIFactory2, (void **)&f))) return 0; BOOL ok = FALSE; if (SUCCEEDED(IDXGIFactory2_QueryInterface(f, &IID_IDXGIFactory5, (void **)&f5))) { IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok); DROP(f5); } tearing = ok;
    // The card whose screen the window is on: pictures would have to travel between cards otherwise.
    HMONITOR on = MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST); IDXGIAdapter1 *a = NULL, *use = NULL; for (UINT i = 0; !use && IDXGIFactory2_EnumAdapters1(f, i, &a) == S_OK; i++) { IDXGIOutput *o; for (UINT j = 0; IDXGIAdapter1_EnumOutputs(a, j, &o) == S_OK; j++) { DXGI_OUTPUT_DESC d; if (SUCCEEDED(IDXGIOutput_GetDesc(o, &d)) && d.Monitor == on) use = a; DROP(o); } if (!use) DROP(a); }
    D3D_FEATURE_LEVEL l[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; HRESULT r = D3D11CreateDevice((IDXGIAdapter *)use, use ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, l, 2, D3D11_SDK_VERSION, &dev, NULL, &ctx); DROP(use); if (FAILED(r)) { DROP(f); return 0; }
    ID3D11Multithread *mt; if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_ID3D11Multithread, (void **)&mt))) { ID3D11Multithread_SetMultithreadProtected(mt, TRUE); DROP(mt); } IDXGIDevice1 *g; if (SUCCEEDED(ID3D11Device_QueryInterface(dev, &IID_IDXGIDevice1, (void **)&g))) { IDXGIDevice1_SetMaximumFrameLatency(g, 1); DROP(g); }
    DXGI_SWAP_CHAIN_DESC1 d = { .Width = width, .Height = height, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 }, .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, .BufferCount = 3, .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD, .Flags = tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0 };
    r = IDXGIFactory2_CreateSwapChainForHwnd(f, (IUnknown *)dev, win, &d, NULL, NULL, &chain); if (SUCCEEDED(r)) IDXGIFactory2_MakeWindowAssociation(f, win, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); DROP(f); if (FAILED(r)) return 0;
    ID3DBlob *b = NULL, *e = NULL; if (FAILED(D3DCompile(SHADER, sizeof SHADER - 1, NULL, NULL, NULL, "v", "vs_5_0", 0, 0, &b, &e))) return 0; ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &vs); DROP(b); if (FAILED(D3DCompile(SHADER, sizeof SHADER - 1, NULL, NULL, NULL, "p", "ps_5_0", 0, 0, &b, &e))) return 0; ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &ps); DROP(b);
    D3D11_SAMPLER_DESC s = { .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxLOD = D3D11_FLOAT32_MAX }; ID3D11Device_CreateSamplerState(dev, &s, &smooth); D3D11_BUFFER_DESC u = { .ByteWidth = 16, .Usage = D3D11_USAGE_DEFAULT, .BindFlags = D3D11_BIND_CONSTANT_BUFFER }; ID3D11Device_CreateBuffer(dev, &u, NULL, &uni);
    return vs && ps && smooth && uni;
}
static void draw(void) {
    if (!chain) return; UINT flags = tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    if (resized || !target) { resized = 0; DROP(target); ID3D11DeviceContext_OMSetRenderTargets(ctx, 0, NULL, NULL); IDXGISwapChain1_ResizeBuffers(chain, 0, width, height, DXGI_FORMAT_UNKNOWN, flags); ID3D11Texture2D *t = NULL; if (FAILED(IDXGISwapChain1_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&t))) return; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)t, NULL, &target); DROP(t); if (!target) return; }
    float black[4] = { 0, 0, 0, 1 }; ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &target, NULL); ID3D11DeviceContext_ClearRenderTargetView(ctx, target, black);
    if (have) {
        RECT r = place(); D3D11_VIEWPORT v = { (float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top), 0, 1 }; float c[4] = { (float)vw / mw, (float)vh / mh, (float)mw, (float)mh }; ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)uni, 0, NULL, c, 0, 0); ID3D11ShaderResourceView *in[2] = { luma, chroma };
        ID3D11DeviceContext_RSSetViewports(ctx, 1, &v); ID3D11DeviceContext_IASetInputLayout(ctx, NULL); ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0); ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &uni); ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &uni); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, in); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &smooth); ID3D11DeviceContext_Draw(ctx, 4, 0);
        ID3D11ShaderResourceView *none[2] = { NULL, NULL }; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, none);
    }
    IDXGISwapChain1_Present(chain, 0, tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
}

// ---- the decoder
static IMFTransform *mft; static IMFActivate *made; static IMFDXGIDeviceManager *manager; static LONGLONG stamp; static int rate = 240;
static void no_decoder(void) { if (mft) { IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_END_STREAMING, 0); IMFTransform_ProcessMessage(mft, MFT_MESSAGE_SET_D3D_MANAGER, 0); } DROP(mft); if (made) IMFActivate_ShutdownObject(made); DROP(made); }
static int nv12(void) { for (DWORD i = 0;; i++) { IMFMediaType *t; GUID g; if (FAILED(IMFTransform_GetOutputAvailableType(mft, 0, i, &t))) return 0; int ok = SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && IsEqualGUID(&g, &MFVideoFormat_NV12) && SUCCEEDED(IMFTransform_SetOutputType(mft, 0, t, 0)); DROP(t); if (ok) return 1; } }
static int decoder(IMFActivate *a) {
    made = a; IMFActivate_AddRef(a); if (FAILED(IMFActivate_ActivateObject(a, &IID_IMFTransform, (void **)&mft))) return 0; IMFAttributes *q; UINT32 aware = 0; if (FAILED(IMFTransform_GetAttributes(mft, &q))) return 0; IMFAttributes_GetUINT32(q, &MF_SA_D3D11_AWARE, &aware); IMFAttributes_SetUINT32(q, &MF_LOW_LATENCY, 1); DROP(q); if (!aware) return 0;
    if (FAILED(IMFTransform_ProcessMessage(mft, MFT_MESSAGE_SET_D3D_MANAGER, (ULONG_PTR)manager))) return 0; IMFMediaType *t; if (FAILED(MFCreateMediaType(&t))) return 0; IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_HEVC); IMFMediaType_SetUINT64(t, &MF_MT_FRAME_SIZE, (UINT64)vw << 32 | (UINT32)vh); IMFMediaType_SetUINT64(t, &MF_MT_FRAME_RATE, (UINT64)rate << 32 | 1); IMFMediaType_SetUINT32(t, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    HRESULT r = IMFTransform_SetInputType(mft, 0, t, 0); DROP(t); MFT_OUTPUT_STREAM_INFO s; if (FAILED(r) || !nv12() || FAILED(IMFTransform_GetOutputStreamInfo(mft, 0, &s)) || !(s.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) return 0;
    IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0); IMFTransform_ProcessMessage(mft, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0); return 1;
}
int32_t win_video(uint32_t wide, uint32_t high, uint32_t hz) {
    if (wide < 64 || high < 64 || wide > 8192 || high > 8192) return 0; CoInitializeEx(NULL, COINIT_MULTITHREADED); EnterCriticalSection(&gfx); int ok = 0; static int begun; if (!begun) { UINT token; if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE)) || FAILED(MFCreateDXGIDeviceManager(&token, &manager)) || FAILED(IMFDXGIDeviceManager_ResetDevice(manager, (IUnknown *)dev, token))) goto out; begun = 1; }
    no_decoder(); vw = wide; vh = high; rate = hz ? hz : 240; have = 0; stamp = 0; MFT_REGISTER_TYPE_INFO in = { MFMediaType_Video, MFVideoFormat_HEVC }; IMFActivate **all = NULL; UINT32 n = 0; if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, &in, NULL, &all, &n))) goto out;
    for (UINT32 i = 0; i < n; i++) { UINT32 async = 0; IMFActivate_GetUINT32(all[i], &MF_TRANSFORM_ASYNC, &async); if (!ok && !async) { ok = decoder(all[i]); if (!ok) no_decoder(); } DROP(all[i]); } CoTaskMemFree(all);
out: LeaveCriticalSection(&gfx); return ok;
}
/// Takes the picture out of the decoder's own memory, so that the decoder can go on with it.
static int keep(IMFSample *s) {
    IMFMediaBuffer *b = NULL; IMFDXGIBuffer *g = NULL; ID3D11Texture2D *t = NULL; UINT i = 0; int ok = 0; if (SUCCEEDED(IMFSample_GetBufferByIndex(s, 0, &b)) && SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &IID_IMFDXGIBuffer, (void **)&g)) && SUCCEEDED(IMFDXGIBuffer_GetResource(g, &IID_ID3D11Texture2D, (void **)&t)) && SUCCEEDED(IMFDXGIBuffer_GetSubresourceIndex(g, &i))) {
        D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(t, &d);
        if (!mine || d.Width != mw || d.Height != mh) { DROP(luma); DROP(chroma); DROP(mine); mw = d.Width; mh = d.Height; d.ArraySize = d.MipLevels = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = d.MiscFlags = 0; D3D11_SHADER_RESOURCE_VIEW_DESC v = { .Format = DXGI_FORMAT_R8_UNORM, .ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D }; v.Texture2D.MipLevels = 1;
            if (SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &mine))) { ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)mine, &v, &luma); v.Format = DXGI_FORMAT_R8G8_UNORM; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)mine, &v, &chroma); } }
        if (mine && luma && chroma) { ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)mine, 0, 0, 0, 0, (ID3D11Resource *)t, i, NULL); have = ok = 1; }
    } DROP(t); DROP(g); DROP(b); return ok;
}
/// Everything the decoder has ready. -1 if it is broken.
static int empty(void) {
    int got = 0; for (int changes = 0;;) { MFT_OUTPUT_DATA_BUFFER o = { 0 }; DWORD st = 0; HRESULT r = IMFTransform_ProcessOutput(mft, 0, 1, &o, &st); DROP(o.pEvents); if (r == MF_E_TRANSFORM_NEED_MORE_INPUT) { DROP(o.pSample); return got; } if (r == MF_E_TRANSFORM_STREAM_CHANGE) { DROP(o.pSample); if (++changes > 4 || !nv12()) return -1; continue; } if (FAILED(r)) { DROP(o.pSample); return -1; } if (o.pSample) { got |= keep(o.pSample); DROP(o.pSample); } }
}
int32_t win_show(const uint8_t *data, size_t n, uint32_t key, uint32_t seq) {
    EnterCriticalSection(&gfx); int r = -1; IMFMediaBuffer *b = NULL; IMFSample *s = NULL; BYTE *p; if (!mft || FAILED(MFCreateMemoryBuffer((DWORD)n, &b)) || FAILED(IMFMediaBuffer_Lock(b, &p, NULL, NULL))) goto out; memcpy(p, data, n); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_SetCurrentLength(b, (DWORD)n); if (FAILED(MFCreateSample(&s))) goto out;
    LONGLONG step = 10000000 / rate; IMFSample_AddBuffer(s, b); IMFSample_SetSampleTime(s, stamp); IMFSample_SetSampleDuration(s, step); stamp += step; if (key) IMFSample_SetUINT32(s, &MFSampleExtension_CleanPoint, 1);
    HRESULT h = IMFTransform_ProcessInput(mft, 0, s, 0); int early = 0; if (h == MF_E_NOTACCEPTING) { early = empty(); if (early < 0) goto out; h = IMFTransform_ProcessInput(mft, 0, s, 0); } if (FAILED(h)) goto out; r = empty(); if (r >= 0) r |= early; if (r > 0) draw();
out: DROP(s); DROP(b); LeaveCriticalSection(&gfx); put((WinEvent){ .kind = WIN_ACK, .a = seq }); return r;
}
