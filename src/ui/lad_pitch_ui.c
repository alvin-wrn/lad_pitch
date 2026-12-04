#include "vst3/lad_pitch_plugin.h"
#include "ui/lad_icon_data.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COL_STAGE      RGB(16, 16, 18)
#define COL_CARD       RGB(23, 23, 27)
#define COL_CONTROL    RGB(35, 35, 42)
#define COL_HOVER      RGB(48, 48, 58)
#define COL_TEXT       RGB(244, 244, 246)
#define COL_TEXT_SOFT  RGB(198, 198, 210)
#define COL_MUTED      RGB(132, 132, 146)
#define COL_MAGENTA    RGB(157, 23, 77)
#define COL_MAGENTA_HI RGB(219, 39, 119)
#define COL_GREEN      RGB(74, 222, 128)
#define COL_RED        RGB(220, 58, 68)

typedef struct LadPitchView {
    Steinberg_IPlugView iface;
    volatile LONG       ref_count;
    LadPitchPlugin*     plug;
    HWND                hwnd;
    HFONT               f_title, f_bold, f_reg, f_xs;

    int  mx, my;
    int  drag_sl;   /* 1=pitch, 2=mix */
    int  edit_mode; /* 0=none, 1=pitch_val, 2=pitch_lo, 3=pitch_hi */
    char edit_buf[32];

    RECT r_bypass, r_snap;
    RECT r_pitch_lo, r_pitch_sl, r_pitch_hi, r_pitch_val;
    RECT r_mix_sl;
    RECT r_presets[6];
} LadPitchView;

static void fill_rect_solid(HDC hdc, RECT r, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

static void fill_round(HDC hdc, RECT r, COLORREF c, int rad) {
    HBRUSH br = CreateSolidBrush(c);
    HPEN   pn = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pn);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pn);
}

static void draw_txt(HDC hdc, RECT r, const char* s, COLORREF c, HFONT f, UINT fmt) {
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, c);
    HGDIOBJ of = SelectObject(hdc, f);
    wchar_t ws[192];
    MultiByteToWideChar(CP_UTF8, 0, s, -1, ws, 192);
    DrawTextW(hdc, ws, -1, &r, fmt | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(hdc, of);
}

static void draw_tb_icon_dib(uint32_t* dib, int W, int H, int dx, int dy) {
    for (int sy = 0; sy < LAD_TB_ICON_SIZE; ++sy) {
        int py = dy + sy;
        if (py < 0 || py >= H) continue;
        for (int sx = 0; sx < LAD_TB_ICON_SIZE; ++sx) {
            int px = dx + sx;
            if (px < 0 || px >= W) continue;
            uint32_t s = kLadTbIconBGRA[sy * LAD_TB_ICON_SIZE + sx];
            uint32_t sa = (s >> 24) & 0xFFu;
            if (sa == 0) continue;
            if (sa == 255) {
                dib[py * W + px] = s & 0x00FFFFFFu;
            } else {
                uint32_t d = dib[py * W + px];
                uint32_t ia = 255u - sa;
                uint32_t sr = (s >> 16) & 0xFFu, sg = (s >> 8) & 0xFFu, sb = s & 0xFFu;
                uint32_t dr = (d >> 16) & 0xFFu, dg = (d >> 8) & 0xFFu, db = d & 0xFFu;
                uint32_t rr = (sr * sa + dr * ia) / 255u;
                uint32_t rg = (sg * sa + dg * ia) / 255u;
                uint32_t rb = (sb * sa + db * ia) / 255u;
                dib[py * W + px] = (rr << 16) | (rg << 8) | rb;
            }
        }
    }
}

