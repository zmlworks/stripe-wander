/*
 * StripeWander - moving, rotating, wandering stripe test pattern on Direct2D.
 * The picture is one square tile (one period of the stripes, both ways) that the GPU repeats; every frame only
 * sets the brush transform (rotation about a wandering pivot, plus the flow offset) and fills the window.
 * Bilinear sampling is the anti-aliasing.
 * MIT License, Copyright (c) 2026 zmlworks
 */
#define _WIN32_WINNT 0x0A00
#define _WIN32_IE 0x0600
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <math.h>
#include "logic.h"
#include "bright.h"

#define MAIN_CLASS L"zmlworks.StripeWander"
#define SET_CLASS  L"zmlworks.StripeWander.Settings"
#define SEC        L"Wander"
static const GUID kIidDWriteFactory = { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };
#define RECREATE   ((HRESULT)0x8899000C)       /* D2DERR_RECREATE_TARGET */

#define W_MAX      500
#define SPEED_MAX  5000
#define FADE_MAX   256
#define TIMER_ID   1

enum {
    ID_BW = 100, ID_TWO, ID_COLA, ID_COLB, ID_WA, ID_WB, ID_SPEED, ID_ANGLE, ID_DIR,
    ID_RESHUFFLE, ID_PAUSE, ID_GOWIN, ID_GOFULL, ID_AA, ID_FADE, ID_FADEW,
    ID_FPS, ID_CAP, ID_ROT, ID_ROTBAR, ID_ROTVAL, ID_ROTDIR, ID_MASTER, ID_BRION, ID_BRI, ID_BRINOTE,
    ID_SPIN = 200,
    ID_RON = 500, ID_RRNG = 510, ID_RRNGV = 520, ID_RSPD = 530, ID_RSPDV = 540   /* + 0..3 */
};

typedef struct {
    int mode;                 /* 0 white/black, 1 two colours */
    int ca, cb;               /* COLORREF of the two-colour mode */
    int wa, wb, speed;
    int angle, dirmode;       /* angle in degrees; dirmode 0 along the angle, 1 opposite, 2 random */
    int aa;                   /* anti-alias: bilinear sampling instead of nearest */
    int fade, fadew;          /* white/black only: edge fade on/off and width in px */
    int rot, rotspd, rotcw;   /* rotation, speed in 0.01 deg/s, clockwise */
    int ron[4], rng[4], rsp[4];   /* random change of flow, rotation, pivot, widths: on, range, change speed in 0.01 */
    int brion, bri;           /* full screen only: change the monitor brightness (DDC/CI) to bri % */
    int fps, cap;             /* show the frame rate; frame rate cap, index into kCap */
    int wx, wy, ww, wh;       /* window placement when not full screen */
} Cfg;

static Cfg gc = { 0, RGB(255, 160, 0), RGB(0, 40, 140), 5, 5, 10, 0, 0, 1,
                  0, 64, 1, 500, 1, { 0 }, { 20, 500, 100, 3 }, { 100, 100, 100, 100 }, 0, 50, 0, 0,
                  CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720 };

static const int     kCap[4] = { 0, 60, 30, 20 };
static const wchar_t *kRname[4] = { L"流れの速さ", L"回転の速さ", L"うろつき", L"幅" };
static const wchar_t *kRon[4] = { L"RandomFlow", L"RandomRotation", L"RandomWander", L"RandomWidth" };
static const wchar_t *kRrng[4] = { L"FlowRange", L"RotationRange", L"WanderRange", L"WidthRange" };
static const wchar_t *kRspd[4] = { L"FlowChange", L"RotationChange", L"WanderChange", L"WidthChange" };
static const int     kRlo[4] = { 1, 10, 10, 1 }, kRhi[4] = { 500, 9000, 100, 50 };

static HINSTANCE gInst;
static HWND      gMain, gSet;
static HFONT     gFont;
static int       gWA, gWB;                     /* the widths in use: the settings plus the random change */
static double    gTheta, gPx, gPy, gComp, gPos, gTr[4], gDTheta, gDK;
static unsigned long long gWseed = 1;
static int       gCW, gCH, gDrawn, gFrames, gDraws, gDpi = 96, gSync, gPaused, gFull, gDir = 1;
static LONGLONG  gFpsT0, gLast, gFreq;
static wchar_t   gFpsTxt[48] = L"FPS";
static RECT      gWin;                         /* windowed rectangle */
static COLORREF  gCust[16];
static wchar_t   gIni[MAX_PATH];

/* Direct2D: the render target and what hangs on it (all rebuilt after the device is lost) */
static ID2D1Factory *gFac;
static ID2D1HwndRenderTarget *gRT;
static ID2D1Bitmap *gBmp;
static ID2D1BitmapBrush *gBr;
static ID2D1Bitmap *gFade[4];                  /* the fade ramp: left, right, top, bottom edge */
static ID2D1SolidColorBrush *gWhite, *gBlack;
static IDWriteFactory *gDw;
static IDWriteTextFormat *gTf;                 /* the FPS label, drawn with the stripes */
static int       gTileDirty = 1, gFadeKey = -1;
#define RT ((ID2D1RenderTarget *)gRT)
#define REL(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); p = NULL; } } while (0)

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int S(int n) { return MulDiv(n, gDpi, 96); }

static unsigned newseed(void)
{
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (unsigned)q.LowPart * 2654435761u ^ GetTickCount();
}

/* ---- ini ---- */

static int geti(const wchar_t *k, int d, int lo, int hi)
{
    return clampi((int)GetPrivateProfileIntW(SEC, k, d, gIni), lo, hi);
}

static void puti(const wchar_t *k, int v)
{
    wchar_t b[16];
    wsprintfW(b, L"%d", v);
    WritePrivateProfileStringW(SEC, k, b, gIni);
}

static void load(void)
{
    int i;
    int n = GetModuleFileNameW(NULL, gIni, MAX_PATH);
    while (n > 0 && gIni[n - 1] != L'.') n--;
    lstrcpyW(gIni + n, L"ini");
    gc.mode = geti(L"Mode", 0, 0, 1);
    gc.ca = geti(L"ColorA", gc.ca, 0, 0xFFFFFF);
    gc.cb = geti(L"ColorB", gc.cb, 0, 0xFFFFFF);
    gc.wa = geti(L"WidthA", 5, 1, W_MAX);
    gc.wb = geti(L"WidthB", 5, 1, W_MAX);
    gc.speed = geti(L"Speed", 10, 1, SPEED_MAX);
    gc.angle = geti(L"Angle", 0, 0, 359);
    gc.dirmode = geti(L"Direction", 0, 0, 2);
    gc.aa = geti(L"AntiAlias", 1, 0, 1);
    gc.brion = geti(L"BrightnessChange", 0, 0, 1);
    gc.bri = geti(L"Brightness", 50, 0, 100);
    gc.fps = geti(L"ShowFps", 0, 0, 1);
    gc.cap = geti(L"FpsCap", 0, 0, 3);
    gc.rot = geti(L"Rotate", 1, 0, 1);
    gc.rotspd = geti(L"RotateSpeed", 500, 0, 9000);
    gc.rotcw = geti(L"RotateClockwise", 1, 0, 1);
    for (i = 0; i < 4; i++) {
        gc.ron[i] = geti(kRon[i], 0, 0, 1);
        gc.rng[i] = geti(kRrng[i], gc.rng[i], kRlo[i], kRhi[i]);
        gc.rsp[i] = geti(kRspd[i], 100, 10, 500);
    }
    gc.fade = geti(L"EdgeFade", 0, 0, 1);
    gc.fadew = geti(L"EdgeFadeWidth", 64, 0, FADE_MAX);
    gc.ww = geti(L"WindowW", 1280, 200, 20000);
    gc.wh = geti(L"WindowH", 720, 150, 20000);
    gc.wx = (int)GetPrivateProfileIntW(SEC, L"WindowX", CW_USEDEFAULT, gIni);
    gc.wy = (int)GetPrivateProfileIntW(SEC, L"WindowY", CW_USEDEFAULT, gIni);
    if (gc.wx != CW_USEDEFAULT) {
        RECT r = { gc.wx, gc.wy, gc.wx + gc.ww, gc.wy + gc.wh };
        if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) gc.wx = gc.wy = CW_USEDEFAULT;
    }
}

static void save(void)
{
    int i;
    puti(L"Mode", gc.mode); puti(L"ColorA", gc.ca); puti(L"ColorB", gc.cb);
    puti(L"WidthA", gc.wa); puti(L"WidthB", gc.wb); puti(L"Speed", gc.speed);
    puti(L"Angle", gc.angle); puti(L"Direction", gc.dirmode); puti(L"AntiAlias", gc.aa);
    puti(L"BrightnessChange", gc.brion); puti(L"Brightness", gc.bri);
    puti(L"ShowFps", gc.fps); puti(L"FpsCap", gc.cap);
    puti(L"Rotate", gc.rot); puti(L"RotateSpeed", gc.rotspd); puti(L"RotateClockwise", gc.rotcw);
    for (i = 0; i < 4; i++) {
        puti(kRon[i], gc.ron[i]); puti(kRrng[i], gc.rng[i]); puti(kRspd[i], gc.rsp[i]);
    }
    puti(L"EdgeFade", gc.fade); puti(L"EdgeFadeWidth", gc.fadew);
    puti(L"WindowX", gWin.left); puti(L"WindowY", gWin.top);
    puti(L"WindowW", gWin.right - gWin.left); puti(L"WindowH", gWin.bottom - gWin.top);
}

/* ---- pattern ---- */

static void colors(COLORREF *a, COLORREF *b)
{
    *a = gc.mode ? (COLORREF)gc.ca : RGB(255, 255, 255);
    *b = gc.mode ? (COLORREF)gc.cb : RGB(0, 0, 0);
}

static unsigned rgb24(COLORREF c) { return (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c); }

/* the widths in use: the settings, plus the random change when it is on; returns whether they moved */
static int widths(void)
{
    int a = gc.wa, b = gc.wb;
    if (gc.ron[3]) {
        a = clampi(a + (int)floor(gc.rng[3] * sw_flow_speed(gTr[3], gWseed ^ 1) / 20 + 0.5), 1, W_MAX);
        b = clampi(b + (int)floor(gc.rng[3] * sw_flow_speed(gTr[3], gWseed ^ 2) / 20 + 0.5), 1, W_MAX);
    }
    if (a == gWA && b == gWB) return 0;
    gWA = a;
    gWB = b;
    return 1;
}

static void gfx_free(void)
{
    int i;
    for (i = 0; i < 4; i++) REL(gFade[i]);
    REL(gBr); REL(gBmp); REL(gWhite); REL(gBlack); REL(gRT);
    gTileDirty = 1;
    gFadeKey = -1;
}

static int gfx_make(const RECT *rc)
{
    D2D1_RENDER_TARGET_PROPERTIES rp = { D2D1_RENDER_TARGET_TYPE_DEFAULT,
        { DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_UNKNOWN }, 96, 96, D2D1_RENDER_TARGET_USAGE_NONE,
        D2D1_FEATURE_LEVEL_DEFAULT };
    D2D1_HWND_RENDER_TARGET_PROPERTIES hp = { gMain, { (UINT32)rc->right, (UINT32)rc->bottom },
        D2D1_PRESENT_OPTIONS_NONE };      /* none = wait for the vertical sync when presenting */
    D2D1_COLOR_F white = { 1, 1, 1, 1 }, black = { 0, 0, 0, 1 };
    if (FAILED(ID2D1Factory_CreateHwndRenderTarget(gFac, &rp, &hp, &gRT))) return 0;
    RT->lpVtbl->CreateSolidColorBrush(RT, &white, NULL, &gWhite);
    RT->lpVtbl->CreateSolidColorBrush(RT, &black, NULL, &gBlack);
    return 1;
}