static void draw_slider(HDC hdc, RECT r, float val, float lo, float hi, bool ticks, bool center_zero) {
    int cy = (r.top + r.bottom) / 2;
    fill_round(hdc, (RECT){ r.left, cy - 3, r.right, cy + 3 }, COL_CONTROL, 4);
    float span = hi - lo;
    if (span < 0.0001f) span = 1.0f;
    if (ticks) {
        HPEN tp = CreatePen(PS_SOLID, 1, RGB(66, 66, 78));
        HGDIOBJ op = SelectObject(hdc, tp);
        for (int i = 0; i <= 8; ++i) {
            int tx = r.left + (int)((float)(r.right - r.left) * ((float)i / 8.0f));
            MoveToEx(hdc, tx, cy - 8, NULL);
            LineTo(hdc, tx, cy + 8);
        }
        SelectObject(hdc, op);
        DeleteObject(tp);
    }
    float norm = (val - lo) / span;
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    int kx = r.left + (int)(norm * (float)(r.right - r.left));
    if (center_zero && lo < 0.0f && hi > 0.0f) {
        float zn = (0.0f - lo) / span;
        int zx = r.left + (int)(zn * (float)(r.right - r.left));
        int fl = (kx < zx) ? kx : zx, fr = (kx > zx) ? kx : zx;
        if (fr > fl) fill_round(hdc, (RECT){ fl, cy - 3, fr, cy + 3 }, COL_MAGENTA_HI, 4);
    } else if (kx > r.left) {
        fill_round(hdc, (RECT){ r.left, cy - 3, kx, cy + 3 }, COL_MAGENTA_HI, 4);
    }
    fill_round(hdc, (RECT){ kx - 4, cy - 9, kx + 4, cy + 9 }, COL_TEXT, 4);
}