static void fps_font(void)
{
    REL(gTf);
    if (SUCCEEDED(IDWriteFactory_CreateTextFormat(gDw, L"Yu Gothic UI", NULL, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, (float)MulDiv(10, gDpi, 72), L"ja-jp", &gTf)))
        IDWriteTextFormat_SetParagraphAlignment(gTf, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

static void draw_fps(void)
{
    D2D1_RECT_F box = { (float)S(6), (float)S(6), (float)S(196), (float)S(30) };
    D2D1_RECT_F txt = { box.left + S(4), box.top, box.right, box.bottom };
    if (!gWhite || !gBlack || !gTf) return;
    RT->lpVtbl->FillRectangle(RT, &box, (ID2D1Brush *)gBlack);
    RT->lpVtbl->DrawTextW(RT, gFpsTxt, lstrlenW(gFpsTxt), gTf, &txt, (ID2D1Brush *)gWhite,
                         D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
}

/* one period of the stripes as a square texture, repeated by the brush */
static void tile_make(void)
{
    static unsigned px[4 * W_MAX * W_MAX];
    D2D1_BITMAP_PROPERTIES bp = { { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, 96, 96 };
    D2D1_BITMAP_BRUSH_PROPERTIES bb = { D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR };
    D2D1_SIZE_U sz = { (UINT32)(gWA + gWB), (UINT32)(gWA + gWB) };
    COLORREF ca, cb;

    colors(&ca, &cb);
    sw_tile(px, gWA, gWB, rgb24(ca), rgb24(cb));
    REL(gBr);
    REL(gBmp);
    if (SUCCEEDED(RT->lpVtbl->CreateBitmap(RT, sz, px, sz.width * 4, &bp, &gBmp)))
        RT->lpVtbl->CreateBitmapBrush(RT, gBmp, &bb, NULL, &gBr);
    gTileDirty = 0;
}

/* the fade: the mixed grey, opaque at the edge and smoothstepped to transparent blur pixels in; four tiny
 * premultiplied ramps (one pixel thick), stretched over the four edge bands */
static void fade_make(int blur, int grey)
{
    static unsigned px[FADE_MAX];
    D2D1_BITMAP_PROPERTIES bp = { { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, 96, 96 };
    int i, k;
    for (i = 0; i < 4; i++) REL(gFade[i]);
    for (i = 0; i < 4; i++) {
        D2D1_SIZE_U sz = { (UINT32)(i < 2 ? blur : 1), (UINT32)(i < 2 ? 1 : blur) };
        for (k = 0; k < blur; k++) {
            int a = (int)(sw_fade(((i & 1 ? blur - 1 - k : k) + 0.5) / blur) * 255 + 0.5), c = (grey * a + 127) / 255;
            px[k] = ((unsigned)a << 24) | (c << 16) | (c << 8) | c;
        }
        RT->lpVtbl->CreateBitmap(RT, sz, px, sz.width * 4, &bp, &gFade[i]);
    }
    gFadeKey = blur << 8 | grey;
}

static void bands(float w, float h, float b)
{
    D2D1_RECT_F r[4] = { { 0, 0, b, h }, { w - b, 0, w, h }, { 0, 0, w, b }, { 0, h - b, w, h } };
    int i;
    for (i = 0; i < 4; i++)
        if (gFade[i]) RT->lpVtbl->DrawBitmap(RT, gFade[i], &r[i], 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, NULL);
}

static void draw(void)
{
    RECT rc;
    D2D1_RECT_F r;
    D2D1_MATRIX_3X2_F m;
    ID2D1Brush *br;
    double s, p = gWA + gWB;
    int blur;

    GetClientRect(gMain, &rc);
    if (rc.right < 1 || rc.bottom < 1) return;
    if (!gRT && !gfx_make(&rc)) return;
    if (gTileDirty) tile_make();
    if (!gBr) return;
    gDraws++;
    s = fmod(gComp - gDir * gPos, p);            /* the tile repeats, so only the fraction of a period counts */
    sw_matrix(gTheta, gPx, gPy, s, (float *)&m);
    br = (ID2D1Brush *)gBr;
    br->lpVtbl->SetTransform(br, &m);
    ID2D1BitmapBrush_SetInterpolationMode(gBr, gc.aa ? D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
                                                     : D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    r.left = 0; r.top = 0; r.right = (float)rc.right; r.bottom = (float)rc.bottom;
    RT->lpVtbl->BeginDraw(RT);
    RT->lpVtbl->FillRectangle(RT, &r, br);
    blur = !gc.mode && gc.fade ? clampi(gc.fadew, 0, (rc.right < rc.bottom ? rc.right : rc.bottom) / 2) : 0;
    if (blur) {
        if (gFadeKey != (blur << 8 | sw_mix(gWA, gWB))) fade_make(blur, sw_mix(gWA, gWB));
        bands((float)rc.right, (float)rc.bottom, (float)blur);
    }
    if (gc.fps) draw_fps();
    if (RT->lpVtbl->EndDraw(RT, NULL, NULL) == RECREATE) gfx_free();
    gDrawn = 1;
    gDTheta = gTheta;
    gDK = sw_phase0(gTheta, gPx, gPy, s);
}

static void redraw(void) { InvalidateRect(gMain, NULL, FALSE); }

static void relayout(void)
{
    RECT rc;
    GetClientRect(gMain, &rc);
    gCW = rc.right;
    gCH = rc.bottom;
}

static void rot_reset(void)
{
    gTheta = gc.angle * 3.14159265358979 / 180;
    gPx = gCW / 2.0;
    gPy = gCH / 2.0;
    gComp = 0;
    gDrawn = 0;
}

static void pick_dir(void)
{
    gDir = gc.dirmode == 0 ? 1 : gc.dirmode == 1 ? -1 : ((newseed() >> 7) & 1 ? 1 : -1);
}

static void reshuffle(void)
{
    gWseed = ((unsigned long long)newseed() << 32) | newseed();
    pick_dir();
    redraw();
}

/* ---- settings window ---- */

static HWND ctl(const wchar_t *cls, const wchar_t *txt, DWORD style, DWORD ex,
                int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                             gSet, (HMENU)(INT_PTR)id, gInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)gFont, TRUE);
    return c;
}

static void number(const wchar_t *label, int y, int id, int lo, int hi, int val, int lx, int ex)
{
    HWND e, u;
    ctl(L"STATIC", label, SS_CENTERIMAGE, 0, lx, y, ex - lx - 6, 24, -1);
    e = ctl(L"EDIT", L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, ex, y, 62, 24, id);
    u = ctl(UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
            0, 0, 0, 0, 0, ID_SPIN + id);
    SendMessageW(u, UDM_SETBUDDY, (WPARAM)e, 0);
    SendMessageW(u, UDM_SETRANGE32, lo, hi);
    SendMessageW(u, UDM_SETPOS32, 0, val);
}

/* trackbar position <-> value: logarithmic between lo and hi */
static int lv(int i, double lo, double hi) { return (int)(lo * pow(hi / lo, i / 100.0) + 0.5); }
static int li(int v, double lo, double hi) { return (int)(100 * log(v / lo) / log(hi / lo) + 0.5); }
static int rot_idx(int v) { return v <= 0 ? 0 : clampi((int)(1 + 99 * log(v / 10.0) / log(900.0) + 0.5), 1, 100); }
static int rot_val(int i) { return i <= 0 ? 0 : (int)(10 * pow(900.0, (i - 1) / 99.0) + 0.5); }

static void check(int id, int on) { CheckDlgButton(gSet, id, on ? BST_CHECKED : BST_UNCHECKED); }
static void enable(int id, int on) { EnableWindow(GetDlgItem(gSet, id), on); }

static void sync_ui(void)
{
    int i, all = 1;
    wchar_t b[32];
    if (!gSet) return;
    gSync = 1;
    CheckRadioButton(gSet, ID_BW, ID_TWO, gc.mode ? ID_TWO : ID_BW);
    enable(ID_COLA, gc.mode);
    enable(ID_COLB, gc.mode);
    InvalidateRect(GetDlgItem(gSet, ID_COLA), NULL, FALSE);
    InvalidateRect(GetDlgItem(gSet, ID_COLB), NULL, FALSE);
    SetDlgItemInt(gSet, ID_WA, gc.wa, FALSE);
    SetDlgItemInt(gSet, ID_WB, gc.wb, FALSE);
    SetDlgItemInt(gSet, ID_SPEED, gc.speed, FALSE);
    SetDlgItemInt(gSet, ID_ANGLE, gc.angle, FALSE);
    SendDlgItemMessageW(gSet, ID_DIR, CB_SETCURSEL, gc.dirmode, 0);
    SendDlgItemMessageW(gSet, ID_CAP, CB_SETCURSEL, gc.cap, 0);
    check(ID_FPS, gc.fps);
    check(ID_AA, gc.aa);
    check(ID_ROT, gc.rot);
    SendDlgItemMessageW(gSet, ID_ROTBAR, TBM_SETPOS, TRUE, rot_idx(gc.rotspd));
    SendDlgItemMessageW(gSet, ID_ROTDIR, CB_SETCURSEL, !gc.rotcw, 0);
    if (gc.rotspd < 100) wsprintfW(b, L"%d °/分", gc.rotspd * 3 / 5);
    else                 wsprintfW(b, L"%d.%d °/秒", gc.rotspd / 100, gc.rotspd % 100 / 10);
    SetDlgItemTextW(gSet, ID_ROTVAL, b);
    enable(ID_ROTBAR, gc.rot);
    enable(ID_ROTVAL, gc.rot);
    enable(ID_ROTDIR, gc.rot);
    for (i = 0; i < 4; i++) {
        int v = gc.rng[i], on = gc.ron[i];
        all &= on;
        check(ID_RON + i, on);
        SendDlgItemMessageW(gSet, ID_RRNG + i, TBM_SETPOS, TRUE, i < 2 ? li(v, kRlo[i], kRhi[i]) : v);
        SendDlgItemMessageW(gSet, ID_RSPD + i, TBM_SETPOS, TRUE, li(gc.rsp[i], 10, 500));
        if (i == 0)      wsprintfW(b, L"±%d px/秒", v);
        else if (i == 1) wsprintfW(b, L"±%d.%d °/秒", v / 100, v % 100 / 10);
        else if (i == 2) { wsprintfW(b, L"%d", v); lstrcatW(b, L" %"); }
        else             wsprintfW(b, L"±%d px", v);
        SetDlgItemTextW(gSet, ID_RRNGV + i, b);
        wsprintfW(b, L"×%d.%d", gc.rsp[i] / 100, gc.rsp[i] % 100 / 10);
        SetDlgItemTextW(gSet, ID_RSPDV + i, b);
        enable(ID_RRNG + i, on);
        enable(ID_RRNGV + i, on);
        enable(ID_RSPD + i, on);
        enable(ID_RSPDV + i, on);
    }
    check(ID_MASTER, all);
    check(ID_FADE, gc.fade);
    SetDlgItemInt(gSet, ID_FADEW, gc.fadew, FALSE);
    enable(ID_FADE, !gc.mode);
    enable(ID_FADEW, !gc.mode && gc.fade);
    check(ID_BRION, gc.brion);
    SetDlgItemInt(gSet, ID_BRI, gc.bri, FALSE);
    enable(ID_BRI, gc.brion);
    check(ID_PAUSE, gPaused);
    gSync = 0;
}

/* the tile or the fade changed */
static void set_pattern(void)
{
    gTileDirty = 1;
    redraw();
    sync_ui();
}

static void pick_color(int id)
{
    CHOOSECOLORW cc = { sizeof cc };
    int *p = id == ID_COLA ? &gc.ca : &gc.cb;
    cc.hwndOwner = gSet;
    cc.rgbResult = (COLORREF)*p;
    cc.lpCustColors = gCust;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    SetTimer(gMain, TIMER_ID, 16, NULL);
    if (ChooseColorW(&cc)) {
        *p = (int)cc.rgbResult;
        set_pattern();
    }
    KillTimer(gMain, TIMER_ID);
}

static void draw_swatch(const DRAWITEMSTRUCT *d)
{
    COLORREF a, b, c;
    HBRUSH br;
    int dark;
    colors(&a, &b);
    c = d->CtlID == ID_COLA ? a : b;
    br = CreateSolidBrush(c);
    FillRect(d->hDC, &d->rcItem, br);
    DeleteObject(br);
    DrawEdge(d->hDC, (RECT *)&d->rcItem, (d->itemState & ODS_SELECTED) ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT);
    dark = GetRValue(c) * 3 + GetGValue(c) * 6 + GetBValue(c) < 1280;
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, (d->itemState & ODS_DISABLED) ? RGB(128, 128, 128) : dark ? RGB(255, 255, 255) : 0);
    DrawTextW(d->hDC, d->CtlID == ID_COLA ? L"色A" : L"色B", -1, (RECT *)&d->rcItem,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (d->itemState & ODS_FOCUS) {
        RECT r = d->rcItem;
        InflateRect(&r, -3, -3);
        DrawFocusRect(d->hDC, &r);
    }
}

static void set_num(int id, int v)
{
    switch (id) {
    case ID_WA:    gc.wa = v; widths(); set_pattern(); break;
    case ID_WB:    gc.wb = v; widths(); set_pattern(); break;
    case ID_FADEW: gc.fadew = v; redraw(); break;
    case ID_SPEED: gc.speed = v; break;
    case ID_BRI:   gc.bri = v; break;
    case ID_ANGLE: gc.angle = v; rot_reset(); redraw(); break;
    }
}

static void numeric(int id, int code)
{
    static const int lo[] = { 1, 1, 1, 0, 0, 0 }, hi[] = { W_MAX, W_MAX, SPEED_MAX, 359, FADE_MAX, 100 };
    int k = id == ID_WA ? 0 : id == ID_WB ? 1 : id == ID_SPEED ? 2 : id == ID_ANGLE ? 3 : id == ID_FADEW ? 4 : 5, v;
    BOOL ok;
    if (gSync) return;
    v = (int)GetDlgItemInt(gSet, id, &ok, FALSE);
    if (code == EN_CHANGE && ok && v >= lo[k] && v <= hi[k]) set_num(id, v);
    if (code == EN_KILLFOCUS) SetDlgItemInt(gSet, id, clampi(ok ? v : lo[k], lo[k], hi[k]), FALSE);
}

static void set_paused(int p)
{
    gPaused = p;
    gLast = 0;
    if (p) {
        lstrcpyW(gFpsTxt, L"一時停止");
        if (gc.fps) redraw();
    }
    sync_ui();
}

/* open the stripe window, in a window (the settings stay beside it) or full screen (nothing else shows) */
static void show_stripes(int full)
{
    MONITORINFO mi = { sizeof mi };
    HMONITOR mon;
    int vis = IsWindowVisible(gMain);
    if (vis && full == gFull) { SetForegroundWindow(gMain); return; }
    if (full) {
        if (vis && !gFull) GetWindowRect(gMain, &gWin);
        mon = MonitorFromWindow(vis ? gMain : gSet, MONITOR_DEFAULTTONEAREST);
        GetMonitorInfoW(mon, &mi);
        if (gc.brion) bright_enter(gSet, mon, gc.bri);
        ShowWindow(gSet, SW_HIDE);
        SetWindowLongPtrW(gMain, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(gMain, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        SetForegroundWindow(gMain);
    } else {
        bright_leave();
        SetWindowLongPtrW(gMain, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPos(gMain, HWND_NOTOPMOST, gWin.left, gWin.top, gWin.right - gWin.left,
                     gWin.bottom - gWin.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        ShowWindow(gSet, SW_SHOWNOACTIVATE);
        SetForegroundWindow(gMain);          /* the keys work in the stripe window; the settings stay on top of it */
        SetWindowPos(gSet, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    gFull = full;
    gLast = 0;
    gDrawn = 0;
}

/* a click, Esc or closing the stripe window: back to the settings alone */
static void hide_stripes(void)
{
    if (!gFull) GetWindowRect(gMain, &gWin);
    bright_leave();
    gFull = 0;
    ShowWindow(gMain, SW_HIDE);
    ShowWindow(gSet, SW_SHOW);
    SetForegroundWindow(gSet);
}

/* a random switch changed: widths and rotation start over from the settings */
static void random_changed(void)
{
    widths();
    rot_reset();
    set_pattern();
}

static LRESULT CALLBACK set_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    int id = LOWORD(wp), code = HIWORD(wp);
    switch (m) {
    case WM_COMMAND:
        switch (id) {
        case ID_BW: case ID_TWO:
            gc.mode = id == ID_TWO;
            set_pattern();
            break;
        case ID_COLA: case ID_COLB: pick_color(id); break;
        case ID_WA: case ID_WB: case ID_SPEED: case ID_ANGLE: case ID_FADEW: case ID_BRI: numeric(id, code); break;
        case ID_DIR:
            if (code == CBN_SELCHANGE) {
                gc.dirmode = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
                pick_dir();
            }
            break;
        case ID_AA:
            gc.aa = IsDlgButtonChecked(w, ID_AA) == BST_CHECKED;
            redraw();
            break;
        case ID_FADE:
            gc.fade = IsDlgButtonChecked(w, ID_FADE) == BST_CHECKED;
            redraw(); sync_ui();
            break;
        case ID_FPS:
            gc.fps = IsDlgButtonChecked(w, ID_FPS) == BST_CHECKED;
            redraw();
            break;
        case ID_CAP:
            if (code == CBN_SELCHANGE) gc.cap = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            break;
        case ID_ROT:
            gc.rot = IsDlgButtonChecked(w, ID_ROT) == BST_CHECKED;
            rot_reset(); redraw(); sync_ui();
            break;
        case ID_ROTDIR:
            if (code == CBN_SELCHANGE) gc.rotcw = SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0) == 0;
            break;
        case ID_MASTER: {
            int i, on = IsDlgButtonChecked(w, ID_MASTER) == BST_CHECKED;
            for (i = 0; i < 4; i++) gc.ron[i] = on;
            random_changed();
            break;
        }
        case ID_BRION:
            gc.brion = IsDlgButtonChecked(w, ID_BRION) == BST_CHECKED;
            sync_ui();
            break;
        case ID_GOWIN:  show_stripes(0); break;
        case ID_GOFULL: show_stripes(1); break;
        case ID_RESHUFFLE: reshuffle(); break;
        case ID_PAUSE: set_paused(IsDlgButtonChecked(w, ID_PAUSE) == BST_CHECKED); break;
        default:
            if (id >= ID_RON && id < ID_RON + 4) {
                gc.ron[id - ID_RON] = IsDlgButtonChecked(w, id) == BST_CHECKED;
                random_changed();
            }
        }
        return 0;
    case WM_HSCROLL: {
        int pos = (int)SendMessageW((HWND)lp, TBM_GETPOS, 0, 0), id2 = GetDlgCtrlID((HWND)lp), i = id2 % 10;
        if (id2 >= ID_RRNG && id2 < ID_RRNG + 4) gc.rng[i] = i < 2 ? lv(pos, kRlo[i], kRhi[i]) : pos;
        else if (id2 >= ID_RSPD && id2 < ID_RSPD + 4) gc.rsp[i] = lv(pos, 10, 500);
        else if (id2 == ID_ROTBAR) gc.rotspd = rot_val(pos);
        sync_ui();
        return 0;
    }
    case WM_DRAWITEM:
        draw_swatch((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_APP: {                   /* the brightness worker: what happened */
        static const wchar_t *t[] = { L"", L"前回の全画面：輝度を変えました", L"前回の全画面：輝度を変えて、元に戻しました",
                                      L"前回の全画面：このモニターの輝度は変えられませんでした" };
        SetDlgItemTextW(w, ID_BRINOTE, t[clampi((int)wp, 0, 3)]);
        return 0;
    }
    case WM_ENDSESSION:
        if (wp) bright_end();
        return 0;
    case WM_CLOSE:                   /* closing the settings ends the program */
        if (!gFull && IsWindowVisible(gMain)) GetWindowRect(gMain, &gWin);
        save();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void make_settings(void)
{
    static const int ex_style = WS_EX_CONTROLPARENT;
    RECT rc = { 0, 0, 0, 0 }, wa;
    int i;
    HWND c;
    DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    gFont = CreateFontW(-MulDiv(9, gDpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                        CLEARTYPE_QUALITY, 0, L"Yu Gothic UI");
    rc.right = S(440);
    rc.bottom = S(600);
    AdjustWindowRectExForDpi(&rc, st, FALSE, ex_style, gDpi);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    gSet = CreateWindowExW(ex_style, SET_CLASS, L"縞うろつき 設定", st, wa.left + S(24), wa.top + S(24),
                           rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, gInst, NULL);

    ctl(L"BUTTON", L"ウィンドウで開始", BS_PUSHBUTTON | WS_TABSTOP, 0, 12, 8, 206, 30, ID_GOWIN);
    ctl(L"BUTTON", L"全画面で開始", BS_PUSHBUTTON | WS_TABSTOP, 0, 222, 8, 206, 30, ID_GOFULL);
    ctl(L"BUTTON", L"白黒", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, 12, 44, 62, 24, ID_BW);
    ctl(L"BUTTON", L"二色", BS_AUTORADIOBUTTON, 0, 78, 44, 62, 24, ID_TWO);
    ctl(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, 0, 156, 44, 86, 24, ID_COLA);
    ctl(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, 0, 254, 44, 86, 24, ID_COLB);
    number(L"A の幅 (px)", 72, ID_WA, 1, W_MAX, gc.wa, 12, 100);
    number(L"B の幅 (px)", 72, ID_WB, 1, W_MAX, gc.wb, 190, 278);
    number(L"速さ (px/秒)", 100, ID_SPEED, 1, SPEED_MAX, gc.speed, 12, 100);
    ctl(L"BUTTON", L"FPS表示", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 190, 100, 90, 24, ID_FPS);
    ctl(L"STATIC", L"上限", SS_CENTERIMAGE, 0, 284, 100, 36, 24, -1);
    c = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 0, 322, 100, 106, 200, ID_CAP);
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"上限なし");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"60");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"30");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"20");
    number(L"角度 (°)", 128, ID_ANGLE, 0, 359, gc.angle, 12, 100);
    ctl(L"STATIC", L"流れる向き", SS_CENTERIMAGE, 0, 190, 128, 76, 24, -1);
    c = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 0, 270, 128, 158, 200, ID_DIR);
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"角度の向き");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"その反対");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"ランダム");
    ctl(L"BUTTON", L"アンチエイリアス（補間）", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 12, 160, 200, 24, ID_AA);
    ctl(L"BUTTON", L"端をぼかす（白黒のみ）", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 12, 188, 176, 24, ID_FADE);
    number(L"幅 (px)", 188, ID_FADEW, 0, FADE_MAX, gc.fadew, 190, 278);
    ctl(L"BUTTON", L"回転", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 12, 224, 80, 24, ID_ROT);
    ctl(L"STATIC", L"向き", SS_CENTERIMAGE, 0, 100, 224, 40, 24, -1);
    c = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 0, 144, 224, 110, 100, ID_ROTDIR);
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"時計回り");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"反時計回り");
    ctl(L"STATIC", L"回転の速さ", SS_CENTERIMAGE, 0, 28, 250, 80, 24, -1);
    c = ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 108, 250, 230, 24, ID_ROTBAR);
    SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    ctl(L"STATIC", L"", SS_CENTERIMAGE, 0, 342, 250, 86, 24, ID_ROTVAL);
    ctl(L"BUTTON", L"ゆっくりランダムに変化", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 12, 290, 300, 24, ID_MASTER);
    ctl(L"STATIC", L"範囲", SS_CENTERIMAGE, 0, 150, 316, 90, 18, -1);
    ctl(L"STATIC", L"変化の速さ", SS_CENTERIMAGE, 0, 306, 316, 100, 18, -1);
    for (i = 0; i < 4; i++) {
        int y = 336 + 26 * i;
        ctl(L"BUTTON", kRname[i], BS_AUTOCHECKBOX | WS_TABSTOP, 0, 28, y, 122, 24, ID_RON + i);
        c = ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 150, y, 90, 24, ID_RRNG + i);
        SendMessageW(c, TBM_SETRANGE, TRUE, i < 2 ? MAKELPARAM(0, 100) : MAKELPARAM(kRlo[i], kRhi[i]));
        ctl(L"STATIC", L"", SS_CENTERIMAGE, 0, 242, y, 62, 24, ID_RRNGV + i);
        c = ctl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 0, 306, y, 70, 24, ID_RSPD + i);
        SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        ctl(L"STATIC", L"", SS_CENTERIMAGE, 0, 378, y, 52, 24, ID_RSPDV + i);
    }
    ctl(L"BUTTON", L"更新 (R)", BS_PUSHBUTTON | WS_TABSTOP, 0, 12, 450, 120, 28, ID_RESHUFFLE);
    ctl(L"BUTTON", L"一時停止 (Space)", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 140, 450, 140, 28, ID_PAUSE);
    ctl(L"BUTTON", L"全画面で輝度を変える", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 12, 486, 200, 24, ID_BRION);
    number(L"輝度 (%)", 486, ID_BRI, 0, 100, gc.bri, 222, 292);
    ctl(L"STATIC", L"", SS_CENTERIMAGE, 0, 12, 512, 416, 20, ID_BRINOTE);
    ctl(L"STATIC", L"縞の上のクリックか Esc で縞を閉じて、ここへ戻ります\n"
        L"F11 全画面と窓の切り替え　Space 一時停止　↑↓ 速さ　1〜4 角度　R 更新\n"
        L"うろつき：回転の軸が画面の中を動きます。幅と速さは縞に垂直に測ります", 0, 0, 12, 538, 416, 54, -1);
    sync_ui();
}

/* ---- main window ---- */

static int tick(void)
{
    LARGE_INTEGER q;
    double dt, ts[4], v, p = gWA + gWB, pv[2], w = 0, dk;
    int need = !gDrawn, i;

    if (gPaused || !IsWindowVisible(gMain) || IsIconic(gMain)) return 0;
    QueryPerformanceCounter(&q);
    if (!gLast) { gLast = q.QuadPart; gFpsT0 = gLast; gFrames = gDraws = 0; return 0; }
    dt = (double)(q.QuadPart - gLast) / (double)gFreq;
    gLast = q.QuadPart;
    gFrames++;
    if (dt > 0.25) dt = 0.25;
    for (i = 0; i < 4; i++) {                    /* each random change runs on its own clock */
        gTr[i] += dt * gc.rsp[i] / 100.0;
        ts[i] = gTr[i] - dt * gc.rsp[i] / 200.0;
    }
    v = gc.speed + (gc.ron[0] ? sw_flow_speed(ts[0], gWseed) / 20 * gc.rng[0] : 0);
    gPos += v * dt;
    if (gc.ron[3] && widths()) {                 /* keep the phase at the pivot while the period changes */
        p = (gWA + gWB) / p;
        gPos *= p;
        gComp *= p;
        gTileDirty = 1;
        need = 1;
        p = gWA + gWB;
    }
    if (gc.rot) w = (gc.rotcw ? -1 : 1) * gc.rotspd / 100.0;
    if (gc.ron[1]) w -= sw_rot_speed(ts[1], gWseed) / 5 * gc.rng[1] / 100.0;
    gTheta += w * 0.01745329252 * dt;
    pv[0] = gCW / 2.0;
    pv[1] = gCH / 2.0;
    if (gc.ron[2]) {
        double c[2];
        sw_pivot(ts[2], gCW, gCH, gWseed, c);
        pv[0] += (c[0] - pv[0]) * gc.rng[2] / 100.0;
        pv[1] += (c[1] - pv[1]) * gc.rng[2] / 100.0;
    }
    gComp += cos(gTheta) * (pv[0] - gPx) - sin(gTheta) * (pv[1] - gPy);   /* the pivot moves, the picture does not */
    gPx = pv[0];
    gPy = pv[1];
    dk = fabs(fmod(sw_phase0(gTheta, gPx, gPy, gComp - gDir * gPos) - gDK, p));
    if (dk > p / 2) dk = p - dk;
    /* redraw when the stripes at the origin or at the farthest corner have moved a tenth of a pixel */
    need |= dk > 0.1 || fabs(gTheta - gDTheta) * 0.5 * _hypot(gCW, gCH) > 0.1;
    if (q.QuadPart - gFpsT0 >= gFreq) {
        double secs = (double)(q.QuadPart - gFpsT0) / (double)gFreq;
        int f = (int)(gFrames / secs + 0.5), d = (int)(gDraws / secs + 0.5);
        if (d + 1 < f) wsprintfW(gFpsTxt, L"FPS %d  描画 %d/秒", f, d);
        else           wsprintfW(gFpsTxt, L"FPS %d", f);
        gFpsT0 = q.QuadPart;
        gFrames = gDraws = 0;
        if (gc.fps) need = 1;
    }
    if (need) draw();
    return need;
}