static void paint_view(HWND hwnd, LadPitchView* v) {
    PAINTSTRUCT ps;
    HDC hdc_win = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;

    HDC hdc = CreateCompatibleDC(hdc_win);
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = W;
    bmi.bmiHeader.biHeight      = -H;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    uint32_t* dib = NULL;
    HBITMAP bmp = CreateDIBSection(hdc_win, &bmi, DIB_RGB_COLORS, (void**)&dib, NULL, 0);
    if (!bmp || !dib) { DeleteDC(hdc); EndPaint(hwnd, &ps); return; }
    HGDIOBJ ob = SelectObject(hdc, bmp);

    LadPitchPlugin* p = v->plug;
    POINT mpt = { v->mx, v->my };

    fill_rect_solid(hdc, rc, COL_STAGE);
    fill_rect_solid(hdc, (RECT){ 0, 0, W, 44 }, COL_CARD);
    GdiFlush();
    draw_tb_icon_dib(dib, W, H, 14, 12);
    draw_txt(hdc, (RECT){ 42, 6, 180, 38 }, "LAD Pitch", COL_TEXT, v->f_title, DT_LEFT | DT_VCENTER);
    draw_txt(hdc, (RECT){ 140, 8, W - 120, 38 }, "Zero-Latency Polyphonic Pitch Shifter", COL_MUTED, v->f_xs, DT_LEFT | DT_VCENTER);

    v->r_bypass = (RECT){ W - 102, 10, W - 16, 34 };
    fill_round(hdc, v->r_bypass, p->bypass ? COL_RED : (PtInRect(&v->r_bypass, mpt) ? COL_HOVER : COL_CONTROL), 5);
    draw_txt(hdc, v->r_bypass, p->bypass ? "Bypassed" : "Active", p->bypass ? COL_TEXT : COL_GREEN, v->f_xs, DT_CENTER | DT_VCENTER);

    /* Pitch Row */
    int y1 = 64;
    draw_txt(hdc, (RECT){ 18, y1, 70, y1 + 26 }, "Pitch", COL_TEXT_SOFT, v->f_bold, DT_LEFT | DT_VCENTER);
    char plo[40], phi[40], pval[40];
    if (v->edit_mode == 2) snprintf(plo, sizeof(plo), "%s_", v->edit_buf); else snprintf(plo, sizeof(plo), "%g", p->pitch_lo);
    if (v->edit_mode == 3) snprintf(phi, sizeof(phi), "%s_", v->edit_buf); else snprintf(phi, sizeof(phi), "%g", p->pitch_hi);
    if (v->edit_mode == 1) snprintf(pval, sizeof(pval), "%s_", v->edit_buf); else snprintf(pval, sizeof(pval), "%+.2f st", p->pitch_st);

    v->r_pitch_lo  = (RECT){ 72, y1 + 2, 118, y1 + 24 };
    v->r_pitch_sl  = (RECT){ 126, y1, W - 196, y1 + 26 };
    v->r_pitch_hi  = (RECT){ W - 188, y1 + 2, W - 142, y1 + 24 };
    v->r_snap      = (RECT){ W - 134, y1 + 2, W - 106, y1 + 24 };
    v->r_pitch_val = (RECT){ W - 98,  y1 + 1, W - 16,  y1 + 25 };

    fill_round(hdc, v->r_pitch_lo, v->edit_mode == 2 ? COL_HOVER : COL_CONTROL, 4);
    draw_txt(hdc, v->r_pitch_lo, plo, COL_TEXT_SOFT, v->f_xs, DT_CENTER | DT_VCENTER);
    draw_slider(hdc, v->r_pitch_sl, p->pitch_st, p->pitch_lo, p->pitch_hi, true, true);
    fill_round(hdc, v->r_pitch_hi, v->edit_mode == 3 ? COL_HOVER : COL_CONTROL, 4);
    draw_txt(hdc, v->r_pitch_hi, phi, COL_TEXT_SOFT, v->f_xs, DT_CENTER | DT_VCENTER);
    fill_round(hdc, v->r_snap, p->snap ? COL_MAGENTA : COL_CONTROL, 4);
    draw_txt(hdc, v->r_snap, "S", COL_TEXT, v->f_xs, DT_CENTER | DT_VCENTER);
    fill_round(hdc, v->r_pitch_val, v->edit_mode == 1 ? COL_HOVER : COL_CONTROL, 4);
    draw_txt(hdc, v->r_pitch_val, pval, COL_TEXT, v->f_xs, DT_CENTER | DT_VCENTER);

    /* Dry/Wet Row */
    int y2 = 108;
    draw_txt(hdc, (RECT){ 18, y2, 108, y2 + 24 }, "Pitch Dry/Wet", COL_TEXT_SOFT, v->f_xs, DT_LEFT | DT_VCENTER);
    v->r_mix_sl = (RECT){ 126, y2, W - 106, y2 + 24 };
    draw_slider(hdc, v->r_mix_sl, p->dry_wet, 0.0f, 1.0f, false, false);
    char mval[24];
    snprintf(mval, sizeof(mval), "%.0f %%", p->dry_wet * 100.0f);
    draw_txt(hdc, (RECT){ W - 98, y2, W - 16, y2 + 24 }, mval, COL_TEXT, v->f_xs, DT_CENTER | DT_VCENTER);

    /* Quick Presets */
    int y3 = 152;
    draw_txt(hdc, (RECT){ 18, y3, 86, y3 + 26 }, "Presets", COL_MUTED, v->f_xs, DT_LEFT | DT_VCENTER);
    static const char* kPreLbl[6] = { "-12 st", "-5 st", "-0.40 st", "0 st", "+7 st", "+12 st" };
    static const float kPreVal[6] = { -12.0f, -5.0f, -0.40f, 0.0f, 7.0f, 12.0f };
    int px = 90, pw = 66;
    for (int i = 0; i < 6; ++i) {
        v->r_presets[i] = (RECT){ px + i * (pw + 6), y3, px + i * (pw + 6) + pw, y3 + 26 };
        bool act = fabsf(p->pitch_st - kPreVal[i]) < 0.02f;
        bool hov = PtInRect(&v->r_presets[i], mpt);
        fill_round(hdc, v->r_presets[i], act ? COL_MAGENTA : (hov ? COL_HOVER : COL_CONTROL), 5);
        draw_txt(hdc, v->r_presets[i], kPreLbl[i], act ? COL_TEXT : COL_TEXT_SOFT, v->f_xs, DT_CENTER | DT_VCENTER);
    }

    /* Footer Meters & Hint */
    fill_rect_solid(hdc, (RECT){ 0, H - 44, W, H }, COL_CARD);
    float ip = p->in_peak; if (ip > 1.0f) ip = 1.0f;
    float op = p->out_peak; if (op > 1.0f) op = 1.0f;
    char mbuf[64];
    snprintf(mbuf, sizeof(mbuf), "In: %.0f%%   |   Out: %.0f%%", ip * 100.0f, op * 100.0f);
    draw_txt(hdc, (RECT){ 18, H - 34, 210, H - 10 }, mbuf, COL_MUTED, v->f_xs, DT_LEFT | DT_VCENTER);
    draw_txt(hdc, (RECT){ 216, H - 34, W - 18, H - 10 }, "Double-click slider to reset  |  Click value to type", COL_MUTED, v->f_xs, DT_RIGHT | DT_VCENTER);

    BitBlt(hdc_win, 0, 0, W, H, hdc, 0, 0, SRCCOPY);
    SelectObject(hdc, ob);
    DeleteObject(bmp);
    DeleteDC(hdc);
    EndPaint(hwnd, &ps);
}