static void change_speed(int up)
{
    int s = up ? gc.speed * 5 / 4 : gc.speed * 4 / 5;
    if (s == gc.speed) s += up ? 1 : -1;
    gc.speed = clampi(s, 1, SPEED_MAX);
    sync_ui();
}

static void key(WPARAM k)
{
    switch (k) {
    case VK_SPACE:  set_paused(!gPaused); break;
    case VK_F11:    show_stripes(!gFull); break;
    case VK_ESCAPE: hide_stripes(); break;
    case VK_UP:     change_speed(1); break;
    case VK_DOWN:   change_speed(0); break;
    case 'R':       reshuffle(); break;
    case '1': case '2': case '3': case '4':
        gc.angle = ((int)k - '1') * 45;
        rot_reset(); redraw(); sync_ui();
        break;
    }
}

static LRESULT CALLBACK main_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT:
        draw();
        ValidateRect(w, NULL);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            if (gRT) {
                D2D1_SIZE_U sz = { LOWORD(lp), HIWORD(lp) };
                ID2D1HwndRenderTarget_Resize(gRT, &sz);
            }
            relayout();
            redraw();
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { SetCursor(gFull ? NULL : LoadCursorW(NULL, IDC_ARROW)); return TRUE; }
        break;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lp;
        gDpi = HIWORD(wp);
        fps_font();
        redraw();
        if (!gFull)
            SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        return 0;
    }
    case WM_KEYDOWN:
        key(wp);
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_CLOSE:
        hide_stripes();
        return 0;
    case WM_ENDSESSION:
        if (wp) bright_end();
        return 0;
    case WM_ENTERSIZEMOVE:
        SetTimer(w, TIMER_ID, 16, NULL);
        return 0;
    case WM_EXITSIZEMOVE:
        KillTimer(w, TIMER_ID);
        return 0;
    case WM_TIMER:
        tick();
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