static void apply_slider(LadPitchView* v, int x) {
    LadPitchPlugin* p = v->plug;
    if (v->drag_sl == 1) {
        RECT r = v->r_pitch_sl;
        float norm = (float)(x - r.left) / (float)(r.right - r.left);
        if (norm < 0.0f) norm = 0.0f;
        if (norm > 1.0f) norm = 1.0f;
        float val = p->pitch_lo + norm * (p->pitch_hi - p->pitch_lo);
        if (p->snap) {
            float nr = roundf(val);
            if (fabsf(val - nr) < 0.40f) val = nr;
        }
        p->pitch_st = val;
        lad_pitch_notify_host_param(p, kParamPitch, lad_pitch_get_param_norm(p, kParamPitch), 1);
    } else if (v->drag_sl == 2) {
        RECT r = v->r_mix_sl;
        float norm = (float)(x - r.left) / (float)(r.right - r.left);
        if (norm < 0.0f) norm = 0.0f;
        if (norm > 1.0f) norm = 1.0f;
        p->dry_wet = norm;
        lad_pitch_notify_host_param(p, kParamMix, (double)norm, 1);
    }
}

static void commit_edit(LadPitchView* v) {
    if (v->edit_mode == 0) return;
    if (v->edit_buf[0] == '\0') { v->edit_mode = 0; return; }
    char* endp = NULL;
    float val = strtof(v->edit_buf, &endp);
    if (endp == v->edit_buf || !isfinite(val)) { v->edit_mode = 0; return; }
    LadPitchPlugin* p = v->plug;
    if (v->edit_mode == 1) {
        if (val < -48.0f) val = -48.0f;
        if (val >  48.0f) val =  48.0f;
        p->pitch_st = val;
        if (val < p->pitch_lo) p->pitch_lo = val;
        if (val > p->pitch_hi) p->pitch_hi = val;
        double n = lad_pitch_get_param_norm(p, kParamPitch);
        lad_pitch_notify_host_param(p, kParamPitch, n, 0);
        lad_pitch_notify_host_param(p, kParamPitch, n, 1);
        lad_pitch_notify_host_param(p, kParamPitch, n, 2);
    } else if (v->edit_mode == 2) {
        if (val < -48.0f) val = -48.0f;
        if (val < p->pitch_hi - 0.1f) p->pitch_lo = val;
    } else if (v->edit_mode == 3) {
        if (val > 48.0f) val = 48.0f;
        if (val > p->pitch_lo + 0.1f) p->pitch_hi = val;
    }
    v->edit_mode = 0;
}