/* a crash while the brightness is changed: put it back before the process goes */
static LONG WINAPI crashed(EXCEPTION_POINTERS *e)
{
    (void)e;
    bright_end();
    return EXCEPTION_CONTINUE_SEARCH;
}

/* wait for the next vertical sync (a short sleep when there is no compositor to wait for) */
static void frame_wait(void)
{
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    DwmFlush();
    QueryPerformanceCounter(&b);
    if ((b.QuadPart - a.QuadPart) * 1000 < gFreq) Sleep(7);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc = { sizeof wc };
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES | ICC_UPDOWN_CLASS | ICC_BAR_CLASSES };
    LARGE_INTEGER f;
    MSG msg;
    (void)prev; (void)show;

    gInst = inst;
    SetUnhandledExceptionFilter(crashed);
    InitCommonControlsEx(&icc);
    QueryPerformanceFrequency(&f);
    gFreq = f.QuadPart;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory, NULL, (void **)&gFac))) {
        MessageBoxW(NULL, L"Direct2D を使えません", L"縞うろつき", MB_ICONERROR);
        return 1;
    }
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &kIidDWriteFactory, (IUnknown **)&gDw);
    gWseed = ((unsigned long long)newseed() << 32) | newseed();
    load();
    pick_dir();

    wc.style = 0;
    wc.lpfnWndProc = main_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = MAIN_CLASS;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = set_proc;
    wc.hIcon = NULL;
    wc.hIconSm = NULL;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = SET_CLASS;
    RegisterClassExW(&wc);

    gMain = CreateWindowExW(0, MAIN_CLASS, L"縞うろつき", WS_OVERLAPPEDWINDOW, 0, 0, gc.ww, gc.wh,
                            NULL, NULL, inst, NULL);
    if (!gMain) return 1;
    gDpi = (int)GetDpiForWindow(gMain);
    fps_font();
    widths();
    relayout();
    rot_reset();
    make_settings();
    if (gc.wx != CW_USEDEFAULT) {
        SetRect(&gWin, gc.wx, gc.wy, gc.wx + gc.ww, gc.wy + gc.wh);
    } else {                                     /* beside the settings */
        RECT r;
        GetWindowRect(gSet, &r);
        SetRect(&gWin, r.right + S(12), r.top, r.right + S(12) + gc.ww, r.top + gc.wh);
    }
    ShowWindow(gSet, SW_SHOW);
    SetForegroundWindow(gSet);
    if (wcsstr(cmd, L"/full")) show_stripes(1);          /* shortcuts: open the stripes at once */
    else if (wcsstr(cmd, L"/window")) show_stripes(0);

    for (;;) {
        LARGE_INTEGER a, b;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { bright_end(); return (int)msg.wParam; }
            if (gSet && IsDialogMessageW(gSet, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (gPaused || !IsWindowVisible(gMain) || IsIconic(gMain)) {
            gLast = 0;
            WaitMessage();
            continue;
        }
        QueryPerformanceCounter(&a);
        /* the frame rate cap skips whole frames: the work is done only once per 1/cap seconds */
        if (kCap[gc.cap] && gLast && (a.QuadPart - gLast) * 1000 < (1000 / kCap[gc.cap] - 2) * gFreq) {
            frame_wait();
            continue;
        }
        /* a frame that was drawn has waited for the sync already (the present blocks); otherwise wait here */
        if (!tick()) { frame_wait(); continue; }
        QueryPerformanceCounter(&b);
        if ((b.QuadPart - a.QuadPart) * 1000 < 2 * gFreq) frame_wait();   /* the present did not wait for the sync (Wine) */
    }
}