static LRESULT CALLBACK view_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LadPitchView* v = (LadPitchView*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
            v = (LadPitchView*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)v);
            v->f_title = CreateFontW(17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            v->f_bold  = CreateFontW(14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            v->f_reg   = CreateFontW(14, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            v->f_xs    = CreateFontW(13, 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            SetTimer(hwnd, 1, 33, NULL);
            return 0;
        }
        case WM_TIMER:
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            if (v) paint_view(hwnd, v);
            return 0;
        case WM_CHAR:
            if (v && v->edit_mode > 0) {
                wchar_t ch = (wchar_t)wp;
                if (ch == '\r') commit_edit(v);
                else if (ch == 27) v->edit_mode = 0;
                else if (ch == '\b') { size_t n = strlen(v->edit_buf); if (n > 0) v->edit_buf[n - 1] = '\0'; }
                else if ((ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '+') {
                    size_t n = strlen(v->edit_buf);
                    if (n + 1 < sizeof(v->edit_buf)) { v->edit_buf[n] = (char)ch; v->edit_buf[n + 1] = '\0'; }
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            if (v) {
                v->mx = (int)(short)LOWORD(lp);
                v->my = (int)(short)HIWORD(lp);
                if (v->drag_sl > 0) apply_slider(v, v->mx);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONDBLCLK: {
            if (!v) break;
            POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
            LadPitchPlugin* p = v->plug;
            if (PtInRect(&v->r_pitch_sl, pt)) {
                p->pitch_st = 0.0f;
                if (0.0f < p->pitch_lo) p->pitch_lo = 0.0f;
                if (0.0f > p->pitch_hi) p->pitch_hi = 0.0f;
                double n = lad_pitch_get_param_norm(p, kParamPitch);
                lad_pitch_notify_host_param(p, kParamPitch, n, 0);
                lad_pitch_notify_host_param(p, kParamPitch, n, 1);
                lad_pitch_notify_host_param(p, kParamPitch, n, 2);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (PtInRect(&v->r_mix_sl, pt)) {
                p->dry_wet = 1.0f;
                lad_pitch_notify_host_param(p, kParamMix, 1.0, 0);
                lad_pitch_notify_host_param(p, kParamMix, 1.0, 1);
                lad_pitch_notify_host_param(p, kParamMix, 1.0, 2);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (!v) break;
            POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
            LadPitchPlugin* p = v->plug;
            SetFocus(hwnd);
            if (v->edit_mode > 0) commit_edit(v);

            if (PtInRect(&v->r_bypass, pt)) {
                p->bypass = p->bypass ? 0 : 1;
                double n = p->bypass ? 1.0 : 0.0;
                lad_pitch_notify_host_param(p, kParamBypass, n, 0);
                lad_pitch_notify_host_param(p, kParamBypass, n, 1);
                lad_pitch_notify_host_param(p, kParamBypass, n, 2);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (PtInRect(&v->r_snap, pt)) {
                p->snap = p->snap ? 0 : 1;
                double n = p->snap ? 1.0 : 0.0;
                lad_pitch_notify_host_param(p, kParamSnap, n, 0);
                lad_pitch_notify_host_param(p, kParamSnap, n, 1);
                lad_pitch_notify_host_param(p, kParamSnap, n, 2);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (PtInRect(&v->r_pitch_val, pt)) { v->edit_mode = 1; v->edit_buf[0] = '\0'; InvalidateRect(hwnd, NULL, FALSE); return 0; }
            if (PtInRect(&v->r_pitch_lo, pt))  { v->edit_mode = 2; v->edit_buf[0] = '\0'; InvalidateRect(hwnd, NULL, FALSE); return 0; }
            if (PtInRect(&v->r_pitch_hi, pt))  { v->edit_mode = 3; v->edit_buf[0] = '\0'; InvalidateRect(hwnd, NULL, FALSE); return 0; }

            if (PtInRect(&v->r_pitch_sl, pt)) {
                v->drag_sl = 1;
                SetCapture(hwnd);
                lad_pitch_notify_host_param(p, kParamPitch, lad_pitch_get_param_norm(p, kParamPitch), 0);
                apply_slider(v, pt.x);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (PtInRect(&v->r_mix_sl, pt)) {
                v->drag_sl = 2;
                SetCapture(hwnd);
                lad_pitch_notify_host_param(p, kParamMix, (double)p->dry_wet, 0);
                apply_slider(v, pt.x);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            static const float kPreVal[6] = { -12.0f, -5.0f, -0.40f, 0.0f, 7.0f, 12.0f };
            for (int i = 0; i < 6; ++i) {
                if (PtInRect(&v->r_presets[i], pt)) {
                    p->pitch_st = kPreVal[i];
                    if (kPreVal[i] < p->pitch_lo) p->pitch_lo = kPreVal[i];
                    if (kPreVal[i] > p->pitch_hi) p->pitch_hi = kPreVal[i];
                    double n = lad_pitch_get_param_norm(p, kParamPitch);
                    lad_pitch_notify_host_param(p, kParamPitch, n, 0);
                    lad_pitch_notify_host_param(p, kParamPitch, n, 1);
                    lad_pitch_notify_host_param(p, kParamPitch, n, 2);
                    InvalidateRect(hwnd, NULL, FALSE);
                    return 0;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (v && v->drag_sl > 0) {
                Steinberg_Vst_ParamID pid = (v->drag_sl == 1) ? kParamPitch : kParamMix;
                lad_pitch_notify_host_param(v->plug, pid, lad_pitch_get_param_norm(v->plug, pid), 2);
                v->drag_sl = 0;
                ReleaseCapture();
            }
            return 0;
        case WM_DESTROY:
            if (v) {
                KillTimer(hwnd, 1);
                DeleteObject(v->f_title);
                DeleteObject(v->f_bold);
                DeleteObject(v->f_reg);
                DeleteObject(v->f_xs);
                v->hwnd = NULL;
            }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---------------- Steinberg IPlugView ---------------- */

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_qi(void* T, const Steinberg_TUID iid, void** obj) {
    if (!obj) return Steinberg_kInvalidArgument;
    if (memcmp(iid, Steinberg_FUnknown_iid, 16) == 0 || memcmp(iid, Steinberg_IPlugView_iid, 16) == 0) {
        *obj = T;
        InterlockedIncrement(&((LadPitchView*)T)->ref_count);
        return Steinberg_kResultOk;
    }
    *obj = NULL;
    return Steinberg_kNoInterface;
}
static Steinberg_uint32 SMTG_STDMETHODCALLTYPE pv_addref(void* T) { return (Steinberg_uint32)InterlockedIncrement(&((LadPitchView*)T)->ref_count); }
static Steinberg_uint32 SMTG_STDMETHODCALLTYPE pv_release(void* T) {
    LadPitchView* v = (LadPitchView*)T;
    LONG r = InterlockedDecrement(&v->ref_count);
    if (r == 0) {
        if (v->hwnd) DestroyWindow(v->hwnd);
        free(v);
    }
    return (Steinberg_uint32)r;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_is_plat(void* T, Steinberg_FIDString type) {
    (void)T;
    return (type && strcmp(type, "HWND") == 0) ? Steinberg_kResultOk : Steinberg_kResultFalse;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_attached(void* T, void* parent, Steinberg_FIDString type) {
    LadPitchView* v = (LadPitchView*)T;
    if (!parent || !type || strcmp(type, "HWND") != 0) return Steinberg_kInvalidArgument;
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {0};
        wc.style         = CS_DBLCLKS;
        wc.lpfnWndProc   = view_wnd_proc;
        wc.hInstance     = GetModuleHandleW(NULL);
        wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"LadPitchVst3View";
        RegisterClassW(&wc);
        reg = true;
    }
    v->hwnd = CreateWindowExW(0, L"LadPitchVst3View", L"LAD Pitch",
                              WS_CHILD | WS_VISIBLE,
                              0, 0, LAD_VST3_W, LAD_VST3_H,
                              (HWND)parent, NULL, GetModuleHandleW(NULL), v);
    return v->hwnd ? Steinberg_kResultOk : Steinberg_kResultFalse;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_removed(void* T) {
    LadPitchView* v = (LadPitchView*)T;
    if (v->hwnd) { DestroyWindow(v->hwnd); v->hwnd = NULL; }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_wheel(void* T, float distance) {
    LadPitchView* v = (LadPitchView*)T;
    LadPitchPlugin* p = v->plug;
    float step = p->snap ? 1.0f : 0.25f;
    float nv = p->pitch_st + (distance > 0.0f ? step : -step);
    if (nv < -48.0f) nv = -48.0f;
    if (nv >  48.0f) nv =  48.0f;
    p->pitch_st = nv;
    double n = lad_pitch_get_param_norm(p, kParamPitch);
    lad_pitch_notify_host_param(p, kParamPitch, n, 0);
    lad_pitch_notify_host_param(p, kParamPitch, n, 1);
    lad_pitch_notify_host_param(p, kParamPitch, n, 2);
    if (v->hwnd) InvalidateRect(v->hwnd, NULL, FALSE);
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_keydown(void* T, Steinberg_char16 k, Steinberg_int16 kc, Steinberg_int16 mod) { (void)T;(void)k;(void)kc;(void)mod; return Steinberg_kResultFalse; }
static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_keyup(void* T, Steinberg_char16 k, Steinberg_int16 kc, Steinberg_int16 mod)   { (void)T;(void)k;(void)kc;(void)mod; return Steinberg_kResultFalse; }

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_get_size(void* T, struct Steinberg_ViewRect* size) {
    (void)T;
    if (!size) return Steinberg_kInvalidArgument;
    size->left = 0; size->top = 0; size->right = LAD_VST3_W; size->bottom = LAD_VST3_H;
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_on_size(void* T, struct Steinberg_ViewRect* newSize) {
    LadPitchView* v = (LadPitchView*)T;
    if (v->hwnd && newSize) {
        SetWindowPos(v->hwnd, NULL, 0, 0, newSize->right - newSize->left, newSize->bottom - newSize->top, SWP_NOZORDER | SWP_NOMOVE);
    }
    return Steinberg_kResultOk;
}

static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_on_focus(void* T, Steinberg_TBool state) { (void)T; (void)state; return Steinberg_kResultOk; }
static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_set_frame(void* T, struct Steinberg_IPlugFrame* frame) { (void)T; (void)frame; return Steinberg_kResultOk; }
static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_can_resize(void* T) { (void)T; return Steinberg_kResultFalse; }
static Steinberg_tresult SMTG_STDMETHODCALLTYPE pv_check_size(void* T, struct Steinberg_ViewRect* rect) {
    (void)T;
    if (!rect) return Steinberg_kInvalidArgument;
    rect->right = rect->left + LAD_VST3_W;
    rect->bottom = rect->top + LAD_VST3_H;
    return Steinberg_kResultOk;
}

static Steinberg_IPlugViewVtbl g_pv_vtbl = {
    pv_qi, pv_addref, pv_release,
    pv_is_plat, pv_attached, pv_removed,
    pv_wheel, pv_keydown, pv_keyup,
    pv_get_size, pv_on_size, pv_on_focus,
    pv_set_frame, pv_can_resize, pv_check_size
};

struct Steinberg_IPlugView* lad_pitch_create_view(LadPitchPlugin* p) {
    LadPitchView* v = (LadPitchView*)calloc(1, sizeof(LadPitchView));
    if (!v) return NULL;
    v->iface.lpVtbl = &g_pv_vtbl;
    v->ref_count = 1;
    v->plug = p;
    return &v->iface;
}
