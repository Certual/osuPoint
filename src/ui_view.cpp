#pragma code_seg(".text$cold")
#include "ui_view.h"
#include "config_manager.h"
#include "driver_pipeline.h"
#include "platform.h"

HWND g_hwnd = NULL;
bool g_guiReady = false;
bool g_isUpdatingUI = false;
bool g_backingDirty = true;

HFONT g_hFont = NULL;
HFONT g_hFontSmall = NULL;
HFONT g_hFontClassic = NULL;
HFONT g_hFontTiny = NULL;
NOTIFYICONDATAA g_nid = { 0 };
static HICON s_hCustomIcon = NULL;

HWND btnTabMain = NULL, btnTabSettings = NULL, btnTabMisc = NULL;
HWND btnSubTune = NULL, btnSubLook = NULL, btnSubTheme = NULL;
HWND lblMon = NULL, hCboMon = NULL;
WNDPROC g_origCboProc = NULL;
HWND lblPreset = NULL, hCboPreset = NULL, btnSavePreset = NULL, btnDelPreset = NULL;
HWND lblW = NULL, hW = NULL, lblH = NULL, hH = NULL, lblCX = NULL, hCX = NULL, lblCY = NULL, hCY = NULL, lblRot = NULL, hRot = NULL;
HWND chkRatio = NULL, hRatio = NULL, btnAutoRatio = NULL, btnArea = NULL;
HWND chkLockDrag = NULL;
HWND chkClipArea = NULL;
HWND chkPenClick = NULL;
HWND chkAntiAlias = NULL;
HWND chkDebugMode = NULL;
HWND chkStartWin = NULL;
HWND btnPluginManager = NULL;
HWND chkPluginsBypass = NULL;
HWND chkAreaText = NULL;
HWND chkAreaArrows = NULL;

static void ShowPluginManager(HWND parent);
static void UpdatePluginManagerTheme();
HWND chkOutline = NULL;
HWND btnOutlineOpacity = NULL;
HWND btnAreaOpacity = NULL;
HWND chkUnlockLimits = NULL;
HWND lblStyle = NULL, hCboStyle = NULL;
HWND lblBlurType = NULL, hCboBlurType = NULL;
HWND chkExtrapolate = NULL;
HWND lblExtraLead = NULL, btnExtraDec = NULL, btnExtraVal = NULL, btnExtraInc = NULL;
HWND lblAntiNoise = NULL, btnAntiNoiseVal = NULL;
HWND lblMotionFilter = NULL, btnMotionFilterVal = NULL;
HWND lblPalette = NULL, hCboPalette = NULL, btnPickPalette = NULL, btnSavePalette = NULL, btnDelPalette = NULL;
HWND lblBaseTheme = NULL, hCboBaseTheme = NULL;
HWND btnSetBg = NULL, btnClearBg = NULL, chkCopyBgImage = NULL, chkDeleteOldBg = NULL;
HWND lblOpacity = NULL, btnOpacityDec = NULL, btnOpacityVal = NULL, btnOpacityInc = NULL;
HWND lblBlur = NULL, btnBlurDec = NULL, btnBlurVal = NULL, btnBlurInc = NULL;
HWND lblRatioPrec = NULL, btnRatioPrecDec = NULL, btnRatioPrecVal = NULL, btnRatioPrecInc = NULL;
HWND lblSpin = NULL, btnSpinDec = NULL, btnSpinVal = NULL, btnSpinInc = NULL;
HWND btnReset = NULL, btnHelp = NULL;
HWND g_hHelpWnd = NULL;
static WNDPROC s_origEditProc = NULL;
static WNDPROC g_origDragValProc = NULL;
TransformConfig g_transformConfig{};

double g_uiScale = 1.0;

constexpr int BASE_WIDTH = 640;
constexpr int BASE_HEIGHT = 330;

constexpr int LEFT_CARD_X = 10;
constexpr int LEFT_CARD_Y = 10;
constexpr int LEFT_CARD_W = 296;
constexpr int LEFT_CARD_H = 310;

constexpr int RIGHT_CARD_X = 316;
constexpr int RIGHT_CARD_Y = 10;
constexpr int RIGHT_CARD_W = 314;
constexpr int RIGHT_CARD_H = 310;

constexpr int PREVIEW_X = 326;
constexpr int PREVIEW_Y = 20;
constexpr int PREVIEW_MAX_W = 294;
constexpr int PREVIEW_MAX_H = 290;
constexpr int BEZEL = 6;

static ULONG_PTR g_gdiplusToken = 0;
static Gdiplus::Bitmap* s_pOriginalBgBitmap = nullptr;
static Gdiplus::Bitmap* s_pBgBitmap = nullptr;
static HDC s_hBackingDC = NULL;
static HBITMAP s_hBackingBm = NULL;
static HBITMAP s_hBackingOldBm = NULL;
static int s_backingW = 0;
static int s_backingH = 0;

static HDC s_hMemDC = NULL;
static HBITMAP s_hMemBm = NULL;
static HBITMAP s_hMemOldBm = NULL;
static int s_memW = 0;
static int s_memH = 0;

static void FreeMemBuffer() {
    if (s_hMemDC) {
        if (s_hMemOldBm) {
            SelectObject(s_hMemDC, s_hMemOldBm);
            s_hMemOldBm = NULL;
        }
        if (s_hMemBm) {
            DeleteObject(s_hMemBm);
            s_hMemBm = NULL;
        }
        DeleteDC(s_hMemDC);
        s_hMemDC = NULL;
        s_memW = 0;
        s_memH = 0;
    }
}

static void FreeBackingBuffer() {
    FreeMemBuffer();
    if (s_hBackingDC) {
        if (s_hBackingOldBm) {
            SelectObject(s_hBackingDC, s_hBackingOldBm);
            s_hBackingOldBm = NULL;
        }
        if (s_hBackingBm) {
            DeleteObject(s_hBackingBm);
            s_hBackingBm = NULL;
        }
        DeleteDC(s_hBackingDC);
        s_hBackingDC = NULL;
        s_backingW = 0;
        s_backingH = 0;
    }
}

static HWND s_pressedCtrl = NULL;
static bool s_isDraggingVal = false;
static POINT s_dragValStartPt = { 0, 0 };

// --- Smooth theme transition (Base/Theme change) ---
static ThemeTokens s_themeFrom, s_themeTo;
static UINT s_themeAnimStart = 0;
static bool s_themeAnim = false;
static constexpr UINT THEME_ANIM_TIMER_ID = 4242;
static constexpr UINT THEME_ANIM_MS = 280;

static COLORREF LerpColorref(COLORREF a, COLORREF b, double p) noexcept {
    return RGB(
        static_cast<BYTE>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * p),
        static_cast<BYTE>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * p),
        static_cast<BYTE>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * p));
}

void BeginThemeTransition(const ThemeTokens& from) noexcept {
    if (!g_hwnd) return;
    s_themeFrom = from;
    s_themeTo = g_theme;
    s_themeAnimStart = GetTickCount();
    if (!s_themeAnim) {
        s_themeAnim = true;
        SetTimer(g_hwnd, THEME_ANIM_TIMER_ID, 16, nullptr);
    }
}

static BYTE GetEffectiveCardAlphaByte() noexcept {
    return (g_uiOpacity >= 100) ? 255 : static_cast<BYTE>(std::clamp(static_cast<int>(std::round(g_uiOpacity * 2.55)), 0, 255));
}

static BYTE GetEffectiveOutlineAlphaByte() noexcept {
    if (g_uiOutlineOpacity != 0) {
        if (s_pBgBitmap && g_uiOpacity < 100) {
            return static_cast<BYTE>(std::clamp(static_cast<int>(std::round(g_uiOpacity * 2.55)), 24, 255));
        }
        // 100% opacity must look fully opaque - scale linearly to 255
        return static_cast<BYTE>(std::clamp(static_cast<int>(std::round(g_uiOpacity * 2.55)), 24, 255));
    }
    return 255;
}

static COLORREF BlendColor(COLORREF fg, COLORREF bg, BYTE alpha) noexcept {
    int a = static_cast<int>(alpha);
    int inv = 255 - a;
    int r = (GetRValue(fg) * a + GetRValue(bg) * inv) / 255;
    int g = (GetGValue(fg) * a + GetGValue(bg) * inv) / 255;
    int b = (GetBValue(fg) * a + GetBValue(bg) * inv) / 255;
    return RGB(r, g, b);
}

static void RenderBackingBuffer(HWND hwnd) {
    if (!hwnd) return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    if (!s_hBackingDC || w != s_backingW || h != s_backingH) {
        FreeBackingBuffer();
        HDC screenDC = GetDC(hwnd);
        s_hBackingDC = CreateCompatibleDC(screenDC);
        s_hBackingBm = CreateCompatibleBitmap(screenDC, w, h);
        s_hBackingOldBm = static_cast<HBITMAP>(SelectObject(s_hBackingDC, s_hBackingBm));
        s_backingW = w;
        s_backingH = h;
        ReleaseDC(hwnd, screenDC);
        g_backingDirty = true;
    }

    if (!g_backingDirty) return;

    FillRect(s_hBackingDC, &rc, g_hBrushBg);

    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int {
        return static_cast<int>(std::round(v * sc));
    };
    int cardRad = S(8);
    RECT leftCardRc = { S(LEFT_CARD_X), S(LEFT_CARD_Y), S(LEFT_CARD_X + LEFT_CARD_W), S(LEFT_CARD_Y + LEFT_CARD_H) };
    RECT rightCardRc = { S(RIGHT_CARD_X), S(RIGHT_CARD_Y), S(RIGHT_CARD_X + RIGHT_CARD_W), S(RIGHT_CARD_Y + RIGHT_CARD_H) };

    if (s_pBgBitmap) {
        // Cache the scaled image: GDI+ DrawImage at HQ bilinear over the whole
        // window is expensive, and this buffer is re-rendered every animation
        // tick / drag step. Rebuild the cache only when size or image changes.
        static HDC s_hBgScaledDC = nullptr;
        static HBITMAP s_hBgScaledBm = nullptr;
        static HBITMAP s_hBgScaledOld = nullptr;
        static int s_bgScaledW = 0, s_bgScaledH = 0;
        static const Gdiplus::Bitmap* s_pBgScaledFrom = nullptr;

        if (!s_hBgScaledDC) s_hBgScaledDC = CreateCompatibleDC(s_hBackingDC);
        if (!s_hBgScaledBm || s_bgScaledW != w || s_bgScaledH != h || s_pBgScaledFrom != s_pBgBitmap) {
            if (s_hBgScaledBm) {
                SelectObject(s_hBgScaledDC, s_hBgScaledOld);
                DeleteObject(s_hBgScaledBm);
                s_hBgScaledBm = nullptr;
            }
            s_hBgScaledBm = CreateCompatibleBitmap(s_hBackingDC, w, h);
            s_hBgScaledOld = static_cast<HBITMAP>(SelectObject(s_hBgScaledDC, s_hBgScaledBm));
            s_bgScaledW = w;
            s_bgScaledH = h;
            s_pBgScaledFrom = s_pBgBitmap;

            Gdiplus::Graphics g(s_hBgScaledDC);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

            const float imgW = static_cast<float>(s_pBgBitmap->GetWidth());
            const float imgH = static_cast<float>(s_pBgBitmap->GetHeight());
            if (imgW > 0.0f && imgH > 0.0f) {
                float targetAspect = static_cast<float>(w) / static_cast<float>(h);
                float imgAspect = imgW / imgH;

                float srcX = 0.0f, srcY = 0.0f, srcW = imgW, srcH = imgH;
                if (imgAspect > targetAspect) {
                    srcW = imgH * targetAspect;
                    srcX = (imgW - srcW) * 0.5f;
                } else if (imgAspect < targetAspect) {
                    srcH = imgW / targetAspect;
                    srcY = (imgH - srcH) * 0.5f;
                }

                g.DrawImage(s_pBgBitmap,
                            Gdiplus::RectF(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)),
                            srcX, srcY, srcW, srcH,
                            Gdiplus::UnitPixel);
            }
        }
        BitBlt(s_hBackingDC, 0, 0, w, h, s_hBgScaledDC, 0, 0, SRCCOPY);

        Gdiplus::Graphics g(s_hBackingDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        BYTE alpha = GetEffectiveCardAlphaByte();
        BYTE borderAlpha = (g_uiOutlineOpacity != 0) ? GetEffectiveOutlineAlphaByte() : alpha;
        COLORREF cardBgCol = g_theme.cardBg;
        Gdiplus::SolidBrush cardBrush(Gdiplus::Color(alpha, GetRValue(cardBgCol), GetGValue(cardBgCol), GetBValue(cardBgCol)));
        COLORREF cardBorderCol = g_theme.cardBorder;
        Gdiplus::Pen cardPen(Gdiplus::Color(borderAlpha, GetRValue(cardBorderCol), GetGValue(cardBorderCol), GetBValue(cardBorderCol)), 1.0f);

        const bool isClassicCards = (_stricmp(g_themeBase.c_str(), "classic") == 0);
        auto drawCard = [&](const RECT& cardRc) {
            float cx = static_cast<float>(cardRc.left);
            float cy = static_cast<float>(cardRc.top);
            float cw = static_cast<float>(cardRc.right - cardRc.left);
            float ch = static_cast<float>(cardRc.bottom - cardRc.top);
            if (isClassicCards) {
                // v0.1.0: sharp-cornered cards
                g.FillRectangle(&cardBrush, cx, cy, cw, ch);
                g.DrawRectangle(&cardPen, cx, cy, cw, ch);
                return;
            }
            float r = static_cast<float>(cardRad);
            float d = r * 2.0f;
            Gdiplus::GraphicsPath path;
            path.AddArc(cx, cy, d, d, 180.0f, 90.0f);
            path.AddArc(cx + cw - d, cy, d, d, 270.0f, 90.0f);
            path.AddArc(cx + cw - d, cy + ch - d, d, d, 0.0f, 90.0f);
            path.AddArc(cx, cy + ch - d, d, d, 90.0f, 90.0f);
            path.CloseFigure();
            g.FillPath(&cardBrush, &path);
            g.DrawPath(&cardPen, &path);
        };

        drawCard(leftCardRc);
        drawCard(rightCardRc);
    }
    else {
        COLORREF borderCol = (g_uiOutlineOpacity != 0)
            ? BlendColor(g_theme.cardBorder, g_theme.bg, GetEffectiveOutlineAlphaByte())
            : g_theme.cardBorder;
        HPEN borderPen = CreatePen(PS_SOLID, 1, borderCol);
        HGDIOBJ oldBrush = SelectObject(s_hBackingDC, g_hBrushCard);
        HGDIOBJ oldPen = SelectObject(s_hBackingDC, borderPen ? borderPen : g_hPenCardBorder);
        if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
            // v0.1.0: sharp-cornered cards
            Rectangle(s_hBackingDC, leftCardRc.left, leftCardRc.top, leftCardRc.right, leftCardRc.bottom);
            Rectangle(s_hBackingDC, rightCardRc.left, rightCardRc.top, rightCardRc.right, rightCardRc.bottom);
        } else {
            RoundRect(s_hBackingDC, leftCardRc.left, leftCardRc.top, leftCardRc.right, leftCardRc.bottom, cardRad, cardRad);
            RoundRect(s_hBackingDC, rightCardRc.left, rightCardRc.top, rightCardRc.right, rightCardRc.bottom, cardRad, cardRad);
        }
        SelectObject(s_hBackingDC, oldPen);
        SelectObject(s_hBackingDC, oldBrush);
        if (borderPen) DeleteObject(borderPen);
    }
    g_backingDirty = false;
}

static double GetBackingLuminance(int x, int y, int w, int h) {
    if (!s_hBackingDC || w <= 0 || h <= 0) {
        return g_isLightTheme ? 255.0 : 0.0;
    }
    int xs[3] = { x + w / 4, x + w / 2, x + (3 * w) / 4 };
    int ys[3] = { y + h / 4, y + h / 2, y + (3 * h) / 4 };
    double sumLum = 0.0;
    int samples = 0;
    for (int ix = 0; ix < 3; ++ix) {
        for (int iy = 0; iy < 3; ++iy) {
            COLORREF c = GetPixel(s_hBackingDC, xs[ix], ys[iy]);
            if (c != CLR_INVALID) {
                double lum = 0.299 * GetRValue(c) + 0.587 * GetGValue(c) + 0.114 * GetBValue(c);
                sumLum += lum;
                samples++;
            }
        }
    }
    return (samples > 0) ? (sumLum / samples) : (g_isLightTheme ? 255.0 : 0.0);
}

static int g_originX = 0;
static int g_originY = 0;
static double g_previewScale = 1.0;
static POINT g_previewCorners[4];
static POINT g_previewCenter;

enum class DragMode { None, Move, ResizeCorner0, ResizeCorner1, ResizeCorner2, ResizeCorner3 };
static DragMode g_dragMode = DragMode::None;
static POINT g_dragStartMouse{};
static double g_dragOrigW = 0, g_dragOrigH = 0, g_dragOrigCX = 0, g_dragOrigCY = 0;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void SetWindowTextIfChanged(HWND hCtrl, const std::string& newText) {
    if (!hCtrl) return;
    char currentText[256] = "";
    GetWindowTextA(hCtrl, currentText, sizeof(currentText));
    if (newText != currentText) {
        SetWindowTextA(hCtrl, newText.c_str());
    }
}

static void AdjustWindowRectForDpi(LPRECT prc, DWORD style, int dpi) noexcept {
    typedef BOOL(WINAPI* pfnAdjustWindowRectExForDpi)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static auto pAdjustForDpi = reinterpret_cast<pfnAdjustWindowRectExForDpi>(
        GetProcAddress(GetModuleHandleA("user32.dll"), "AdjustWindowRectExForDpi"));
    if (pAdjustForDpi) {
        pAdjustForDpi(prc, style, FALSE, 0, dpi);
    } else {
        AdjustWindowRect(prc, style, FALSE);
    }
}

static void TriggerBackingRedraw(HWND hwnd) {
    // Only the parent background changes here (opacity/backing pixels).
    // Children keep their own pixels; invalidating them on every step made
    // each control repaint at its own time - the staggered/tearing effect.
    if (s_isDraggingVal) {
        // Dragging a value field: skip the config write and the synchronous
        // full redraw per step; WM_LBUTTONUP does one final heavy pass.
        g_backingDirty = true;
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_NOCHILDREN | RDW_NOERASE);
        return;
    }
    SaveConfig();
    RenderBackingBuffer(hwnd);
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_NOCHILDREN | RDW_NOERASE);
    UpdatePluginManagerTheme();
}

void UpdateValues() {
    if (!g_guiReady || g_isUpdatingUI) return;

    double w = ParseInput(hW);
    double h = ParseInput(hH);
    double cx = ParseInput(hCX);
    double cy = ParseInput(hCY);
    double rot_deg = ParseInput(hRot);

    w = (std::max)(2.0, (std::min)(g_spec.phys_w, w));
    h = (std::max)(2.0, (std::min)(g_spec.phys_h, h));

    cx = (std::max)(0.0, (std::min)(g_spec.phys_w, cx));
    cy = (std::max)(0.0, (std::min)(g_spec.phys_h, cy));

    SetTransform(w, h, cx, cy, rot_deg, g_target_monitor_idx);

    SaveConfig();
    if (g_hwnd) {
        const double sc = g_uiScale;
        auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
        RECT rightCardRc = { S(RIGHT_CARD_X), S(RIGHT_CARD_Y), S(RIGHT_CARD_X + RIGHT_CARD_W), S(RIGHT_CARD_Y + RIGHT_CARD_H) };
        InvalidateRect(g_hwnd, &rightCardRc, FALSE);
    }
}

void AutoMatchRatio() {
    RECT rc = GetTargetMonitorRect(g_target_monitor_idx);
    int monW = (g_disp_w > 0) ? g_disp_w : (rc.right - rc.left);
    int monH = (g_disp_h > 0) ? g_disp_h : (rc.bottom - rc.top);
    if (monW <= 0 || monH <= 0) {
        monW = 1920;
        monH = 1080;
    }

    auto gcd = [](int a, int b) {
        while (b) { int t = b; b = a % b; a = t; }
        return a;
    };
    int g = gcd(monW, monH);
    int rw = monW / g;
    int rh = monH / g;

    char buf[32];
    if (rw > 64 || rh > 64) {
        std::string fr = FormatRatio(static_cast<double>(monW) / monH, g_ratioPrecision);
        strncpy_s(buf, sizeof(buf), fr.c_str(), _TRUNCATE);
    }
    else {
        snprintf(buf, sizeof(buf), "%d:%d", rw, rh);
    }

    SetWindowTextA(hRatio, buf);
    g_lockRatio = true;
    if (chkRatio) InvalidateRect(chkRatio, NULL, FALSE);
    UpdateRatioRowLayout(g_hwnd);

    g_isUpdatingUI = true;
    double ratio = ParseAspectRatio(buf);
    double curW = ParseInput(hW);
    double newH = curW / ratio;
    SetWindowTextA(hH, FormatDouble(newH).c_str());
    g_isUpdatingUI = false;

    UpdateValues();
}

void AutoMatchAreaRatio() {
    double curW = ParseInput(hW);
    double curH = ParseInput(hH);
    if (curW <= 0.001 || curH <= 0.001) return;

    double r = curW / curH;
    char buf[32];

    bool isIntW = std::abs(curW - std::round(curW)) < 0.01;
    bool isIntH = std::abs(curH - std::round(curH)) < 0.01;
    bool matched = false;

    if (isIntW && isIntH) {
        static const struct { int w, h; } kStandardRatios[] = {
            { 16, 9 }, { 16, 10 }, { 4, 3 }, { 21, 9 }, { 3, 2 }, { 5, 4 }, { 1, 1 }
        };
        for (const auto& sr : kStandardRatios) {
            double stdR = static_cast<double>(sr.w) / sr.h;
            if (std::abs(r - stdR) < 0.001) {
                snprintf(buf, sizeof(buf), "%d:%d", sr.w, sr.h);
                matched = true;
                break;
            }
        }
    }

    if (!matched) {
        std::string fr = FormatRatio(r, g_ratioPrecision);
        strncpy_s(buf, sizeof(buf), fr.c_str(), _TRUNCATE);
    }

    SetWindowTextA(hRatio, buf);
    g_lockRatio = true;
    if (chkRatio) InvalidateRect(chkRatio, NULL, FALSE);
    UpdateRatioRowLayout(g_hwnd);
    SaveConfig();
}

void ApplyBgBlur() {
    if (s_pBgBitmap) {
        delete s_pBgBitmap;
        s_pBgBitmap = nullptr;
    }
    if (!s_pOriginalBgBitmap) {
        g_backingDirty = true;
        return;
    }

    UINT origW = s_pOriginalBgBitmap->GetWidth();
    UINT origH = s_pOriginalBgBitmap->GetHeight();
    if (origW == 0 || origH == 0) return;

    if (g_bgBlur <= 0) {
        auto* pBmp = new Gdiplus::Bitmap(origW, origH, PixelFormat32bppARGB);
        {
            Gdiplus::Graphics g(pBmp);
            g.Clear(Gdiplus::Color(255, 0, 0, 0));
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
            g.DrawImage(s_pOriginalBgBitmap, 0, 0, origW, origH);
        }
        Gdiplus::BitmapData bmpData;
        Gdiplus::Rect rect(0, 0, origW, origH);
        if (pBmp->LockBits(&rect, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &bmpData) == Gdiplus::Ok) {
            auto* px = reinterpret_cast<uint32_t*>(bmpData.Scan0);
            int total = (bmpData.Stride / 4) * origH;
            for (int i = 0; i < total; ++i) {
                px[i] |= 0xFF000000u;
            }
            pBmp->UnlockBits(&bmpData);
        }
        s_pBgBitmap = pBmp;
        g_backingDirty = true;
        return;
    }

    UINT targetW = origW;
    UINT targetH = origH;
    if (targetW > 1280 || targetH > 720) {
        double scale = (std::min)(1280.0 / targetW, 720.0 / targetH);
        targetW = static_cast<UINT>(std::round(targetW * scale));
        targetH = static_cast<UINT>(std::round(targetH * scale));
    }

    auto* pBmp = new Gdiplus::Bitmap(targetW, targetH, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(pBmp);
        g.Clear(Gdiplus::Color(255, 0, 0, 0));
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        g.DrawImage(s_pOriginalBgBitmap, 0, 0, targetW, targetH);
    }

    Gdiplus::BitmapData bmpData;
    Gdiplus::Rect rect(0, 0, targetW, targetH);
    if (pBmp->LockBits(&rect, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &bmpData) == Gdiplus::Ok) {
        int w = static_cast<int>(targetW);
        int h = static_cast<int>(targetH);
        int stride = bmpData.Stride / 4;
        auto* pixels = reinterpret_cast<uint32_t*>(bmpData.Scan0);
        std::vector<uint32_t> temp(static_cast<size_t>(w) * h);

        int radius = std::clamp(g_bgBlur, 1, 40);
        int windowSize = 2 * radius + 1;

        for (int y = 0; y < h; ++y) {
            const uint32_t* srcRow = pixels + y * stride;
            uint32_t* dstRow = temp.data() + y * w;
            int sumR = 0, sumG = 0, sumB = 0;

            for (int k = -radius; k <= radius; ++k) {
                int px = std::clamp(k, 0, w - 1);
                uint32_t col = srcRow[px];
                sumR += (col >> 16) & 0xFF;
                sumG += (col >> 8) & 0xFF;
                sumB += col & 0xFF;
            }

            for (int x = 0; x < w; ++x) {
                int r = std::clamp(sumR / windowSize, 0, 255);
                int g = std::clamp(sumG / windowSize, 0, 255);
                int b = std::clamp(sumB / windowSize, 0, 255);
                dstRow[x] = 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);

                int leftX = std::clamp(x - radius, 0, w - 1);
                int rightX = std::clamp(x + radius + 1, 0, w - 1);
                uint32_t leftCol = srcRow[leftX];
                uint32_t rightCol = srcRow[rightX];

                sumR += static_cast<int>((rightCol >> 16) & 0xFF) - static_cast<int>((leftCol >> 16) & 0xFF);
                sumG += static_cast<int>((rightCol >> 8) & 0xFF)  - static_cast<int>((leftCol >> 8) & 0xFF);
                sumB += static_cast<int>(rightCol & 0xFF)         - static_cast<int>(leftCol & 0xFF);
            }
        }

        for (int x = 0; x < w; ++x) {
            int sumR = 0, sumG = 0, sumB = 0;

            for (int k = -radius; k <= radius; ++k) {
                int py = std::clamp(k, 0, h - 1);
                uint32_t col = temp[py * w + x];
                sumR += (col >> 16) & 0xFF;
                sumG += (col >> 8) & 0xFF;
                sumB += col & 0xFF;
            }

            for (int y = 0; y < h; ++y) {
                int r = std::clamp(sumR / windowSize, 0, 255);
                int g = std::clamp(sumG / windowSize, 0, 255);
                int b = std::clamp(sumB / windowSize, 0, 255);
                pixels[y * stride + x] = 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);

                int topY = std::clamp(y - radius, 0, h - 1);
                int botY = std::clamp(y + radius + 1, 0, h - 1);
                uint32_t topCol = temp[topY * w + x];
                uint32_t botCol = temp[botY * w + x];

                sumR += static_cast<int>((botCol >> 16) & 0xFF) - static_cast<int>((topCol >> 16) & 0xFF);
                sumG += static_cast<int>((botCol >> 8) & 0xFF)  - static_cast<int>((topCol >> 8) & 0xFF);
                sumB += static_cast<int>(botCol & 0xFF)         - static_cast<int>(topCol & 0xFF);
            }
        }

        if (g_bgBlurType == BLUR_ACRYLIC) {
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    uint32_t col = pixels[y * stride + x];
                    int r = (col >> 16) & 0xFF;
                    int g = (col >> 8) & 0xFF;
                    int b = col & 0xFF;

                    uint32_t seed = static_cast<uint32_t>(x * 1973 + y * 9277 + 1023);
                    seed = (seed ^ 61) ^ (seed >> 16);
                    seed *= 9;
                    seed = seed ^ (seed >> 4);
                    seed *= 0x27d4eb2d;
                    seed = seed ^ (seed >> 15);
                    int noise = static_cast<int>(seed & 0x1F) - 15;

                    r = std::clamp(r + noise, 0, 255);
                    g = std::clamp(g + noise, 0, 255);
                    b = std::clamp(b + noise, 0, 255);

                    pixels[y * stride + x] = 0xFF000000u | (static_cast<uint32_t>(r) << 16) |
                                            (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
                }
            }
        } else if (g_bgBlurType == BLUR_MOSAIC) {
            int blockSize = std::clamp(radius, 2, 32);
            for (int by = 0; by < h; by += blockSize) {
                for (int bx = 0; bx < w; bx += blockSize) {
                    int bw = (std::min)(blockSize, w - bx);
                    int bh = (std::min)(blockSize, h - by);
                    uint64_t sumR = 0, sumG = 0, sumB = 0;
                    for (int dy = 0; dy < bh; ++dy) {
                        for (int dx = 0; dx < bw; ++dx) {
                            uint32_t c = pixels[(by + dy) * stride + (bx + dx)];
                            sumR += (c >> 16) & 0xFF;
                            sumG += (c >> 8) & 0xFF;
                            sumB += c & 0xFF;
                        }
                    }
                    int count = bw * bh;
                    uint32_t avgCol = 0xFF000000u |
                        (static_cast<uint32_t>(sumR / count) << 16) |
                        (static_cast<uint32_t>(sumG / count) << 8) |
                        static_cast<uint32_t>(sumB / count);
                    for (int dy = 0; dy < bh; ++dy) {
                        for (int dx = 0; dx < bw; ++dx) {
                            pixels[(by + dy) * stride + (bx + dx)] = avgCol;
                        }
                    }
                }
            }
        } else if (g_bgBlurType == BLUR_RADIAL) {
            float cx = w * 0.5f;
            float cy = h * 0.5f;
            float maxDist = std::sqrt(cx * cx + cy * cy);
            std::vector<uint32_t> radTemp(static_cast<size_t>(w) * h);
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    float dx = x - cx;
                    float dy = y - cy;
                    float dist = std::sqrt(dx * dx + dy * dy);
                    float factor = (dist / maxDist) * (radius * 0.1f);
                    int sumR = 0, sumG = 0, sumB = 0;
                    constexpr int SAMPLES = 6;
                    for (int s = 0; s < SAMPLES; ++s) {
                        float t = 1.0f - (static_cast<float>(s) / SAMPLES) * factor;
                        int sx = std::clamp(static_cast<int>(cx + dx * t), 0, w - 1);
                        int sy = std::clamp(static_cast<int>(cy + dy * t), 0, h - 1);
                        uint32_t c = pixels[sy * stride + sx];
                        sumR += (c >> 16) & 0xFF;
                        sumG += (c >> 8) & 0xFF;
                        sumB += c & 0xFF;
                    }
                    radTemp[y * w + x] = 0xFF000000u |
                        (static_cast<uint32_t>(sumR / SAMPLES) << 16) |
                        (static_cast<uint32_t>(sumG / SAMPLES) << 8) |
                        static_cast<uint32_t>(sumB / SAMPLES);
                }
            }
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    pixels[y * stride + x] = radTemp[y * w + x];
                }
            }
        }

        pBmp->UnlockBits(&bmpData);
    }

    s_pBgBitmap = pBmp;
    g_backingDirty = true;
}

void LoadBackgroundImage(const std::string& path) {
    if (s_pOriginalBgBitmap) {
        delete s_pOriginalBgBitmap;
        s_pOriginalBgBitmap = nullptr;
    }
    if (s_pBgBitmap) {
        delete s_pBgBitmap;
        s_pBgBitmap = nullptr;
    }
    if (!path.empty()) {
        std::string fullPath = path;
        if (path.find(':') == std::string::npos && path.rfind("\\\\", 0) != 0) {
            fullPath = g_baseDir + path;
        }
        std::wstring wpath = Utf8ToUtf16(fullPath);
        auto* bmp = Gdiplus::Bitmap::FromFile(wpath.c_str());
        if (bmp && bmp->GetLastStatus() == Gdiplus::Ok) {
            s_pOriginalBgBitmap = bmp;
        } else {
            if (bmp) delete bmp;
            s_pOriginalBgBitmap = nullptr;
        }
    }
    ApplyBgBlur();
}

// Updates an owner-draw value button only when its text actually changes -
// each avoided repaint is one less visible flash (SetWindowText itself
// invalidates, so no separate InvalidateRect is needed).
static void SetOwnerDrawTextIfChanged(HWND h, const char* buf) {
    if (!h) return;
    char cur[32] = "";
    GetWindowTextA(h, cur, sizeof(cur));
    if (strcmp(cur, buf) != 0) {
        SetWindowTextA(h, buf);
    }
}

void UpdateBlurDisplay() {
    if (btnBlurVal) {
        char buf[16];
        if (g_bgBlur <= 0) {
            snprintf(buf, sizeof(buf), "Off");
        } else {
            snprintf(buf, sizeof(buf), "%d px", g_bgBlur);
        }
        SetOwnerDrawTextIfChanged(btnBlurVal, buf);
    }
}

void RefreshPresetCombo() {
    if (!hCboPreset) return;
    SendMessage(hCboPreset, CB_RESETCONTENT, 0, 0);
    for (const auto& p : g_presets) {
        SendMessageA(hCboPreset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.name.c_str()));
    }
    int idx = static_cast<int>(SendMessageA(hCboPreset, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(g_activePresetName.c_str())));
    if (idx != CB_ERR) {
        SendMessage(hCboPreset, CB_SETCURSEL, idx, 0);
    } else if (!g_presets.empty()) {
        SendMessage(hCboPreset, CB_SETCURSEL, 0, 0);
    }
}

void UpdateOpacityDisplay() {
    if (btnOpacityVal) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", g_uiOpacity);
        SetOwnerDrawTextIfChanged(btnOpacityVal, buf);
    }
    g_backingDirty = true;
}

void UpdateExtrapolateDisplay() {
    if (chkExtrapolate) {
        InvalidateRect(chkExtrapolate, NULL, FALSE);
    }
    if (btnExtraVal) {
        char buf[32];
        if (g_extrapolationMm <= 0.0) {
            snprintf(buf, sizeof(buf), "Off (0.0 mm)");
        } else if (g_extrapolationMm < 10.0) {
            snprintf(buf, sizeof(buf), "%.1f mm", g_extrapolationMm);
        } else {
            snprintf(buf, sizeof(buf), "%.0f mm", g_extrapolationMm);
        }
        SetOwnerDrawTextIfChanged(btnExtraVal, buf);
    }
}

void UpdateAntiNoiseDisplay() {
    if (btnAntiNoiseVal) {
        char buf[32];
        if (g_filterPercent <= 0) {
            snprintf(buf, sizeof(buf), "Off (0%%)");
        } else {
            snprintf(buf, sizeof(buf), "%d%%", g_filterPercent);
        }
        SetOwnerDrawTextIfChanged(btnAntiNoiseVal, buf);
    }
}

void UpdateMotionFilterDisplay() {
    if (btnMotionFilterVal) {
        char buf[32];
        if (g_motionFilterPercent <= 0) {
            snprintf(buf, sizeof(buf), "Off (0%%)");
        } else {
            snprintf(buf, sizeof(buf), "%d%%", g_motionFilterPercent);
        }
        SetOwnerDrawTextIfChanged(btnMotionFilterVal, buf);
    }
}

void UpdateRatioPrecisionDisplay() {
    if (btnRatioPrecVal) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d digits", g_ratioPrecision);
        SetOwnerDrawTextIfChanged(btnRatioPrecVal, buf);
    }
}

void UpdateSpinDisplay() {
    if (btnSpinVal) {
        char buf[32];
        if (g_spinPercent <= 0) {
            snprintf(buf, sizeof(buf), "Off (Eco)");
        } else if (g_spinPercent >= 100) {
            snprintf(buf, sizeof(buf), "100%% (Min Delay)");
        } else {
            snprintf(buf, sizeof(buf), "%d%%", g_spinPercent);
        }
        SetOwnerDrawTextIfChanged(btnSpinVal, buf);
    }
}

void RefreshPaletteCombo() {
    if (!hCboPalette) return;
    SendMessage(hCboPalette, CB_RESETCONTENT, 0, 0);
    int selIdx = 0;
    for (size_t i = 0; i < g_numPalettes; ++i) {
        SendMessageA(hCboPalette, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_availablePalettes[i].name));
        if (_stricmp(g_availablePalettes[i].id, g_activePalette.c_str()) == 0 ||
            _stricmp(g_availablePalettes[i].name, g_activePalette.c_str()) == 0) {
            selIdx = static_cast<int>(i);
        }
    }
    for (size_t i = 0; i < g_customPalettes.size(); ++i) {
        SendMessageA(hCboPalette, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_customPalettes[i].name.c_str()));
        if (_stricmp(g_customPalettes[i].name.c_str(), g_activePalette.c_str()) == 0) {
            selIdx = static_cast<int>(g_numPalettes + i);
        }
    }
    SendMessage(hCboPalette, CB_SETCURSEL, selIdx, 0);
}

struct PromptContext {
    char title[32];
    char label[32];
    char name[64];
    bool confirmed;
    HFONT hFont;
};

static LRESULT CALLBACK PromptWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = reinterpret_cast<PromptContext*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_NCCREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    case WM_CREATE: {
        ctx = reinterpret_cast<PromptContext*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        const double sc = g_uiScale;
        auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
        HWND hLbl = CreateWindowA("STATIC", ctx ? ctx->label : "Name:", WS_VISIBLE | WS_CHILD, S(18), S(16), S(220), S(18), hwnd, NULL, NULL, NULL);
        HWND hEdit = CreateWindowA("EDIT", ctx ? ctx->name : "", WS_VISIBLE | WS_CHILD | WS_BORDER | ES_AUTOHSCROLL, S(18), S(38), S(224), S(24), hwnd, reinterpret_cast<HMENU>(201), NULL, NULL);
        HWND hOk = CreateWindowA("BUTTON", "Save", WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON, S(98), S(72), S(68), S(24), hwnd, reinterpret_cast<HMENU>(IDOK), NULL, NULL);
        HWND hCancel = CreateWindowA("BUTTON", "Cancel", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON, S(174), S(72), S(68), S(24), hwnd, reinterpret_cast<HMENU>(IDCANCEL), NULL, NULL);
        if (ctx && ctx->hFont) {
            SendMessage(hLbl, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFont), TRUE);
            SendMessage(hEdit, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFont), TRUE);
            SendMessage(hOk, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFont), TRUE);
            SendMessage(hCancel, WM_SETFONT, reinterpret_cast<WPARAM>(ctx->hFont), TRUE);
        }
        SendMessage(hEdit, EM_SETSEL, 0, -1);
        SetFocus(hEdit);
        return 0;
    }
    case WM_COMMAND: {
        if (LOWORD(wParam) == IDOK) {
            if (ctx) {
                GetDlgItemTextA(hwnd, 201, ctx->name, sizeof(ctx->name));
                ctx->confirmed = true;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            if (ctx) ctx->confirmed = false;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COLOR_TEXT);
        SetBkMode(hdc, TRANSPARENT);
        SetBkColor(hdc, COLOR_CARD_BG);
        return reinterpret_cast<LRESULT>(g_hBrushCard);
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COLOR_TEXT);
        SetBkColor(hdc, COLOR_EDIT_BG);
        return reinterpret_cast<LRESULT>(g_hBrushEdit);
    }
    case WM_CLOSE: {
        if (ctx) ctx->confirmed = false;
        DestroyWindow(hwnd);
        return 0;
    }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void ClampWindowRectToWorkArea(HWND hRef, int& x, int& y, int& w, int& h) noexcept {
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    HMONITOR hMon = MonitorFromWindow(hRef ? hRef : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST);
    if (hMon) {
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoA(hMon, &mi)) {
            work = mi.rcWork;
        }
    }
    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    if (workW > 0 && w > workW) w = workW;
    if (workH > 0 && h > workH) h = workH;
    x = std::clamp(x, static_cast<int>(work.left), (std::max)(static_cast<int>(work.left), static_cast<int>(work.right) - w));
    y = std::clamp(y, static_cast<int>(work.top), (std::max)(static_cast<int>(work.top), static_cast<int>(work.bottom) - h));
}

static std::string ShowPromptDialog(HWND hParent, const char* title, const char* label, const std::string& defaultName) {
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandle(NULL);
    if (!registered) {
        WNDCLASSA wc = { 0 };
        wc.lpfnWndProc = PromptWndProc;
        wc.hInstance = hInst;
        wc.hbrBackground = g_hBrushCard;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "osuPoint_PromptDialog";
        RegisterClassA(&wc);
        registered = true;
    }

    PromptContext ctx{};
    strncpy_s(ctx.title, sizeof(ctx.title), title, _TRUNCATE);
    strncpy_s(ctx.label, sizeof(ctx.label), label, _TRUNCATE);
    strncpy_s(ctx.name, sizeof(ctx.name), defaultName.c_str(), _TRUNCATE);
    ctx.confirmed = false;
    ctx.hFont = g_hFont;

    RECT parentRc{};
    if (!hParent || !GetWindowRect(hParent, &parentRc)) {
        parentRc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    }
    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
    int pw = S(270);
    int ph = S(145);
    int px = parentRc.left + ((parentRc.right - parentRc.left) - pw) / 2;
    int py = parentRc.top + ((parentRc.bottom - parentRc.top) - ph) / 2;
    ClampWindowRectToWorkArea(hParent, px, py, pw, ph);

    HWND hPrompt = CreateWindowExA(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        "osuPoint_PromptDialog", title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        px, py, pw, ph, hParent, NULL, hInst, &ctx);

    if (!hPrompt) return "";

    BOOL darkMode = !g_isLightTheme;
    DwmSetWindowAttribute(hPrompt, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

    EnableWindow(hParent, FALSE);
    MSG msg;
    while (IsWindow(hPrompt) && GetMessage(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessage(hPrompt, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        if (!IsDialogMessage(hPrompt, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    EnableWindow(hParent, TRUE);
    SetForegroundWindow(hParent);

    if (ctx.confirmed) {
        return Trim(ctx.name);
    }
    return "";
}

static std::string PromptPresetName(HWND hParent, const std::string& defaultName) {
    return ShowPromptDialog(hParent, "Save Area Preset", "Preset Name:", defaultName);
}

static std::string PromptPaletteName(HWND hParent, const std::string& defaultName) {
    return ShowPromptDialog(hParent, "Save Custom Theme", "Palette Name:", defaultName);
}

static HICON CreateAppIcon() {
    constexpr int size = 32;
    BITMAPINFO bmi = { 0 };
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    DWORD* pPixels = nullptr;
    HBITMAP hbmColor = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&pPixels), NULL, 0);
    if (!hbmColor || !pPixels) return NULL;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float r_sum = 0, g_sum = 0, b_sum = 0, a_sum = 0;
            for (int sy = 0; sy < 4; ++sy) {
                for (int sx = 0; sx < 4; ++sx) {
                    float px = x + (sx + 0.5f) / 4.0f - 15.5f;
                    float py = y + (sy + 0.5f) / 4.0f - 15.5f;
                    float d = std::sqrt(px * px + py * py);

                    if (d <= 3.2f) {
                        r_sum += 255; g_sum += 255; b_sum += 255; a_sum += 255;
                    }
                    else if (d <= 7.0f) {
                        r_sum += 28; g_sum += 28; b_sum += 34; a_sum += 255;
                    }
                    else if (d <= 14.5f) {
                        r_sum += GetRValue(g_colorAccent);
                        g_sum += GetGValue(g_colorAccent);
                        b_sum += GetBValue(g_colorAccent);
                        a_sum += 255;
                    }
                }
            }

            BYTE a = static_cast<BYTE>(a_sum / 16.0f);
            BYTE r = static_cast<BYTE>(r_sum / 16.0f);
            BYTE g = static_cast<BYTE>(g_sum / 16.0f);
            BYTE b = static_cast<BYTE>(b_sum / 16.0f);

            r = static_cast<BYTE>((r * a) / 255);
            g = static_cast<BYTE>((g * a) / 255);
            b = static_cast<BYTE>((b * a) / 255);

            pPixels[y * size + x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }

    HBITMAP hbmMask = CreateBitmap(size, size, 1, 1, NULL);

    ICONINFO ii = { 0 };
    ii.fIcon = TRUE;
    ii.hbmMask = hbmMask;
    ii.hbmColor = hbmColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hbmColor);
    DeleteObject(hbmMask);
    return hIcon;
}

static int HitTestCanvas(int mx, int my) {
    if (g_lockDrag) return -1;

    auto distSq = [](POINT p, int x, int y) {
        int dx = p.x - x, dy = p.y - y;
        return dx * dx + dy * dy;
    };

    int hitRadius = (std::max)(8, static_cast<int>(std::round(8.0 * g_uiScale)));
    int hitLimit = hitRadius * hitRadius;

    for (int i = 0; i < 4; ++i) {
        if (distSq(g_previewCorners[i], mx, my) <= hitLimit) {
            return i;
        }
    }

    if (distSq(g_previewCenter, mx, my) <= hitLimit) {
        return 4;
    }

    bool inside = false;
    for (int i = 0, j = 3; i < 4; j = i++) {
        if (((g_previewCorners[i].y > my) != (g_previewCorners[j].y > my)) &&
            (mx < (g_previewCorners[j].x - g_previewCorners[i].x) * (my - g_previewCorners[i].y) /
                (g_previewCorners[j].y - g_previewCorners[i].y) + g_previewCorners[i].x)) {
            inside = !inside;
        }
    }

    return inside ? 5 : -1;
}

static void DrawPreview(HDC hdc) {
    int scaled_preview_x = static_cast<int>(PREVIEW_X * g_uiScale);
    int scaled_preview_y = static_cast<int>(PREVIEW_Y * g_uiScale);
    int scaled_preview_max_w = static_cast<int>(PREVIEW_MAX_W * g_uiScale);
    int scaled_preview_max_h = static_cast<int>(PREVIEW_MAX_H * g_uiScale);
    int scaled_bezel = static_cast<int>(BEZEL * g_uiScale);

    int active_max_w = scaled_preview_max_w - 2 * scaled_bezel;
    int active_max_h = scaled_preview_max_h - 2 * scaled_bezel;

    double pw = (g_spec.phys_w > 0.0) ? g_spec.phys_w : 152.0;
    double ph = (g_spec.phys_h > 0.0) ? g_spec.phys_h : 95.0;

    double scaleX = static_cast<double>(active_max_w) / pw;
    double scaleY = static_cast<double>(active_max_h) / ph;
    double s = (std::min)(scaleX, scaleY);
    g_previewScale = s;

    int active_w = static_cast<int>(std::round(pw * s));
    int active_h = static_cast<int>(std::round(ph * s));

    int offset_x = (active_max_w - active_w) / 2;
    int offset_y = (active_max_h - active_h) / 2;

    int body_x = scaled_preview_x + offset_x;
    int body_y = scaled_preview_y + offset_y;
    int body_w = active_w + 2 * scaled_bezel;
    int body_h = active_h + 2 * scaled_bezel;
    int act_left = body_x + scaled_bezel;
    int act_top = body_y + scaled_bezel;
    g_originX = act_left;
    g_originY = act_top;

    const BYTE outlineAlpha = GetEffectiveOutlineAlphaByte();
    const bool isClassic = (_stricmp(g_themeBase.c_str(), "classic") == 0);
    const bool useTranslucentSurface = (g_uiAreaOpacity != 0) || (s_pBgBitmap != nullptr && g_uiOpacity < 100);
    const BYTE surfaceAlpha = (g_uiAreaOpacity != 0)
        ? static_cast<BYTE>(std::clamp(static_cast<int>(std::round(g_uiOpacity * 2.55)), 24, 255))
        : (s_pBgBitmap != nullptr ? GetEffectiveCardAlphaByte() : 255);

    if (useTranslucentSurface) {
        Gdiplus::Graphics gb(hdc);
        gb.SetSmoothingMode(g_antialiasing ? Gdiplus::SmoothingModeHighQuality : Gdiplus::SmoothingModeDefault);
        float bx = static_cast<float>(body_x);
        float by = static_cast<float>(body_y);
        float bw = static_cast<float>(body_w);
        float bh = static_cast<float>(body_h);

        Gdiplus::SolidBrush bezelBrush(Gdiplus::Color(surfaceAlpha, GetRValue(g_theme.previewBezel), GetGValue(g_theme.previewBezel), GetBValue(g_theme.previewBezel)));
        Gdiplus::Pen bezelPen(Gdiplus::Color(outlineAlpha, GetRValue(g_theme.cardBorder), GetGValue(g_theme.cardBorder), GetBValue(g_theme.cardBorder)), 1.0f);
        if (isClassic) {
            // v0.1.0: sharp-cornered tablet panel
            gb.FillRectangle(&bezelBrush, bx, by, bw, bh);
            gb.DrawRectangle(&bezelPen, bx, by, bw, bh);
        } else {
            float r = static_cast<float>((std::max)(4, static_cast<int>(std::round(4.0 * g_uiScale))));
            float d = r * 2.0f;
            Gdiplus::GraphicsPath bezelPath;
            bezelPath.AddArc(bx, by, d, d, 180.0f, 90.0f);
            bezelPath.AddArc(bx + bw - d, by, d, d, 270.0f, 90.0f);
            bezelPath.AddArc(bx + bw - d, by + bh - d, d, d, 0.0f, 90.0f);
            bezelPath.AddArc(bx, by + bh - d, d, d, 90.0f, 90.0f);
            bezelPath.CloseFigure();
            gb.FillPath(&bezelBrush, &bezelPath);
            gb.DrawPath(&bezelPen, &bezelPath);
        }

        Gdiplus::SolidBrush actBrush(Gdiplus::Color(surfaceAlpha, GetRValue(g_theme.previewActive), GetGValue(g_theme.previewActive), GetBValue(g_theme.previewActive)));
        Gdiplus::Pen actPen(Gdiplus::Color(outlineAlpha, GetRValue(g_theme.border), GetGValue(g_theme.border), GetBValue(g_theme.border)), 1.0f);
        gb.FillRectangle(&actBrush, static_cast<float>(act_left), static_cast<float>(act_top), static_cast<float>(active_w), static_cast<float>(active_h));
        gb.DrawRectangle(&actPen, static_cast<float>(act_left), static_cast<float>(act_top), static_cast<float>(active_w), static_cast<float>(active_h));
    } else {
        COLORREF bezelBorderCol = (g_uiOutlineOpacity != 0) ? BlendColor(g_theme.cardBorder, g_theme.cardBg, outlineAlpha) : g_theme.cardBorder;
        COLORREF actBorderCol = (g_uiOutlineOpacity != 0) ? BlendColor(g_theme.border, g_theme.previewBezel, outlineAlpha) : g_theme.border;
        HPEN bezelPen = CreatePen(PS_SOLID, 1, bezelBorderCol);
        HPEN actPen = CreatePen(PS_SOLID, 1, actBorderCol);

        SelectObject(hdc, g_hBrushPreviewBezel);
        SelectObject(hdc, bezelPen ? bezelPen : g_hPenCardBorder);
        if (isClassic) {
            // v0.1.0: sharp-cornered tablet panel
            Rectangle(hdc, body_x, body_y, body_x + body_w, body_y + body_h);
        } else {
            int bRad = static_cast<int>(std::round(8 * g_uiScale));
            RoundRect(hdc, body_x, body_y, body_x + body_w, body_y + body_h, bRad, bRad);
        }

        SelectObject(hdc, g_hBrushPreviewActive);
        SelectObject(hdc, actPen ? actPen : g_hPenEditBorder);
        Rectangle(hdc, act_left, act_top, act_left + active_w, act_top + active_h);

        if (bezelPen) DeleteObject(bezelPen);
        if (actPen) DeleteObject(actPen);
    }

    TransformConfig cfg = g_cfgStore.Load();
    double rad = cfg.rotation_deg * (PI / 180.0);
    double cos_val = std::cos(rad);
    double sin_val = std::sin(rad);

    double hw = cfg.width_mm * 0.5;
    double hh = cfg.height_mm * 0.5;

    double corners_x[4] = { -hw,  hw,  hw, -hw };
    double corners_y[4] = { -hh, -hh,  hh,  hh };

    POINT polyPts[4];
    Gdiplus::PointF gfPts[4];
    for (int i = 0; i < 4; ++i) {
        double rx = corners_x[i] * cos_val - corners_y[i] * sin_val;
        double ry = corners_x[i] * sin_val + corners_y[i] * cos_val;
        double fx = act_left + (cfg.cx + rx) * s;
        double fy = act_top + (cfg.cy + ry) * s;
        gfPts[i].X = static_cast<float>(fx);
        gfPts[i].Y = static_cast<float>(fy);
        int sx = static_cast<int>(std::round(fx));
        int sy = static_cast<int>(std::round(fy));
        polyPts[i] = { sx, sy };
        g_previewCorners[i] = { sx, sy };
    }
    g_previewCenter = {
        act_left + static_cast<int>(std::round(cfg.cx * s)),
        act_top + static_cast<int>(std::round(cfg.cy * s))
    };

    BYTE ar = GetRValue(g_colorAccent);
    BYTE ag = GetGValue(g_colorAccent);
    BYTE ab = GetBValue(g_colorAccent);

    const BYTE areaFillAlpha = (g_uiAreaOpacity != 0)
        ? static_cast<BYTE>(std::clamp(static_cast<int>(std::round(g_uiOpacity * 2.55)), 18, 255))
        : 55;

    // Classic: solid accent fill, white 2px outline/dots/cross (v0.1.0 look)
    const BYTE fillA = isClassic ? 255 : areaFillAlpha;
    const BYTE lineA = isClassic ? 255 : outlineAlpha;
    const float lineW = isClassic ? 2.0f : (g_uiOutline ? 1.35f : 1.6f);
    const BYTE lineR = isClassic ? 255 : ar;
    const BYTE lineG = isClassic ? 255 : ag;
    const BYTE lineB = isClassic ? 255 : ab;

    if (g_antialiasing) {
        // Soft Edges: direct GDI+ antialiasing - same geometry and border
        // thickness as the non-AA path, just smoothly blended edges.
        Gdiplus::Graphics g(hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        if (!g_uiOutline) {
            Gdiplus::SolidBrush fillBrush(Gdiplus::Color(fillA, ar, ag, ab));
            g.FillPolygon(&fillBrush, gfPts, 4);
        }

        Gdiplus::Pen outlinePen(Gdiplus::Color(lineA, lineR, lineG, lineB), lineW);
        outlinePen.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&outlinePen, gfPts, 4);

        float cx = static_cast<float>(act_left + cfg.cx * s);
        float cy = static_cast<float>(act_top + cfg.cy * s);
        if (isClassic) {
            // v0.1.0 center: diamond between a cross and a dot (same polygon
            // as the GDI path, antialiased edges blend ~0.5px - compensated
            // by the +0.5f inflation)
            Gdiplus::PointF dia[4] = {
                Gdiplus::PointF(cx, cy - 4.0f),
                Gdiplus::PointF(cx + 4.0f, cy),
                Gdiplus::PointF(cx, cy + 4.0f),
                Gdiplus::PointF(cx - 4.0f, cy)
            };
            Gdiplus::SolidBrush centerDot(Gdiplus::Color(255, 255, 255, 255));
            g.FillPolygon(&centerDot, dia, 4);
        } else {
            Gdiplus::Pen centerPen(Gdiplus::Color(lineA, lineR, lineG, lineB), lineW);
            centerPen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawLine(&centerPen, cx - 6.0f, cy, cx + 6.0f, cy);
            g.DrawLine(&centerPen, cx, cy - 6.0f, cx, cy + 6.0f);
        }

        if (!g_lockDrag) {
            float hr = static_cast<float>((std::max)(3, static_cast<int>(std::round(3.5 * g_uiScale))));
            COLORREF dotBg = g_isLightTheme ? RGB(40, 40, 48) : RGB(240, 240, 245);
            Gdiplus::SolidBrush dotBrush(Gdiplus::Color(lineA,
                isClassic ? 255 : GetRValue(dotBg),
                isClassic ? 255 : GetGValue(dotBg),
                isClassic ? 255 : GetBValue(dotBg)));
            Gdiplus::Pen dotPen(Gdiplus::Color(lineA, lineR, lineG, lineB), 1.0f);
            for (int i = 0; i < 4; ++i) {
                float px = gfPts[i].X;
                float py = gfPts[i].Y;
                g.FillEllipse(&dotBrush, px - hr, py - hr, hr * 2.0f, hr * 2.0f);
                g.DrawEllipse(&dotPen, px - hr, py - hr, hr * 2.0f, hr * 2.0f);
            }
        }
    }
    else {
        COLORREF accentOutCol = isClassic ? RGB(255, 255, 255)
            : ((g_uiOutlineOpacity != 0) ? BlendColor(g_colorAccent, g_theme.previewActive, outlineAlpha) : g_colorAccent);
        HPEN accentOutPen = CreatePen(PS_SOLID, isClassic ? 2 : 1, accentOutCol);
        HGDIOBJ oldBrush = SelectObject(hdc,
            g_uiOutline ? GetStockObject(HOLLOW_BRUSH) : (isClassic ? g_hBrushAccent : g_hBrushAccentSubtle));
        HGDIOBJ oldPen = SelectObject(hdc, accentOutPen ? accentOutPen : g_hPenAccent);
        Polygon(hdc, polyPts, 4);

        if (!g_lockDrag) {
            SelectObject(hdc, isClassic ? GetStockObject(WHITE_BRUSH) : g_hBrushText);
            SelectObject(hdc, accentOutPen ? accentOutPen : g_hPenAccentThin);
            int hr = (std::max)(3, static_cast<int>(std::round(3.5 * g_uiScale)));
            for (int i = 0; i < 4; ++i) {
                Ellipse(hdc, g_previewCorners[i].x - hr, g_previewCorners[i].y - hr,
                    g_previewCorners[i].x + hr + 1, g_previewCorners[i].y + hr + 1);
            }
        }

        SelectObject(hdc, accentOutPen ? accentOutPen : g_hPenAccent);
        if (isClassic) {
            // v0.1.0 center: chunky pixelated diamond between a cross and a
            // dot - drawn as 2px-tall rows so the staircase is visible
            const int r = 4;
            const int chunk = 2;
            for (int k = -r; k < r; k += chunk) {
                int dy = k + chunk / 2;
                int half = (r - (dy > 0 ? dy : -dy)) * chunk / 2;
                if (half <= 0) continue;
                RECT row = { g_previewCenter.x - half, g_previewCenter.y + k,
                             g_previewCenter.x + half, g_previewCenter.y + k + chunk };
                FillRect(hdc, &row, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            }
        } else {
            MoveToEx(hdc, g_previewCenter.x - 5, g_previewCenter.y, NULL);
            LineTo(hdc, g_previewCenter.x + 6, g_previewCenter.y);
            MoveToEx(hdc, g_previewCenter.x, g_previewCenter.y - 5, NULL);
            LineTo(hdc, g_previewCenter.x, g_previewCenter.y + 6);
        }

        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        if (accentOutPen) DeleteObject(accentOutPen);
    }

    // corner brackets + area size caption, drawn for all theme bases
    COLORREF bracketCol = g_isLightTheme ? RGB(120, 120, 130) : RGB(85, 85, 95);
    COLORREF mmCol = g_isLightTheme ? RGB(110, 110, 120) : RGB(72, 72, 80);
    if (g_showAreaArrows) {
        // square corner brackets framing the preview panel, offset outward
        // by the bezel gap
        Gdiplus::Graphics gB(hdc);
        gB.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        Gdiplus::Pen bracketPen(Gdiplus::Color(255, GetRValue(bracketCol), GetGValue(bracketCol), GetBValue(bracketCol)), 1.0f);
        const float inset = 6.0f;   // small inward offset from the act corners
        const float bracketL = 8.0f;
        const float bx2[2] = { act_left + inset, act_left + active_w - inset };
        const float by2[2] = { act_top + inset, act_top + active_h - inset };
        const float dxs[2] = { 1.0f, -1.0f };
        const float dys[2] = { 1.0f, -1.0f };
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                const float cx0 = bx2[ix];
                const float cy0 = by2[iy];
                // arms extend toward the panel corner
                gB.DrawLine(&bracketPen, cx0, cy0, cx0 + dxs[ix] * bracketL, cy0);
                gB.DrawLine(&bracketPen, cx0, cy0, cx0, cy0 + dys[iy] * bracketL);
            }
        }
    }
    if (g_showAreaText) {
        // area size in mm, raised to the bracket level, same muted color;
        // sits clear of the bottom-right bracket (inset 6 + 4 px gap both ways)
        char mmBuf[64];
        snprintf(mmBuf, sizeof(mmBuf), "%.1f x %.1f mm", cfg.width_mm, cfg.height_mm);
        RECT mmRc = { static_cast<int>(act_left + active_w) - 166, static_cast<int>(act_top + active_h) - 24,
                      static_cast<int>(act_left + active_w) - 10, static_cast<int>(act_top + active_h) - 10 };
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, mmCol);
        SelectObject(hdc, g_hFontTiny);
        DrawTextA(hdc, mmBuf, -1, &mmRc, DT_RIGHT | DT_SINGLELINE | DT_BOTTOM);
    }
}

void ResetToFullArea() {
    SetDefaults();
    g_isUpdatingUI = true;
    SetWindowTextA(hW, FormatDouble(g_spec.phys_w).c_str());
    SetWindowTextA(hH, FormatDouble(g_spec.phys_h).c_str());
    SetWindowTextA(hCX, FormatDouble(g_spec.phys_w * 0.5).c_str());
    SetWindowTextA(hCY, FormatDouble(g_spec.phys_h * 0.5).c_str());
    SetWindowTextA(hRot, "0");
    g_isUpdatingUI = false;
    UpdateValues();
}

void RestoreWindow(HWND hwnd) {
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    SetTimer(hwnd, 1, 500, NULL);
    UpdateStatusText();
    CheckConfigFileReload();
    if (g_debugMode) SetupDebugConsole(true);
}

void ShutdownDriver() {
    static std::atomic<bool> s_shuttingDown{ false };
    if (s_shuttingDown.exchange(true)) return;

    if (g_hwnd) KillTimer(g_hwnd, 1);

    StopDriverPipeline();

    if (g_hDevNotify) {
        UnregisterDeviceNotification(g_hDevNotify);
        g_hDevNotify = NULL;
    }

    DisableSubMillisecondTimer();
    SaveConfig();

    if (g_nid.hWnd) {
        Shell_NotifyIconA(NIM_DELETE, &g_nid);
        g_nid.hWnd = NULL;
    }

    DeleteGdiObjects(
        g_hBrushBg, g_hBrushCard, g_hBrushEdit, g_hPenCardBorder, g_hPenEditBorder,
        g_hBrushAccent, g_hBrushAccentSubtle, g_hPenAccent, g_hBrushText,
        g_hPenAccentThin, g_hBrushPreviewBezel, g_hBrushPreviewActive,
        g_hFont, g_hFontSmall
    );
    if (s_hCustomIcon) { DestroyIcon(s_hCustomIcon); s_hCustomIcon = NULL; }

    if (s_pOriginalBgBitmap) { delete s_pOriginalBgBitmap; s_pOriginalBgBitmap = nullptr; }
    if (s_pBgBitmap) { delete s_pBgBitmap; s_pBgBitmap = nullptr; }
    FreeBackingBuffer();
    if (g_gdiplusToken) { Gdiplus::GdiplusShutdown(g_gdiplusToken); g_gdiplusToken = 0; }

    PostQuitMessage(0);
}

static void BlitBackdrop(HDC destDC, HWND controlHwnd, int w, int h) {
    if (s_pBgBitmap) {
        if (!s_hBackingDC || g_backingDirty) RenderBackingBuffer(g_hwnd);
        if (s_hBackingDC) {
            POINT pt = { 0, 0 };
            MapWindowPoints(controlHwnd, g_hwnd, &pt, 1);
            BitBlt(destDC, 0, 0, w, h, s_hBackingDC, pt.x, pt.y, SRCCOPY);
            return;
        }
    }
    RECT r = { 0, 0, w, h };
    FillRect(destDC, &r, g_hBrushCard);
}

static WNDPROC g_origEditProc = NULL;

static LRESULT CALLBACK EditSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCALCSIZE) {
        if (wParam) {
            auto* p = reinterpret_cast<LPNCCALCSIZE_PARAMS>(lParam);
            p->rgrc[0].left += 2;
            p->rgrc[0].top += 2;
            p->rgrc[0].right -= 2;
            p->rgrc[0].bottom -= 2;
        } else {
            auto* prc = reinterpret_cast<LPRECT>(lParam);
            prc->left += 2;
            prc->top += 2;
            prc->right -= 2;
            prc->bottom -= 2;
        }
        return 0;
    }
    if (msg == WM_NCPAINT) {
        HDC hdc = GetWindowDC(hWnd);
        if (hdc) {
            RECT wr;
            GetWindowRect(hWnd, &wr);
            int w = wr.right - wr.left;
            int h = wr.bottom - wr.top;
            if (w > 0 && h > 0) {
                HDC memDC = CreateCompatibleDC(hdc);
                HBITMAP memBm = CreateCompatibleBitmap(hdc, w, h);
                HGDIOBJ oldBm = SelectObject(memDC, memBm);

                BlitBackdrop(memDC, hWnd, w, h);

                bool hasFocus = (GetFocus() == hWnd);
                HBRUSH hEditBg = CreateSolidBrush(COLOR_EDIT_BG);
                HPEN hPen = CreatePen(PS_SOLID, 1, hasFocus ? g_colorAccent : COLOR_BORDER);
                HGDIOBJ oldBrush = SelectObject(memDC, hEditBg);
                HGDIOBJ oldPen = SelectObject(memDC, hPen);

                if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
                    Rectangle(memDC, 0, 0, w, h);
                } else {
                    RoundRect(memDC, 0, 0, w, h, 6, 6);
                }

                SelectObject(memDC, oldBrush);
                SelectObject(memDC, oldPen);
                DeleteObject(hEditBg);
                DeleteObject(hPen);

                RECT cr;
                GetClientRect(hWnd, &cr);
                POINT ptTopLeft = { cr.left, cr.top };
                POINT ptBottomRight = { cr.right, cr.bottom };
                ClientToScreen(hWnd, &ptTopLeft);
                ClientToScreen(hWnd, &ptBottomRight);
                RECT screenCr = {
                    ptTopLeft.x - wr.left,
                    ptTopLeft.y - wr.top,
                    ptBottomRight.x - wr.left,
                    ptBottomRight.y - wr.top
                };

                if (screenCr.right > screenCr.left && screenCr.bottom > screenCr.top) {
                    ExcludeClipRect(hdc, screenCr.left, screenCr.top, screenCr.right, screenCr.bottom);
                }
                BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

                SelectObject(memDC, oldBm);
                DeleteObject(memBm);
                DeleteDC(memDC);
            }
            ReleaseDC(hWnd, hdc);
        }
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        SetWindowPos(hWnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    if (hWnd == hRatio && msg == WM_CHAR) {
        char ch = static_cast<char>(wParam);
        if (ch >= '0' && ch <= '9') {
            char buf[64] = "";
            GetWindowTextA(hWnd, buf, sizeof(buf));
            DWORD selStart = 0, selEnd = 0;
            SendMessage(hWnd, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
            std::string s = buf;
            if (selStart <= s.size() && selEnd <= s.size()) {
                s.erase(selStart, selEnd - selStart);
                s.insert(selStart, 1, ch);
            }
            size_t dotPos = s.find_first_of(".,");
            if (dotPos != std::string::npos && s.find(':') == std::string::npos) {
                size_t decDigits = s.length() - (dotPos + 1);
                if (static_cast<int>(decDigits) > g_ratioPrecision) {
                    MessageBeep(MB_OK);
                    return 0;
                }
            }
        }
    }
    if (!g_origEditProc) return DefWindowProcA(hWnd, msg, wParam, lParam);
    return CallWindowProcA(g_origEditProc, hWnd, msg, wParam, lParam);
}

static LRESULT CALLBACK CboSubclassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBm = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ oldBm = SelectObject(memDC, memBm);

        BlitBackdrop(memDC, hWnd, w, h);

        bool hasFocus = (GetFocus() == hWnd);
        HBRUSH bgBrush = CreateSolidBrush(COLOR_EDIT_BG);
        HPEN borderPen = CreatePen(PS_SOLID, 1, hasFocus ? g_colorAccent : COLOR_BORDER);
        HGDIOBJ oldBrush = SelectObject(memDC, bgBrush);
        HGDIOBJ oldPen = SelectObject(memDC, borderPen);
        if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
            Rectangle(memDC, rc.left, rc.top, rc.right, rc.bottom);
        } else {
            RoundRect(memDC, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
        }
        SelectObject(memDC, oldBrush);
        SelectObject(memDC, oldPen);
        DeleteObject(bgBrush);
        DeleteObject(borderPen);

        int curSel = static_cast<int>(CallWindowProcA(g_origCboProc, hWnd, CB_GETCURSEL, 0, 0));
        char textBuf[128] = "";
        if (curSel != CB_ERR) {
            CallWindowProcA(g_origCboProc, hWnd, CB_GETLBTEXT, curSel, reinterpret_cast<LPARAM>(textBuf));
        }

        SetBkMode(memDC, TRANSPARENT);
        SetTextColor(memDC, COLOR_TEXT);
        HGDIOBJ oldFont = SelectObject(memDC, g_hFont);

        RECT textRc = rc;
        textRc.left += static_cast<int>(std::round(8 * g_uiScale));
        textRc.right -= static_cast<int>(std::round(20 * g_uiScale));
        DrawTextA(memDC, textBuf, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(memDC, oldFont);

        int arrowX = rc.right - static_cast<int>(std::round(11 * g_uiScale));
        int arrowY = (rc.top + rc.bottom) / 2;
        int aw = (std::max)(3, static_cast<int>(std::round(4 * g_uiScale)));
        int ah = (std::max)(2, static_cast<int>(std::round(3 * g_uiScale)));
        POINT arrowPts[3] = {
            { arrowX - aw, arrowY - ah + 1 },
            { arrowX + aw, arrowY - ah + 1 },
            { arrowX,      arrowY + ah }
        };
        HBRUSH arrowBrush = CreateSolidBrush(COLOR_TEXT_MUTED);
        HPEN arrowPen = CreatePen(PS_SOLID, 1, COLOR_TEXT_MUTED);
        HGDIOBJ ob = SelectObject(memDC, arrowBrush);
        HGDIOBJ op = SelectObject(memDC, arrowPen);
        Polygon(memDC, arrowPts, 3);
        SelectObject(memDC, ob);
        SelectObject(memDC, op);
        DeleteObject(arrowBrush);
        DeleteObject(arrowPen);

        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

        SelectObject(memDC, oldBm);
        DeleteObject(memBm);
        DeleteDC(memDC);

        EndPaint(hWnd, &ps);
        return 0;
    }
    if (msg == WM_NCPAINT || msg == WM_ERASEBKGND) {
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(hWnd, NULL, FALSE);
    }
    return CallWindowProcA(g_origCboProc, hWnd, msg, wParam, lParam);
}

void SetAcrylicBlur(HWND hwnd, bool enable) {
    if (!hwnd) return;
    typedef enum _WINDOWCOMPOSITIONATTRIB {
        WCA_ACCENT_POLICY = 19
    } WINDOWCOMPOSITIONATTRIB;
    typedef enum _ACCENT_STATE {
        ACCENT_DISABLED = 0,
        ACCENT_ENABLE_GRADIENT = 1,
        ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
        ACCENT_ENABLE_BLURBEHIND = 3,
        ACCENT_ENABLE_ACRYLICBLURBEHIND = 4,
        ACCENT_INVALID_STATE = 5
    } ACCENT_STATE;
    typedef struct _ACCENT_POLICY {
        ACCENT_STATE AccentState;
        DWORD AccentFlags;
        DWORD GradientColor;
        DWORD AnimationId;
    } ACCENT_POLICY;
    typedef struct _WINDOWCOMPOSITIONATTRIBDATA {
        WINDOWCOMPOSITIONATTRIB Attrib;
        PVOID pvData;
        SIZE_T cbData;
    } WINDOWCOMPOSITIONATTRIBDATA;
    typedef BOOL(WINAPI* pfnSetWindowCompositionAttribute)(HWND, WINDOWCOMPOSITIONATTRIBDATA*);

    // Always use the SetWindowCompositionAttribute acrylic: the Win11 DWM
    // backdrop (DWMWA_SYSTEMBACKDROP_TYPE) ignores our pastel tint and just
    // renders the system white blur.
    static pfnSetWindowCompositionAttribute setWindowCompositionAttribute = nullptr;
    static bool resolved = false;
    if (!resolved) {
        HMODULE hUser = GetModuleHandleW(L"user32.dll");
        if (hUser) {
            setWindowCompositionAttribute = (pfnSetWindowCompositionAttribute)GetProcAddress(hUser, "SetWindowCompositionAttribute");
        }
        resolved = true;
    }
    if (setWindowCompositionAttribute) {
        ACCENT_POLICY policy = { 0 };
        if (enable) {
            policy.AccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND;
            policy.AccentFlags = 2;
            // pastel osu-pink tint so the blur reads as real acrylic,
            // not just a lighter window (GradientColor is ABGR)
            policy.GradientColor = g_isLightTheme ? 0x60EEE4FF : 0x78C4B4FF;
        } else {
            policy.AccentState = ACCENT_DISABLED;
        }
        WINDOWCOMPOSITIONATTRIBDATA data = { WCA_ACCENT_POLICY, &policy, sizeof(policy) };
        setWindowCompositionAttribute(hwnd, &data);
    }
}

static const char* s_manualEntries[] = {
    "--- AREA ---",
    "W / H: Tablet active area dimensions in millimeters (mm).",
    "X / Y: Offset of the area center from tablet origin (mm).",
    "R: Clockwise rotation angle in degrees (0 - 360).",
    "Ratio: Forces area height to maintain monitor or custom aspect ratio.",
    "Screen / Area: Auto-matches aspect ratio from monitor or current area.",
    "Area Reset: Resets area dimensions to the maximum tablet surface.",
    "Lock: Prevents accidental dragging or resizing in the visual area preview.",
    "Clip: Clamps cursor coordinates strictly within the mapped area.",
    "Pen: Enables or disables tablet pen tip click events.",
    "",
    "--- PEN & MOUSE ---",
    "Soft Edges: Smooths pen cursor boundary transitions near area edges.",
    "Debug Mode: Renders real-time telemetry, raw input coords, and diagnostics.",
    "Outline Only: Disables solid area fills and renders modern thin borders.",
    "Outline Opacity: Adjusts border opacity level.",
    "Area Opacity: Adjusts area interior fill opacity.",
    "+ Image: Browse file or hover + Ctrl+V to paste wallpaper from clipboard.",
    "",
    "--- LATENCY & SMOOTHING ---",
    "Extrapolate: Predictive kinematic lead in mm to counter display latency.",
    "Anti-Noise: High-frequency jitter reduction filter (0% - 100%).",
    "Motion Filter: Dynamic adaptive smoothing curve for fast movements (0% - 100%).",
    "Latency Spin: Hybrid pre-arrival spin-wait polling (0% - 100%).",
    "",
    "--- APPEARANCE & THEME ---",
    "Style: Switch between Normal (Classic Solid) and Acrylic (Fluent Blur).",
    "Blur Type: Choose background blur algorithm: Gaussian, Mosaic, Radial, Acrylic.",
    "Theme: Select predefined palettes or create and save custom themes.",
    "Opacity & Blur: Fine-tune card opacity and background wallpaper blur.",
    "",
    "--- CONTROLS & UNLOCK LIMITS ---",
    "Unlock Limits: Removes safety clamping on area size, offsets, and filters.",
    "Drag Values: Hold left mouse button on value buttons and drag left/right to adjust.",
    "Right-Click Values: Right-click any value button for precise keyboard input.",
    nullptr
};

static int s_helpScrollY = 0;

static int CalcHelpContentHeight(double sc) noexcept {
    auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
    int y = S(16);
    const int lineHeight = S(18);
    for (int i = 0; s_manualEntries[i] != nullptr; ++i) {
        const char* line = s_manualEntries[i];
        if (!line[0]) {
            y += S(10);
        } else if (line[0] == '-' && line[1] == '-' && line[2] == '-') {
            y += S(22);
        } else {
            y += lineHeight;
        }
    }
    return y + S(16);
}

LRESULT CALLBACK HelpWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        s_helpScrollY = 0;
        return 0;
    }
    case WM_ERASEBKGND: {
        return 1;
    }
    case WM_MOUSEWHEEL: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int clientH = rc.bottom - rc.top;
        int contentH = CalcHelpContentHeight(g_uiScale);
        int maxScroll = (std::max)(0, contentH - clientH);
        if (maxScroll > 0) {
            short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = static_cast<int>(std::round(36.0 * g_uiScale));
            s_helpScrollY = std::clamp(s_helpScrollY - (zDelta / WHEEL_DELTA) * step, 0, maxScroll);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBm = CreateCompatibleBitmap(hdc, w, h);
        HGDIOBJ oldBm = SelectObject(memDC, memBm);

        HBRUSH bgBrush = CreateSolidBrush(COLOR_BG);
        FillRect(memDC, &rc, bgBrush);
        DeleteObject(bgBrush);

        SetBkMode(memDC, TRANSPARENT);
        HGDIOBJ oldFont = SelectObject(memDC, g_hFontSmall ? g_hFontSmall : g_hFont);

        const double sc = g_uiScale;
        auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
        int x = S(20);
        int y = S(16) - s_helpScrollY;
        int lineHeight = S(18);

        for (int i = 0; s_manualEntries[i] != nullptr; ++i) {
            const char* line = s_manualEntries[i];
            if (!line[0]) {
                y += S(10);
                continue;
            }
            if (line[0] == '-' && line[1] == '-' && line[2] == '-') {
                SetTextColor(memDC, g_colorAccent);
                HFONT oldHdr = (HFONT)SelectObject(memDC, g_hFont);
                TextOutA(memDC, x, y, line, static_cast<int>(strlen(line)));
                SelectObject(memDC, oldHdr);
                y += S(22);
            } else {
                SetTextColor(memDC, COLOR_TEXT_MUTED);
                TextOutA(memDC, x + S(8), y, line, static_cast<int>(strlen(line)));
                y += lineHeight;
            }
        }

        SelectObject(memDC, oldFont);
        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
        SelectObject(memDC, oldBm);
        DeleteObject(memBm);
        DeleteDC(memDC);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_KEYDOWN: {
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_DESTROY: {
        s_helpScrollY = 0;
        g_hHelpWnd = NULL;
        return 0;
    }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void ShowHelpManual(HWND hParent) {
    if (g_hHelpWnd && IsWindow(g_hHelpWnd)) {
        RECT helpRc;
        if (GetWindowRect(g_hHelpWnd, &helpRc)) {
            int x = helpRc.left;
            int y = helpRc.top;
            int w = helpRc.right - helpRc.left;
            int h = helpRc.bottom - helpRc.top;
            ClampWindowRectToWorkArea(g_hHelpWnd, x, y, w, h);
            SetWindowPos(g_hHelpWnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        SetForegroundWindow(g_hHelpWnd);
        return;
    }
    static bool s_reg = false;
    HINSTANCE hInst = GetModuleHandle(NULL);
    if (!s_reg) {
        WNDCLASSA wc = { 0 };
        wc.lpfnWndProc = HelpWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = "osuPoint_HelpWnd";
        RegisterClassA(&wc);
        s_reg = true;
    }

    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
    int w = S(580);
    int h = S(680);

    RECT parentRc{};
    if (hParent && GetWindowRect(hParent, &parentRc)) {
        // Center on parent initially
    } else {
        parentRc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    }
    int x = parentRc.left + ((parentRc.right - parentRc.left) - w) / 2;
    int y = parentRc.top + ((parentRc.bottom - parentRc.top) - h) / 2;
    ClampWindowRectToWorkArea(hParent, x, y, w, h);

    g_hHelpWnd = CreateWindowExA(WS_EX_TOPMOST, "osuPoint_HelpWnd", "osu!Point - Manual",
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        x, y, w, h, hParent, NULL, hInst, NULL);

    if (g_hHelpWnd) {
        BOOL darkMode = !g_isLightTheme;
        DwmSetWindowAttribute(g_hHelpWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
        ShowWindow(g_hHelpWnd, SW_SHOW);
    }
}

static WNDPROC g_origClickBtnProc = NULL;

static LRESULT CALLBACK ClickOnPressSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    int ctrlId = GetDlgCtrlID(hwnd);
    switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        s_pressedCtrl = hwnd;
        InvalidateRect(hwnd, NULL, FALSE);
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        HWND hParent = GetParent(hwnd);
        if (hParent) {
            SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
        }
        if (IsWindow(hwnd) && s_pressedCtrl == hwnd) {
            // Clear pressed highlight after synchronous modal handlers (Save/Pick/+Image)
            if (ctrlId == 1010 || ctrlId == 1014 || ctrlId == 1016 || ctrlId == 1017 || ctrlId == 1043) {
                s_pressedCtrl = NULL;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_MOUSELEAVE:
    case WM_KILLFOCUS:
    case WM_CAPTURECHANGED: {
        if (s_pressedCtrl == hwnd) {
            s_pressedCtrl = NULL;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        if (msg == WM_LBUTTONUP) return 0;
        break;
    }
    case WM_KEYDOWN: {
        if (wParam == VK_SPACE || wParam == VK_RETURN) {
            if ((lParam & (1LL << 30)) == 0) {
                s_pressedCtrl = hwnd;
                InvalidateRect(hwnd, NULL, FALSE);
                HWND hParent = GetParent(hwnd);
                if (hParent) {
                    SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
                }
            }
            return 0;
        }
        break;
    }
    case WM_KEYUP: {
        if (wParam == VK_SPACE || wParam == VK_RETURN) {
            if (s_pressedCtrl == hwnd) {
                s_pressedCtrl = NULL;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        break;
    }
    }
    if (!g_origClickBtnProc) return DefWindowProcA(hwnd, msg, wParam, lParam);
    return CallWindowProcA(g_origClickBtnProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK DragValSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    int ctrlId = GetDlgCtrlID(hwnd);
    switch (msg) {
    case WM_LBUTTONDOWN: {
        SetCapture(hwnd);
        s_isDraggingVal = true;
        GetCursorPos(&s_dragValStartPt);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (s_isDraggingVal && (wParam & MK_LBUTTON)) {
            POINT pt;
            GetCursorPos(&pt);
            int dx = pt.x - s_dragValStartPt.x;
            int step = static_cast<int>(std::round(6.0 * g_uiScale));
            if (step < 3) step = 3;
            if (std::abs(dx) >= step) {
                int delta = dx / step;
                s_dragValStartPt.x += delta * step;
                HWND hParent = GetParent(hwnd);
                if (delta > 0) {
                    for (int i = 0; i < delta; ++i) {
                        SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId + 1, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
                    }
                } else if (delta < 0) {
                    for (int i = 0; i < -delta; ++i) {
                        SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId - 1, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
                    }
                }
            }
            return 0;
        }
        break;
    }
    case WM_LBUTTONUP: {
        if (s_isDraggingVal) {
            ReleaseCapture();
            s_isDraggingVal = false;
            // One final heavy pass: persist config and rebuild the backing buffer
            HWND hParent = GetParent(hwnd);
            if (hParent) {
                SaveConfig();
                TriggerBackingRedraw(hParent);
            }
            return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
        HWND hParent = GetParent(hwnd);
        if (zDelta > 0) {
            SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId + 1, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
        } else if (zDelta < 0) {
            SendMessage(hParent, WM_COMMAND, MAKEWPARAM(ctrlId - 1, BN_CLICKED), reinterpret_cast<LPARAM>(hwnd));
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        HWND hParent = GetParent(hwnd);
        const char* title = "";
        const char* label = "";
        char buf[64] = { 0 };

        switch (ctrlId) {
        case 1020:
            title = "Card Opacity";
            label = "Opacity (%):";
            snprintf(buf, sizeof(buf), "%d", g_uiOpacity);
            break;
        case 1023:
            title = "Wallpaper Blur";
            label = "Blur (px):";
            snprintf(buf, sizeof(buf), "%d", g_bgBlur);
            break;
        case 1027:
            title = "Extrapolate Lead";
            label = "Extrapolate (mm):";
            snprintf(buf, sizeof(buf), "%.2f", g_extrapolationMm);
            break;
        case 1030:
            title = "Ratio Decimals";
            label = "Decimals:";
            snprintf(buf, sizeof(buf), "%d", g_ratioPrecision);
            break;
        case 1035:
            title = "Low Latency Spin";
            label = "Low Latency (%):";
            snprintf(buf, sizeof(buf), "%d", g_spinPercent);
            break;
        case 1055:
            title = "Anti-Noise";
            label = "Anti-Noise (%):";
            snprintf(buf, sizeof(buf), "%d", g_filterPercent);
            break;
        case 1070:
            title = "Motion Filter";
            label = "Motion Filter (%):";
            snprintf(buf, sizeof(buf), "%d", g_motionFilterPercent);
            break;
        }

        if (title[0]) {
            std::string res = ShowPromptDialog(hParent, title, label, buf);
            if (!res.empty()) {
                switch (ctrlId) {
                case 1020: {
                    int v = std::atoi(res.c_str());
                    g_uiOpacity = (std::max)(0, (std::min)(100, v));
                    UpdateOpacityDisplay();
                    TriggerBackingRedraw(g_hwnd);
                    SaveConfig();
                    break;
                }
                case 1023: {
                    int v = std::atoi(res.c_str());
                    g_bgBlur = (std::max)(0, (std::min)(100, v));
                    UpdateBlurDisplay();
                    ApplyBgBlur();
                    TriggerBackingRedraw(g_hwnd);
                    SaveConfig();
                    break;
                }
                case 1027: {
                    double v = std::atof(res.c_str());
                    double maxV = g_transformConfig.unlock_limits ? 50.0 : 15.0;
                    g_extrapolationMm = (std::max)(0.0, (std::min)(maxV, v));
                    g_transformConfig.extrapolation_mm = g_extrapolationMm;
                    UpdateExtrapolateDisplay();
                    SaveConfig();
                    break;
                }
                case 1030: {
                    int v = std::atoi(res.c_str());
                    g_ratioPrecision = (std::max)(0, (std::min)(6, v));
                    UpdateRatioPrecisionDisplay();
                    UpdateValues();
                    SaveConfig();
                    break;
                }
                case 1035: {
                    int v = std::atoi(res.c_str());
                    int maxV = g_transformConfig.unlock_limits ? 1000 : 100;
                    g_spinPercent = (std::max)(0, (std::min)(maxV, v));
                    UpdateSpinDisplay();
                    SaveConfig();
                    break;
                }
                case 1055: {
                    int v = std::atoi(res.c_str());
                    int maxV = g_transformConfig.unlock_limits ? 500 : 100;
                    g_filterPercent = (std::max)(0, (std::min)(maxV, v));
                    g_transformConfig.filter_percent = g_filterPercent;
                    UpdateAntiNoiseDisplay();
                    SaveConfig();
                    break;
                }
                case 1070: {
                    int v = std::atoi(res.c_str());
                    int maxV = g_transformConfig.unlock_limits ? 500 : 100;
                    g_motionFilterPercent = (std::max)(0, (std::min)(maxV, v));
                    g_transformConfig.motion_filter_percent = g_motionFilterPercent;
                    UpdateMotionFilterDisplay();
                    SaveConfig();
                    break;
                }
                }
            }
        }
        return 0;
    }
    }
    return CallWindowProcA(g_origDragValProc, hwnd, msg, wParam, lParam);
}

void UpdateAppFonts(int dpi) {
    if (dpi <= 0) dpi = 96;
    if (g_hFont) { DeleteObject(g_hFont); g_hFont = NULL; }
    if (g_hFontSmall) { DeleteObject(g_hFontSmall); g_hFontSmall = NULL; }

    int hMain = -MulDiv(10, dpi, 72);
    int hSmall = -MulDiv(9, dpi, 72);

    g_hFont = CreateFontA(hMain, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Segoe UI Variable Text");
    if (!g_hFont) {
        g_hFont = CreateFontA(hMain, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    }

    g_hFontSmall = CreateFontA(hSmall, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Segoe UI Variable Text");
    if (!g_hFontSmall) {
        g_hFontSmall = CreateFontA(hSmall, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    }

    // Classic theme font: same metrics as the regular UI font so text is
    // centered identically in all bases.
    g_hFontClassic = CreateFontA(hMain, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Segoe UI Variable Text");
    if (!g_hFontClassic) {
        g_hFontClassic = CreateFontA(hMain, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    }
    if (!g_hFontClassic) {
        g_hFontClassic = g_hFont;
    }

    // tiny 8pt font for the mm label under the preview
    g_hFontTiny = CreateFontA(-MulDiv(8, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    if (!g_hFontTiny) {
        g_hFontTiny = g_hFontSmall;
    }

    HWND uiControls[] = {
        btnTabMain, btnTabSettings, btnTabMisc,
        btnSubTune, btnSubLook, btnSubTheme,
        lblMon, hCboMon,
        lblPreset, hCboPreset, btnSavePreset, btnDelPreset,
        lblW, hW, lblH, hH, lblCX, hCX, lblCY, hCY, lblRot, hRot,
        chkRatio, hRatio, btnAutoRatio, btnArea,
        chkLockDrag, chkClipArea, chkPenClick,
        btnReset,
        lblExtraLead, btnExtraVal,
        lblAntiNoise, btnAntiNoiseVal,
        lblMotionFilter, btnMotionFilterVal,
        lblSpin, btnSpinVal,
        lblRatioPrec, btnRatioPrecVal,
        lblStyle, hCboStyle,
        lblBlurType, hCboBlurType,
        lblOpacity, btnOpacityVal,
        lblBlur, btnBlurVal,
        chkAntiAlias, btnAreaOpacity,
        chkOutline, btnOutlineOpacity,
        btnSetBg, btnClearBg,
        chkCopyBgImage, chkDeleteOldBg,
        chkDebugMode, chkAreaText, chkAreaArrows,
        chkStartWin,
        lblPalette, hCboPalette,
        lblBaseTheme, hCboBaseTheme,
        btnPickPalette, btnSavePalette, btnDelPalette,
        btnHelp, chkUnlockLimits
    };
    for (HWND c : uiControls) {
        if (c) {
            bool useSmall = (c == btnAutoRatio || c == btnArea || c == btnSavePreset || c == btnDelPreset ||
                             c == btnSetBg || c == btnClearBg ||
                             c == btnPickPalette || c == btnSavePalette || c == btnDelPalette ||
                             c == btnExtraVal || c == btnAntiNoiseVal || c == btnMotionFilterVal ||
                             c == btnSpinVal || c == btnRatioPrecVal || c == btnOpacityVal || c == btnBlurVal ||
                             c == btnOutlineOpacity || c == btnAreaOpacity);
            SendMessage(c, WM_SETFONT, reinterpret_cast<WPARAM>(useSmall ? g_hFontSmall : g_hFont), TRUE);
        }
    }
}

void SwitchSubTab(int subTabIndex) {
    g_settingsSubTab = static_cast<SettingsSubTab>(subTabIndex);
    SwitchTab(1);
}

void SwitchTab(int tabIndex) {
    if (tabIndex == 2) {
        g_activeTab = 2;
    } else {
        g_activeTab = (tabIndex == 1) ? 1 : 0;
    }
    if (g_activeTab != 1) {
        g_settingsSubTab = SUBTAB_TUNE;
    }

    HWND mainControls[] = {
        lblMon, hCboMon,
        lblPreset, hCboPreset, btnSavePreset, btnDelPreset,
        lblW, hW, lblH, hH, lblCX, hCX, lblCY, hCY, lblRot, hRot,
        chkRatio, hRatio, btnAutoRatio, btnArea,
        chkLockDrag, chkClipArea, chkPenClick,
        btnReset
    };

    HWND tuneControls[] = {
        lblSpin, btnSpinVal,
        lblRatioPrec, btnRatioPrecVal,
        btnPluginManager, chkPluginsBypass
    };

    HWND lookControls[] = {
        lblStyle, hCboStyle,
        lblBlurType, hCboBlurType,
        lblOpacity, btnOpacityVal,
        lblBlur, btnBlurVal,
        chkAntiAlias, btnAreaOpacity,
        chkOutline, btnOutlineOpacity,
        btnSetBg, btnClearBg,
        chkCopyBgImage, chkDeleteOldBg,
        chkAreaText, chkAreaArrows
    };

    HWND themeControls[] = {
        lblPalette, hCboPalette,
        lblBaseTheme, hCboBaseTheme,
        btnPickPalette, btnSavePalette, btnDelPalette
    };

    HWND miscControls[] = {
        btnHelp, chkUnlockLimits,
        chkDebugMode, chkStartWin
    };

    HWND subTabButtons[] = {
        btnSubTune, btnSubLook, btnSubTheme
    };

    for (HWND c : mainControls) { if (c) ShowWindow(c, SW_HIDE); }
    for (HWND c : tuneControls) { if (c) ShowWindow(c, SW_HIDE); }
    for (HWND c : lookControls) { if (c) ShowWindow(c, SW_HIDE); }
    for (HWND c : themeControls) { if (c) ShowWindow(c, SW_HIDE); }
    for (HWND c : miscControls) { if (c) ShowWindow(c, SW_HIDE); }
    for (HWND c : subTabButtons) { if (c) ShowWindow(c, SW_HIDE); }

    if (g_activeTab == 0) {
        for (HWND c : mainControls) { if (c) ShowWindow(c, SW_SHOW); }
        UpdateRatioRowLayout(g_hwnd);
        UpdateStatusText();
    } else if (g_activeTab == 2) {
        for (HWND c : miscControls) { if (c) ShowWindow(c, SW_SHOW); }
    } else {
        for (HWND c : subTabButtons) { if (c) ShowWindow(c, SW_SHOW); }
        if (g_settingsSubTab == SUBTAB_TUNE) {
            for (HWND c : tuneControls) { if (c) ShowWindow(c, SW_SHOW); }
        } else if (g_settingsSubTab == SUBTAB_LOOK) {
            for (HWND c : lookControls) { if (c) ShowWindow(c, SW_SHOW); }
        } else if (g_settingsSubTab == SUBTAB_THEME) {
            for (HWND c : themeControls) { if (c) ShowWindow(c, SW_SHOW); }
        }
    }

    if (btnTabMain) InvalidateRect(btnTabMain, NULL, FALSE);
    if (btnTabSettings) InvalidateRect(btnTabSettings, NULL, FALSE);
    if (btnTabMisc) InvalidateRect(btnTabMisc, NULL, FALSE);
    if (btnSubTune) InvalidateRect(btnSubTune, NULL, FALSE);
    if (btnSubLook) InvalidateRect(btnSubLook, NULL, FALSE);
    if (btnSubTheme) InvalidateRect(btnSubTheme, NULL, FALSE);

    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
    RECT leftCardRc = { S(LEFT_CARD_X), S(LEFT_CARD_Y), S(LEFT_CARD_X + LEFT_CARD_W), S(LEFT_CARD_Y + LEFT_CARD_H) };
    RedrawWindow(g_hwnd, &leftCardRc, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE | RDW_UPDATENOW);

    SaveConfig();
}

void UpdateRatioRowLayout(HWND hwnd) {
    if (!hwnd) return;
    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int {
        return static_cast<int>(std::round(v * sc));
    };

    if (g_activeTab != 0) {
        if (hRatio) ShowWindow(hRatio, SW_HIDE);
        return;
    }

    if (g_lockRatio) {
        if (hRatio) {
            SetWindowPos(hRatio, NULL, S(78), S(187), S(66), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(hRatio, SW_SHOW);
        }
        if (btnAutoRatio) SetWindowPos(btnAutoRatio, NULL, S(148), S(187), S(73), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
        if (btnArea) SetWindowPos(btnArea, NULL, S(225), S(187), S(73), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        if (hRatio) ShowWindow(hRatio, SW_HIDE);
        if (btnAutoRatio) SetWindowPos(btnAutoRatio, NULL, S(78), S(187), S(108), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
        if (btnArea) SetWindowPos(btnArea, NULL, S(190), S(187), S(108), S(24), SWP_NOZORDER | SWP_NOACTIVATE);
    }

    RECT rowRc = { S(16), S(185), S(300), S(213) };
    RedrawWindow(hwnd, &rowRc, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
}

void RelayoutUI(HWND hwnd) {
    if (!hwnd) return;
    const double sc = g_uiScale;
    auto S = [sc](int v) noexcept -> int {
        return static_cast<int>(std::round(v * sc));
    };

    if (hCboMon) SendMessage(hCboMon, CB_SETDROPPEDWIDTH, 0, 0);
    if (hCboPreset) SendMessage(hCboPreset, CB_SETDROPPEDWIDTH, 0, 0);
    if (hCboPalette) SendMessage(hCboPalette, CB_SETDROPPEDWIDTH, 0, 0);
    if (hCboStyle) SendMessage(hCboStyle, CB_SETDROPPEDWIDTH, 0, 0);
    if (hCboBlurType) SendMessage(hCboBlurType, CB_SETDROPPEDWIDTH, 0, 0);
    if (hCboBaseTheme) SendMessage(hCboBaseTheme, CB_SETDROPPEDWIDTH, 0, 0);

    struct LayoutItem {
        HWND hwnd;
        int x, y, w, h;
    };

    LayoutItem items[] = {
        // [ 0.. 2] Main Tabs
        { btnTabMain,        18,  18,  90, 24 },
        { btnTabSettings,   113,  18,  90, 24 },
        { btnTabMisc,       208,  18,  90, 24 },

        // [ 3..25] Area Tab Controls
        { lblMon,            18,  49,  56, 20 },
        { hCboMon,           78,  47, 220, 140 },
        { lblPreset,         18,  75,  56, 20 },
        { hCboPreset,        78,  73, 126, 140 },
        { btnSavePreset,    208,  73,  43, 24 },
        { btnDelPreset,     255,  73,  43, 24 },
        { lblW,              18, 105,  20, 20 },
        { hW,                40, 103, 114, 24 },
        { lblH,             162, 105,  20, 20 },
        { hH,               184, 103, 114, 24 },
        { lblCX,             18, 133,  20, 20 },
        { hCX,               40, 131, 114, 24 },
        { lblCY,            162, 133,  20, 20 },
        { hCY,              184, 131, 114, 24 },
        { lblRot,            18, 161,  20, 20 },
        { hRot,              40, 159, 114, 24 },
        { chkRatio,          18, 187,  56, 24 },
        { hRatio,            78, 187,  66, 24 },
        { btnAutoRatio,     148, 187,  73, 24 },
        { btnArea,          225, 187,  73, 24 },
        { chkLockDrag,       18, 218,  52, 22 },
        { chkClipArea,       74, 218,  52, 22 },
        { chkPenClick,      130, 218,  50, 22 },
        { btnReset,         186, 217, 112, 24 },

        // [27..29] Settings SubTabs
        { btnSubTune,        18,  48,  90, 22 },
        { btnSubLook,       113,  48,  90, 22 },
        { btnSubTheme,      208,  48,  90, 22 },

        // [30..39] Tune SubTab Controls
        { lblExtraLead,      18,  82,  88, 20 },
        { btnExtraVal,      112,  80, 124, 22 },
        { lblAntiNoise,      18, 110,  88, 20 },
        { btnAntiNoiseVal,  112, 108, 124, 22 },
        { lblMotionFilter,   18, 138,  88, 20 },
        { btnMotionFilterVal, 112, 136, 124, 22 },
        { lblSpin,           18,  82,  88, 20 },
        { btnSpinVal,       112,  80, 124, 22 },
        { lblRatioPrec,      18, 110,  88, 20 },
        { btnRatioPrecVal,  112, 108, 124, 22 },
        { btnPluginManager,  18, 138, 136, 22 },
        { chkPluginsBypass, 162, 138, 136, 22 },

        // [40..56] Look SubTab Controls
        { lblStyle,          18,  80,  44, 20 },
        { hCboStyle,         66,  78,  88, 120 },
        { lblBlurType,      162,  80,  58, 20 },
        { hCboBlurType,     224,  78,  74, 120 },
        { lblOpacity,        18, 108,  44, 20 },
        { btnOpacityVal,     66, 106,  88, 22 },
        { lblBlur,          162, 108,  58, 20 },
        { btnBlurVal,       224, 106,  74, 22 },
        { chkAntiAlias,      18, 134, 136, 22 },
        { btnAreaOpacity,   162, 134, 136, 22 },
        { chkOutline,        18, 158, 136, 22 },
        { btnOutlineOpacity,162, 158, 136, 22 },
        { btnSetBg,          18, 186, 136, 24 },
        { btnClearBg,       162, 186, 136, 24 },
        { chkCopyBgImage,    18, 216, 136, 22 },
        { chkDeleteOldBg,   162, 216, 136, 22 },
        { chkAreaText,       18, 242, 136, 22 },
        { chkAreaArrows,    162, 242, 136, 22 },

        // [57..63] Theme SubTab Controls
        { lblPalette,        18,  82,  56, 20 },
        { hCboPalette,       78,  80, 220, 140 },
        { lblBaseTheme,      18, 110,  56, 20 },
        { hCboBaseTheme,     78, 108, 120, 140 },
        { btnPickPalette,    18, 140,  90, 24 },
        { btnSavePalette,   113, 140,  90, 24 },
        { btnDelPalette,    208, 140,  90, 24 },

        // [64..65] Misc Tab Controls
        { btnHelp,           18,  48, 136, 24 },
        { chkUnlockLimits,  162,  49, 136, 22 },
        { chkDebugMode,      18,  82, 136, 22 },
        { chkStartWin,      162,  82, 136, 22 }
    };

    HDWP hdwp = BeginDeferWindowPos(static_cast<int>(sizeof(items) / sizeof(items[0])));
    for (const auto& it : items) {
        if (it.hwnd) {
            if (hdwp) {
                hdwp = DeferWindowPos(hdwp, it.hwnd, NULL,
                    S(it.x), S(it.y), S(it.w), S(it.h),
                    SWP_NOZORDER | SWP_NOACTIVATE);
            } else {
                SetWindowPos(it.hwnd, NULL,
                    S(it.x), S(it.y), S(it.w), S(it.h),
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }
    if (hdwp) {
        EndDeferWindowPos(hdwp);
    }

    SwitchTab(g_activeTab);
}

void UpdateStatusText() noexcept {
    if (!g_hwnd || !IsWindowVisible(g_hwnd)) return;

    static std::string s_conflict = "";
    static int s_conflictTicks = 0;
    static bool s_checkedSharedMode = false;
    const bool isConnected = (g_hDevice.load(std::memory_order_acquire) != INVALID_HANDLE_VALUE);
    const bool isShared = g_sharedModeFallback.load(std::memory_order_relaxed);

    if (isConnected && !isShared) {
        s_conflict.clear();
        s_checkedSharedMode = false;
        s_conflictTicks = 0;
    } else if (!isConnected) {
        s_checkedSharedMode = false;
        if (++s_conflictTicks >= 10) {
            s_conflictTicks = 0;
            s_conflict = GetConflictingDriverProcess();
        }
    } else if (isShared && !s_checkedSharedMode) {
        s_checkedSharedMode = true;
        s_conflict = GetConflictingDriverProcess();
    }

    char title[256];
    char tip[256];

    if (!s_conflict.empty()) {
        snprintf(title, sizeof(title), "osu!Point - [CLOSE %s IN TASK MANAGER!]", s_conflict.c_str());
        snprintf(tip, sizeof(tip), "Close %s in Task Manager to allow osu!Point access!", s_conflict.c_str());
    }
    else 
    if (g_hDevice.load(std::memory_order_acquire) != INVALID_HANDLE_VALUE) {
        static uint64_t s_lastReports = 0;
        static double s_hzEma = 0.0;
        uint64_t curReports = g_reportsReceived.load(std::memory_order_relaxed);
        if (curReports < s_lastReports) {
            s_lastReports = 0;
            s_hzEma = 0.0;
        }
        double hz = (curReports - s_lastReports) / 0.5;
        s_lastReports = curReports;
        s_hzEma = (s_hzEma == 0.0) ? hz : (s_hzEma * 0.3 + hz * 0.7);

        int bestEp = 0;
        uint64_t maxEp = 0;
        for (int i=0; i<4; ++i) {
            uint64_t val = g_epCount[i].load(std::memory_order_relaxed);
            if (val > maxEp) { maxEp = val; bestEp = i; }
        }

        int eps = g_numActiveEndpoints.load(std::memory_order_relaxed);
        DWORD lastErr = g_lastReadError.load(std::memory_order_relaxed);
        uint64_t w_ok = g_wacomStats.accepted.load(std::memory_order_relaxed);
        uint64_t w_rej = g_wacomStats.rejected.load(std::memory_order_relaxed);
        uint64_t dedup = g_reportsDeduped.load(std::memory_order_relaxed);
        
        double dedupPct = (w_ok > 0) ? (dedup * 100.0 / w_ok) : 0.0;
        
        uint32_t lat_p50 = 0, lat_p99 = 0, lat_max = 0, lat_min = 0;
        uint32_t jit = 0;
        uint32_t jit_avgintv = 0;

        if (g_debugMode) {
            g_latencyStats.Compute(lat_p50, lat_p99, lat_max, lat_min);

            uint32_t jit_stddev = 0;
            g_jitterStats.Compute(jit_stddev, jit_avgintv);
            jit = g_jitterStats.GetJitterUs();
            if (jit == 0 && jit_stddev > 0) jit = jit_stddev;

            double pjitNs = GetPointJitLastNs();
            if (IsPointJitActive() && pjitNs > 0.0) {
                snprintf(title, sizeof(title), "%s [PointJIT %.0fns] | %.0f Hz (EP%d) | lat:%uus | jit:+/-%uus",
                         g_spec.name.c_str(), pjitNs, s_hzEma, bestEp, lat_p50, jit);
            } else if (IsPointJitActive()) {
                snprintf(title, sizeof(title), "%s [PointJIT] | %.0f Hz (EP%d) | lat:%uus | jit:+/-%uus",
                         g_spec.name.c_str(), s_hzEma, bestEp, lat_p50, jit);
            } else {
                snprintf(title, sizeof(title), "%s | %.0f Hz (EP%d) | lat:%uus/%uus | jit:+/-%uus | ok:%.1fk rej:%llu | err:%lu",
                         g_spec.name.c_str(), s_hzEma, bestEp, lat_p50, lat_p99, jit, w_ok / 1000.0, w_rej, lastErr);
            }
            snprintf(tip, sizeof(tip), "%s | %.0f Hz (EP%d) | lat:%uus | jit:+/-%uus | ok:%.1fk",
                     g_spec.name.c_str(), s_hzEma, bestEp, lat_p50, jit, w_ok / 1000.0);
        } else {
            if (IsPointJitActive()) {
                double ns = GetPointJitLastNs();
                if (ns > 0.0) {
                    snprintf(title, sizeof(title), "%s [PointJIT %.0fns]", g_spec.name.c_str(), ns);
                    snprintf(tip, sizeof(tip), "%s | PointJIT: %.0fns", g_spec.name.c_str(), ns);
                } else {
                    snprintf(title, sizeof(title), "%s [PointJIT Active]", g_spec.name.c_str());
                    snprintf(tip, sizeof(tip), "%s | PointJIT Active", g_spec.name.c_str());
                }
            } else {
                snprintf(title, sizeof(title), "%s", g_spec.name.c_str());
                snprintf(tip, sizeof(tip), "%s", g_spec.name.c_str());
            }
        }
                 
        if (g_debugMode) {
            char conTitle[256];
            snprintf(conTitle, sizeof(conTitle), "osu!Point Debug - %s | %.0f Hz (EP%d) | Lat: %uus | Jit: +/-%uus | Ok: %.1fk",
                     g_spec.name.c_str(), s_hzEma, bestEp, lat_p50, jit, w_ok / 1000.0);
            SetConsoleTitleA(conTitle);

            ConsoleTelemetry ct;
            ct.connected = true;
            ct.deviceName = g_spec.name;
            ct.vid = g_spec.vid;
            ct.pid = g_spec.pid;
            ct.phys_w = g_spec.phys_w;
            ct.phys_h = g_spec.phys_h;
            ct.max_raw_x = static_cast<uint32_t>(g_spec.max_x);
            ct.max_raw_y = static_cast<uint32_t>(g_spec.max_y);
            ct.max_pressure = (g_spec.vid == VendorID::Wacom && g_spec.pid == 0x037A) ? 2048 : (g_spec.vid == VendorID::Wacom ? 4096 : 8192);

            if (g_target_monitor_idx >= 0 && g_target_monitor_idx < static_cast<int>(g_monitors.size())) {
                const auto& m = g_monitors[g_target_monitor_idx];
                ct.monIdx = g_target_monitor_idx;
                ct.monW = m.rc.right - m.rc.left;
                ct.monH = m.rc.bottom - m.rc.top;
                ct.monX = m.rc.left;
                ct.monY = m.rc.top;
            }
            ct.deskW = GetSystemMetrics(SM_CXVIRTUALSCREEN);
            ct.deskH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
            if (ct.deskW == 0) ct.deskW = GetSystemMetrics(SM_CXSCREEN);
            if (ct.deskH == 0) ct.deskH = GetSystemMetrics(SM_CYSCREEN);

            ct.areaW = ParseInput(hW);
            ct.areaH = ParseInput(hH);
            ct.areaCX = ParseInput(hCX);
            ct.areaCY = ParseInput(hCY);
            ct.areaRot = ParseInput(hRot);
            ct.areaRatio = g_configRatio;
            ct.clipArea = g_clipArea;
            ct.lockDrag = g_lockDrag;

            CompactPenSample cur = g_livePen.current;
            ct.penRawX = cur.raw_x;
            ct.penRawY = cur.raw_y;
            ct.penSiX = cur.si_x;
            ct.penSiY = cur.si_y;
            int monW = (ct.monW > 0) ? ct.monW : 1920;
            int monH = (ct.monH > 0) ? ct.monH : 1080;
            ct.penPx = static_cast<int32_t>((static_cast<int64_t>(cur.si_x) * monW + 32767) / 65535);
            ct.penPy = static_cast<int32_t>((static_cast<int64_t>(cur.si_y) * monH + 32767) / 65535);
            ct.penUn = cur.un;
            ct.penVn = cur.vn;
            ct.penPressure = cur.pressure;
            ct.penTip = (cur.tip != 0);
            ct.penBarrel = (cur.barrel != 0);
            ct.penInRange = (cur.in_range != 0);

            uint32_t widx = g_livePen.write_idx.load(std::memory_order_relaxed);
            size_t count = (std::min)(static_cast<size_t>(widx), LivePenTelemetry::TRAJ_CAP);
            ct.historyCount = count;
            for (size_t i = 0; i < count; ++i) {
                size_t slot = (widx - count + i) % LivePenTelemetry::TRAJ_CAP;
                const auto& hs = g_livePen.history[slot];
                ct.history[i].rx = hs.raw_x;
                ct.history[i].ry = hs.raw_y;
                ct.history[i].px = static_cast<int32_t>((static_cast<int64_t>(hs.si_x) * monW + 32767) / 65535);
                ct.history[i].py = static_cast<int32_t>((static_cast<int64_t>(hs.si_y) * monH + 32767) / 65535);
                ct.history[i].p = hs.pressure;
                ct.history[i].tip = (hs.tip != 0);
            }

            ct.hz = s_hzEma;
            static uint64_t s_lastSendCount = 0;
            static double s_sendHzEma = 0.0;
            uint64_t curSend = g_sendInputsSent.load(std::memory_order_relaxed);
            if (curSend < s_lastSendCount) {
                s_lastSendCount = 0;
                s_sendHzEma = 0.0;
            }
            double sendHz = (curSend - s_lastSendCount) / 0.5;
            s_lastSendCount = curSend;
            s_sendHzEma = (s_sendHzEma == 0.0) ? sendHz : (s_sendHzEma * 0.3 + sendHz * 0.7);
            ct.sendHz = s_sendHzEma;

            ct.ep = bestEp;
            ct.okCount = w_ok;
            ct.rejCount = w_rej;
            ct.sendCount = curSend;
            ct.coalescedCount = g_reportsCoalesced.load(std::memory_order_relaxed);
            ct.clippedCount = g_reportsClipped.load(std::memory_order_relaxed);
            ct.ringOverflowCount = g_ringOverflows.load(std::memory_order_relaxed);
            ct.ringMaxDepth = g_ringMaxDepth.load(std::memory_order_relaxed);
            ct.reconnectCount = g_reconnectCount.load(std::memory_order_relaxed);
            ct.dedupPct = dedupPct;
            ct.extrapEnabled = (g_extrapolationMm > 0.0 || g_extrapolation);
            ct.extrapTau = g_extrapolationTau;
            ct.extrapLeadMm = g_diagLeadMm100.load(std::memory_order_relaxed) / 100.0;
            ct.penSpeedMmS = g_diagSpeedMmS10.load(std::memory_order_relaxed) / 10.0;
            ct.filterAlpha = g_diagAlpha1000.load(std::memory_order_relaxed) / 1000.0;
            ct.spinPercent = g_spinPercent;
            ct.filterPercent = g_filterPercent;
            ct.motionFilterPercent = g_motionFilterPercent;
            uint64_t wakeTot = g_waitWakeTotal.load(std::memory_order_relaxed);
            uint64_t spinHits = g_spinWakeHits.load(std::memory_order_relaxed);
            ct.spinHitPct = (wakeTot > 0) ? (spinHits * 100.0 / wakeTot) : 0.0;
            ct.lat_p50 = lat_p50;
            ct.lat_p99 = lat_p99;
            ct.lat_max = lat_max;
            ct.jit = jit;
            ct.intvMinUs = g_intvMinUs.load(std::memory_order_relaxed);
            ct.intvAvgUs = jit_avgintv;
            ct.intvMaxUs = g_intvMaxUs.load(std::memory_order_relaxed);
            ct.lastErr = lastErr;
            ct.connCount = eps;
            ct.sharedMode = isShared;
            for (int i = 0; i < 4; ++i) {
                ct.epCounts[i] = g_epCount[i].load(std::memory_order_relaxed);
            }
            UpdatePinnedTelemetry(ct);
        }
    }

    else {
        if (IsPointJitActive()) {
            snprintf(title, sizeof(title), "osu!Point [PointJIT Active] - [Waiting for tablet...]");
            snprintf(tip, sizeof(tip), "osu!Point [PointJIT Active] - Waiting for tablet...");
        } else {
            snprintf(title, sizeof(title), "osu!Point - [Waiting for tablet...]");
            snprintf(tip, sizeof(tip), "osu!Point - Waiting for tablet...");
        }
        if (g_debugMode) {
            SetConsoleTitleA("osu!Point Debug - Waiting for tablet...");
            ConsoleTelemetry ct;
            ct.connected = false;
            if (g_target_monitor_idx >= 0 && g_target_monitor_idx < static_cast<int>(g_monitors.size())) {
                const auto& m = g_monitors[g_target_monitor_idx];
                ct.monIdx = g_target_monitor_idx;
                ct.monW = m.rc.right - m.rc.left;
                ct.monH = m.rc.bottom - m.rc.top;
                ct.monX = m.rc.left;
                ct.monY = m.rc.top;
            }
            ct.deskW = GetSystemMetrics(SM_CXVIRTUALSCREEN);
            ct.deskH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
            if (ct.deskW == 0) ct.deskW = GetSystemMetrics(SM_CXSCREEN);
            if (ct.deskH == 0) ct.deskH = GetSystemMetrics(SM_CYSCREEN);
            ct.areaW = ParseInput(hW);
            ct.areaH = ParseInput(hH);
            ct.areaCX = ParseInput(hCX);
            ct.areaCY = ParseInput(hCY);
            ct.areaRot = ParseInput(hRot);
            ct.areaRatio = g_configRatio;
            ct.clipArea = g_clipArea;
            ct.lockDrag = g_lockDrag;
            UpdatePinnedTelemetry(ct);
        }
    }

    SetWindowTextIfChanged(g_hwnd, title);
    static char s_lastTrayTip[128] = "";
    if (strncmp(s_lastTrayTip, tip, sizeof(s_lastTrayTip) - 1) != 0) {
        strncpy_s(s_lastTrayTip, sizeof(s_lastTrayTip), tip, _TRUNCATE);
        strncpy_s(g_nid.szTip, sizeof(g_nid.szTip), tip, _TRUNCATE);
        Shell_NotifyIconA(NIM_MODIFY, &g_nid);
    }
}

static void DeleteOldCopiedBgImageIfEnabled(const std::string& oldImg, const std::string& newPath) {
    if (!g_deleteOldBgImage || oldImg.empty() || _stricmp(oldImg.c_str(), newPath.c_str()) == 0) {
        return;
    }
    const char* oldFname = strrchr(oldImg.c_str(), '\\');
    if (!oldFname) oldFname = strrchr(oldImg.c_str(), '/');
    oldFname = oldFname ? (oldFname + 1) : oldImg.c_str();

    auto trackIt = std::find_if(g_copiedBgImages.begin(), g_copiedBgImages.end(),
        [&](const std::string& item) {
            return _stricmp(item.c_str(), oldImg.c_str()) == 0 || _stricmp(item.c_str(), oldFname) == 0;
        });

    if (trackIt != g_copiedBgImages.end()) {
        std::string oldFullPath = oldImg;
        if (oldFullPath.find(':') == std::string::npos && oldFullPath.rfind("\\\\", 0) != 0) {
            oldFullPath = g_baseDir + oldImg;
        }
        bool isInsideBase = (_strnicmp(oldFullPath.c_str(), g_baseDir.c_str(), g_baseDir.length()) == 0);
        bool hasNoTraversal = (oldFullPath.find("..") == std::string::npos);
        const char* ext = strrchr(oldFullPath.c_str(), '.');
        bool validExt = ext && (_stricmp(ext, ".png") == 0 || _stricmp(ext, ".jpg") == 0 ||
                                _stricmp(ext, ".jpeg") == 0 || _stricmp(ext, ".bmp") == 0);

        std::string curNewFull = newPath;
        if (curNewFull.find(':') == std::string::npos && curNewFull.rfind("\\\\", 0) != 0) {
            curNewFull = g_baseDir + newPath;
        }

        if (isInsideBase && hasNoTraversal && validExt && _stricmp(oldFullPath.c_str(), curNewFull.c_str()) != 0) {
            if (s_pOriginalBgBitmap) {
                delete s_pOriginalBgBitmap;
                s_pOriginalBgBitmap = nullptr;
            }
            if (s_pBgBitmap) {
                delete s_pBgBitmap;
                s_pBgBitmap = nullptr;
            }
            DeleteFileA(oldFullPath.c_str());
            g_copiedBgImages.erase(trackIt);
        }
    }
}

static void FinishApplyBgImage(HWND hwnd, const std::string& newPath) {
    g_bgImagePath = newPath;
    LoadBackgroundImage(g_bgImagePath);
    TriggerBackingRedraw(hwnd);
    for (auto& cp : g_customPalettes) {
        if (_stricmp(cp.name.c_str(), g_activePalette.c_str()) == 0) {
            cp.bg_image = g_bgImagePath;
            break;
        }
    }
    SaveConfig();
}

static void ApplyBackgroundImageFile(HWND hwnd, const char* srcFile) {
    if (!srcFile || !srcFile[0]) return;
    std::string oldImg = g_bgImagePath;
    std::string newPath;

    if (g_copyBgImage) {
        const char* fname = strrchr(srcFile, '\\');
        if (!fname) fname = strrchr(srcFile, '/');
        fname = fname ? (fname + 1) : srcFile;
        std::string targetPath = g_baseDir + fname;
        if (_stricmp(srcFile, targetPath.c_str()) != 0) {
            DWORD attr = GetFileAttributesA(targetPath.c_str());
            if (attr == INVALID_FILE_ATTRIBUTES) {
                CopyFileA(srcFile, targetPath.c_str(), FALSE);
            }
        }
        auto it = std::find_if(g_copiedBgImages.begin(), g_copiedBgImages.end(),
            [&](const std::string& item) { return _stricmp(item.c_str(), fname) == 0; });
        if (it == g_copiedBgImages.end()) {
            g_copiedBgImages.push_back(fname);
        }
        newPath = fname;
    } else {
        newPath = srcFile;
    }

    DeleteOldCopiedBgImageIfEnabled(oldImg, newPath);
    FinishApplyBgImage(hwnd, newPath);
}

static bool GetPngEncoderClsid(CLSID* pClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<BYTE> buf(size);
    auto* pInfo = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    if (Gdiplus::GetImageEncoders(num, size, pInfo) != Gdiplus::Ok) return false;
    for (UINT i = 0; i < num; ++i) {
        if (pInfo[i].MimeType && wcscmp(pInfo[i].MimeType, L"image/png") == 0) {
            *pClsid = pInfo[i].Clsid;
            return true;
        }
    }
    return false;
}

static bool PasteBgImageFromClipboard(HWND hwnd) {
    if (!OpenClipboard(hwnd)) return false;

    // Case 1: File drop (copied image file from Explorer)
    if (IsClipboardFormatAvailable(CF_HDROP)) {
        HANDLE hDrop = GetClipboardData(CF_HDROP);
        if (hDrop) {
            char filePath[MAX_PATH] = "";
            if (DragQueryFileA(reinterpret_cast<HDROP>(hDrop), 0, filePath, MAX_PATH) > 0) {
                std::wstring wTest = Utf8ToUtf16(filePath);
                Gdiplus::Bitmap* probe = Gdiplus::Bitmap::FromFile(wTest.c_str());
                bool ok = (probe && probe->GetLastStatus() == Gdiplus::Ok && probe->GetWidth() > 0);
                if (probe) delete probe;
                if (ok) {
                    CloseClipboard();
                    ApplyBackgroundImageFile(hwnd, filePath);
                    return true;
                }
            }
        }
    }

    // Build target file path respecting Copy to App
    char nameBuf[64];
    snprintf(nameBuf, sizeof(nameBuf), "clipboard_bg_%llu.png", static_cast<unsigned long long>(GetTickCount64()));
    std::string destFullPath;
    std::string newPath;
    if (g_copyBgImage) {
        destFullPath = g_baseDir + nameBuf;
        newPath = nameBuf;
    } else {
        char tempDir[MAX_PATH] = "";
        DWORD tLen = GetTempPathA(MAX_PATH, tempDir);
        destFullPath = (tLen > 0 ? std::string(tempDir) : g_baseDir) + nameBuf;
        newPath = destFullPath;
    }

    bool saved = false;
    static const UINT s_pngFmt = RegisterClipboardFormatA("PNG");
    if (s_pngFmt && IsClipboardFormatAvailable(s_pngFmt)) {
        HANDLE hPng = GetClipboardData(s_pngFmt);
        if (hPng) {
            SIZE_T sz = GlobalSize(hPng);
            const void* ptr = GlobalLock(hPng);
            if (ptr && sz >= 8) {
                std::ofstream out(Utf8ToUtf16(destFullPath), std::ios::binary | std::ios::trunc);
                if (out.is_open()) {
                    out.write(static_cast<const char*>(ptr), static_cast<std::streamsize>(sz));
                    saved = out.good();
                }
            }
            if (ptr) GlobalUnlock(hPng);
        }
    }

    if (!saved) {
        CLSID pngClsid{};
        if (GetPngEncoderClsid(&pngClsid)) {
            Gdiplus::Bitmap* clipBmp = nullptr;
            if (IsClipboardFormatAvailable(CF_BITMAP)) {
                HBITMAP hBmp = reinterpret_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
                HPALETTE hPal = reinterpret_cast<HPALETTE>(GetClipboardData(CF_PALETTE));
                if (hBmp) {
                    clipBmp = Gdiplus::Bitmap::FromHBITMAP(hBmp, hPal);
                }
            } else if (IsClipboardFormatAvailable(CF_DIB)) {
                HANDLE hDib = GetClipboardData(CF_DIB);
                if (hDib) {
                    auto* pBmi = reinterpret_cast<BITMAPINFO*>(GlobalLock(hDib));
                    if (pBmi) {
                        DWORD clrUsed = pBmi->bmiHeader.biClrUsed;
                        if (clrUsed == 0 && pBmi->bmiHeader.biBitCount <= 8) {
                            clrUsed = 1u << pBmi->bmiHeader.biBitCount;
                        }
                        DWORD maskBytes = (pBmi->bmiHeader.biCompression == BI_BITFIELDS && pBmi->bmiHeader.biSize == sizeof(BITMAPINFOHEADER)) ? 12 : 0;
                        const BYTE* bits = reinterpret_cast<const BYTE*>(pBmi) + pBmi->bmiHeader.biSize + clrUsed * sizeof(RGBQUAD) + maskBytes;
                        clipBmp = Gdiplus::Bitmap::FromBITMAPINFO(pBmi, const_cast<BYTE*>(bits));
                        GlobalUnlock(hDib);
                    }
                }
            }
            if (clipBmp) {
                if (clipBmp->GetLastStatus() == Gdiplus::Ok) {
                    std::wstring wDest = Utf8ToUtf16(destFullPath);
                    saved = (clipBmp->Save(wDest.c_str(), &pngClsid, nullptr) == Gdiplus::Ok);
                }
                delete clipBmp;
            }
        }
    }

    CloseClipboard();

    if (!saved) {
        MessageBeep(MB_ICONWARNING);
        return false;
    }

    std::string oldImg = g_bgImagePath;
    if (g_copyBgImage) {
        auto it = std::find_if(g_copiedBgImages.begin(), g_copiedBgImages.end(),
            [&](const std::string& item) { return _stricmp(item.c_str(), newPath.c_str()) == 0; });
        if (it == g_copiedBgImages.end()) {
            g_copiedBgImages.push_back(newPath);
        }
    }

    DeleteOldCopiedBgImageIfEnabled(oldImg, newPath);
    FinishApplyBgImage(hwnd, newPath);
    return true;
}

static std::string GetComboSelectedText(HWND hCbo) {
    if (!hCbo) return "";
    int sel = static_cast<int>(SendMessage(hCbo, CB_GETCURSEL, 0, 0));
    if (sel == CB_ERR) return "";
    char buf[64] = "";
    SendMessageA(hCbo, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(buf));
    return std::string(buf);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_INPUT) {
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    
    if (msg == 0x02E0) { // WM_DPICHANGED
        int newDpi = HIWORD(wParam);
        if (newDpi <= 0) newDpi = 96;
        g_uiScale = newDpi / 96.0;

        RECT* prcNewWindow = reinterpret_cast<RECT*>(lParam);
        RECT scaledRc = { 0, 0, static_cast<int>(std::round(BASE_WIDTH * g_uiScale)), static_cast<int>(std::round(BASE_HEIGHT * g_uiScale)) };
        DWORD winStyle = static_cast<DWORD>(GetWindowLongPtrA(hwnd, GWL_STYLE));
        AdjustWindowRectForDpi(&scaledRc, winStyle, newDpi);

        SetWindowPos(hwnd, NULL, prcNewWindow->left, prcNewWindow->top,
            scaledRc.right - scaledRc.left,
            scaledRc.bottom - scaledRc.top,
            SWP_NOZORDER | SWP_NOACTIVATE);

        g_backingDirty = true;
        UpdateAppFonts(newDpi);
        RelayoutUI(hwnd);
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
        return 0;
    }
    if (msg == WM_DEVICECHANGE) {
        if (wParam == DBT_DEVICEARRIVAL) {
            if (g_hDevice.load(std::memory_order_acquire) == INVALID_HANDLE_VALUE && g_hDeviceChangeEvent) {
                SetEvent(g_hDeviceChangeEvent);
            }
        } else if (wParam == DBT_DEVICEREMOVECOMPLETE) {
            auto* di = reinterpret_cast<PDEV_BROADCAST_DEVICEINTERFACE_A>(lParam);
            if (di && di->dbcc_devicetype == DBT_DEVTYP_DEVICEINTERFACE && di->dbcc_name[0] != '\0') {
                char vidPidTag[32];
                snprintf(vidPidTag, sizeof(vidPidTag), "vid_%04x&pid_%04x", g_spec.vid, g_spec.pid);
                std::string removedLower = ToLower(di->dbcc_name);
                if (removedLower.find(vidPidTag) != std::string::npos) {
                    extern char g_removedPath[260];
                    extern std::atomic<bool> g_removalPending;
                    strncpy_s(g_removedPath, sizeof(g_removedPath), di->dbcc_name, _TRUNCATE);
                    g_removalPending.store(true, std::memory_order_release);
                    if (g_hDeviceChangeEvent) {
                        SetEvent(g_hDeviceChangeEvent);
                    }
                }
            }
        }
        return TRUE;
    }
    static const UINT s_wmTabletQuery = RegisterWindowMessageA("TabletQuerySystemGestureStatus");
    if (s_wmTabletQuery && msg == s_wmTabletQuery) {
        return 0x00000001 | 0x00000008 | 0x00000010 | 0x00000100 | 0x00000200 | 0x00008000 | 0x00010000 | 0x00080000 | 0x00100000;
    }
    if (msg == WM_DISPLAYCHANGE) {
        RefreshMonitors();
        UpdateValues();
        UpdateStatusText();
        return 0;
    }
    if (msg == WM_TIMER && wParam == 1) {
        CheckConfigFileReload();
        CheckPointJitIpcUpdates();
        UpdateStatusText();
        return 0;
    }
    if (msg == WM_USER + 10) {
        UpdateStatusText();
        return 0;
    }
    if (msg == WM_USER + 11) {
        if (g_nid.hWnd) {
            std::string conf = GetConflictingDriverProcess();
            g_nid.uFlags |= NIF_INFO;
            g_nid.dwInfoFlags = NIIF_WARNING;
            strncpy_s(g_nid.szInfoTitle, sizeof(g_nid.szInfoTitle), "osu!Point Conflict", _TRUNCATE);
            if (!conf.empty()) {
                snprintf(g_nid.szInfo, sizeof(g_nid.szInfo), "CONFLICT: Close %s or use HidHide. Cursor may jerk!", conf.c_str());
            } else {
                strncpy_s(g_nid.szInfo, sizeof(g_nid.szInfo), "CONFLICT: Native tablet driver detected. Close it or use HidHide!", _TRUNCATE);
            }
            Shell_NotifyIconA(NIM_MODIFY, &g_nid);
            g_nid.uFlags &= ~NIF_INFO;
        }
        return 0;
    }
    if (msg == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE) {
        CheckConfigFileReload();
    }
    if (msg == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_MINIMIZE) {
        ShowWindow(hwnd, SW_HIDE);
        KillTimer(hwnd, 1);
        HWND hCon = GetConsoleWindow();
        if (hCon) ShowWindow(hCon, SW_HIDE);
        return 0;
    }
    if (msg == WM_SIZE && wParam == SIZE_MINIMIZED) {
        ShowWindow(hwnd, SW_HIDE);
        KillTimer(hwnd, 1);
        HWND hCon = GetConsoleWindow();
        if (hCon) ShowWindow(hCon, SW_HIDE);
        return 0;
    }
    if (msg == WM_TRAYICON) {
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            RestoreWindow(hwnd);
        }
        else if (lParam == WM_RBUTTONUP) {
            POINT pt;
            GetCursorPos(&pt);
            HMENU hMenu = CreatePopupMenu();
            InsertMenuA(hMenu, 0, MF_BYPOSITION | MF_STRING, IDM_TRAY_OPEN, "Open osu!Point");
            InsertMenuA(hMenu, 1, MF_BYPOSITION | MF_STRING | (g_penClick.load(std::memory_order_relaxed) ? MF_CHECKED : MF_UNCHECKED), IDM_TRAY_PENCLICK, "Pen Click");
            InsertMenuA(hMenu, 2, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
            InsertMenuA(hMenu, 3, MF_BYPOSITION | MF_STRING, IDM_TRAY_EXIT, "Exit");

            SetForegroundWindow(hwnd);
            TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
            DestroyMenu(hMenu);
        }
        return 0;
    }

    if (msg == WM_SETCURSOR) {
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            int hit = HitTestCanvas(pt.x, pt.y);
            if (hit == 0 || hit == 2) {
                SetCursor(LoadCursor(NULL, IDC_SIZENWSE));
                return TRUE;
            }
            else if (hit == 1 || hit == 3) {
                SetCursor(LoadCursor(NULL, IDC_SIZENESW));
                return TRUE;
            }
            else if (hit == 4 || hit == 5) {
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));
                return TRUE;
            }
            else {
                SetCursor(LoadCursor(NULL, IDC_ARROW));
                return TRUE;
            }
        }
    }
    if (msg == WM_LBUTTONDOWN) {
        if (!g_lockDrag) {
            int mx = GET_X_LPARAM(lParam);
            int my = GET_Y_LPARAM(lParam);
            int hit = HitTestCanvas(mx, my);
            if (hit != -1) {
                SetCapture(hwnd);
                g_dragStartMouse = { mx, my };
                TransformConfig cfg = g_cfgStore.Load();
                g_dragOrigW = cfg.width_mm;
                g_dragOrigH = cfg.height_mm;
                g_dragOrigCX = cfg.cx;
                g_dragOrigCY = cfg.cy;

                if (hit == 0) g_dragMode = DragMode::ResizeCorner0;
                else if (hit == 1) g_dragMode = DragMode::ResizeCorner1;
                else if (hit == 2) g_dragMode = DragMode::ResizeCorner2;
                else if (hit == 3) g_dragMode = DragMode::ResizeCorner3;
                else g_dragMode = DragMode::Move;
                return 0;
            }
        }
    }
    if (msg == WM_MOUSEMOVE && g_dragMode != DragMode::None) {
        int mx = GET_X_LPARAM(lParam);
        int my = GET_Y_LPARAM(lParam);

        static int s_lastMx = -1, s_lastMy = -1;
        if (mx == s_lastMx && my == s_lastMy) return 0;
        s_lastMx = mx;
        s_lastMy = my;

        if (g_dragMode == DragMode::Move) {
            double dx = (mx - g_dragStartMouse.x) / g_previewScale;
            double dy = (my - g_dragStartMouse.y) / g_previewScale;
            double ncx = g_dragOrigCX + dx;
            double ncy = g_dragOrigCY + dy;

            ncx = (std::max)(0.0, (std::min)(g_spec.phys_w, ncx));
            ncy = (std::max)(0.0, (std::min)(g_spec.phys_h, ncy));

            g_isUpdatingUI = true;
            SetWindowTextIfChanged(hCX, FormatDouble(ncx));
            SetWindowTextIfChanged(hCY, FormatDouble(ncy));
            g_isUpdatingUI = false;

            TransformConfig cfg = g_cfgStore.Load();
            SetTransform(cfg.width_mm, cfg.height_mm, ncx, ncy, cfg.rotation_deg, g_target_monitor_idx);
        }
        else {
            TransformConfig cfg = g_cfgStore.Load();
            double rad = (-cfg.rotation_deg) * (PI / 180.0);
            double cos_val = std::cos(rad);
            double sin_val = std::sin(rad);

            double curWorldX = (mx - g_originX) / g_previewScale - g_dragOrigCX;
            double curWorldY = (my - g_originY) / g_previewScale - g_dragOrigCY;

            double lx = curWorldX * cos_val - curWorldY * sin_val;
            double ly = curWorldX * sin_val + curWorldY * cos_val;

            double nw = std::abs(lx) * 2.0;
            double nh = std::abs(ly) * 2.0;

            if (g_lockRatio) {
                char rBuf[32];
                GetWindowTextA(hRatio, rBuf, 32);
                double ratio = ParseAspectRatio(rBuf);
                nh = nw / ratio;
            }

            nw = (std::max)(2.0, (std::min)(g_spec.phys_w, nw));
            nh = (std::max)(2.0, (std::min)(g_spec.phys_h, nh));

            g_isUpdatingUI = true;
            SetWindowTextIfChanged(hW, FormatDouble(nw));
            SetWindowTextIfChanged(hH, FormatDouble(nh));
            g_isUpdatingUI = false;

            SetTransform(nw, nh, cfg.cx, cfg.cy, cfg.rotation_deg, g_target_monitor_idx);
        }

        const double sc = g_uiScale;
        auto S = [sc](int v) noexcept -> int { return static_cast<int>(std::round(v * sc)); };
        RECT rightCardRc = { S(RIGHT_CARD_X), S(RIGHT_CARD_Y), S(RIGHT_CARD_X + RIGHT_CARD_W), S(RIGHT_CARD_Y + RIGHT_CARD_H) };
        InvalidateRect(hwnd, &rightCardRc, FALSE);
        return 0;
    }
    if (msg == WM_LBUTTONUP && g_dragMode != DragMode::None) {
        ReleaseCapture();
        g_dragMode = DragMode::None;
        SaveConfig();
        return 0;
    }

    if (msg == WM_COMMAND) {
        if (LOWORD(wParam) == 1050) {
            SwitchTab(0);
            return 0;
        }
        if (LOWORD(wParam) == 1051) {
            SwitchTab(1);
            return 0;
        }
        if (LOWORD(wParam) == 1052) {
            SwitchTab(2);
            return 0;
        }
        if (LOWORD(wParam) == 1046) {
            SwitchSubTab(0);
            return 0;
        }
        if (LOWORD(wParam) == 1047) {
            SwitchSubTab(1);
            return 0;
        }
        if (LOWORD(wParam) == 1048) {
            SwitchSubTab(2);
            return 0;
        }
        if (LOWORD(wParam) == 1043) {
            ShowHelpManual(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == 1053) {
            g_uiOutline = !g_uiOutline;
            if (chkOutline) InvalidateRect(chkOutline, NULL, FALSE);
            SaveConfig();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1057) {
            g_transformConfig.unlock_limits = !g_transformConfig.unlock_limits;
            g_unlockLimits = g_transformConfig.unlock_limits;
            if (chkUnlockLimits) InvalidateRect(chkUnlockLimits, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1058) {
            g_uiOutlineOpacity = (g_uiOutlineOpacity != 0 ? 0 : 1);
            if (btnOutlineOpacity) InvalidateRect(btnOutlineOpacity, NULL, FALSE);
            SaveConfig();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1064) {
            g_uiAreaOpacity = (g_uiAreaOpacity != 0 ? 0 : 1);
            if (btnAreaOpacity) InvalidateRect(btnAreaOpacity, NULL, FALSE);
            SaveConfig();
            TriggerBackingRedraw(hwnd);
        }
        if (HIWORD(wParam) == CBN_SELCHANGE && reinterpret_cast<HWND>(lParam) == hCboStyle) {
            int sel = static_cast<int>(SendMessage(hCboStyle, CB_GETCURSEL, 0, 0));
            if (sel >= 0) {
                g_uiStyle = sel;
                SetAcrylicBlur(hwnd, g_uiStyle == UI_STYLE_ACRYLIC);
                SaveConfig();
                TriggerBackingRedraw(hwnd);
            }
        }
        if (HIWORD(wParam) == CBN_SELCHANGE && reinterpret_cast<HWND>(lParam) == hCboBlurType) {
            int sel = static_cast<int>(SendMessage(hCboBlurType, CB_GETCURSEL, 0, 0));
            if (sel >= 0) {
                g_bgBlurType = sel;
                ApplyBgBlur();
                SaveConfig();
                TriggerBackingRedraw(hwnd);
            }
        }
        if (HIWORD(wParam) == CBN_SELCHANGE && reinterpret_cast<HWND>(lParam) == hCboBaseTheme) {
            int sel = static_cast<int>(SendMessage(hCboBaseTheme, CB_GETCURSEL, 0, 0));
            if (sel >= 0) {
                g_themeBase = (sel == 2 ? "Light" : (sel == 1 ? "Dark" : (sel == 3 ? "Classic" : "System")));
                UpdateSystemAccentPalette();
                SaveConfig();
                TriggerBackingRedraw(hwnd);
            }
        }
        if (LOWORD(wParam) == 1054) g_filterPercent = (std::max)(0, g_filterPercent - 5);
        if (LOWORD(wParam) == 1055) g_filterPercent = (g_filterPercent == 0) ? 20 : 0;
        if (LOWORD(wParam) == 1056) {
            int maxV = g_transformConfig.unlock_limits ? 500 : 100;
            g_filterPercent = (std::min)(maxV, g_filterPercent + 5);
        }
        if (LOWORD(wParam) >= 1054 && LOWORD(wParam) <= 1056) {
            g_transformConfig.filter_percent = g_filterPercent;
            UpdateAntiNoiseDisplay();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1069) g_motionFilterPercent = (std::max)(0, g_motionFilterPercent - 5);
        if (LOWORD(wParam) == 1070) g_motionFilterPercent = (g_motionFilterPercent == 0) ? 20 : 0;
        if (LOWORD(wParam) == 1071) {
            int maxV = g_transformConfig.unlock_limits ? 500 : 100;
            g_motionFilterPercent = (std::min)(maxV, g_motionFilterPercent + 5);
        }
        if (LOWORD(wParam) >= 1069 && LOWORD(wParam) <= 1071) {
            g_transformConfig.motion_filter_percent = g_motionFilterPercent;
            UpdateMotionFilterDisplay();
            SaveConfig();
        }
        if (HIWORD(wParam) == CBN_SELCHANGE && reinterpret_cast<HWND>(lParam) == hCboMon) {
            int sel = static_cast<int>(SendMessage(hCboMon, CB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(g_monitors.size())) {
                g_target_monitor_idx = sel;
            }
            else {
                g_target_monitor_idx = -1;
            }
            InvalidateRect(hCboMon, NULL, TRUE);
            UpdateValues();
            UpdateStatusText();
        }
        if (LOWORD(wParam) == 1004) {
            g_lockDrag = !g_lockDrag;
            InvalidateRect(chkLockDrag, NULL, FALSE);
            InvalidateRect(hwnd, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1005) {
            g_clipArea = !g_clipArea;
            InvalidateRect(chkClipArea, NULL, FALSE);
            UpdateValues();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1006 || LOWORD(wParam) == IDM_TRAY_PENCLICK) {
            bool nextState = !g_penClick.load(std::memory_order_relaxed);
            g_penClick.store(nextState, std::memory_order_relaxed);
            if (chkPenClick) InvalidateRect(chkPenClick, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1007) {
            g_debugMode = !g_debugMode;
            if (chkDebugMode) InvalidateRect(chkDebugMode, NULL, FALSE);
            SetupDebugConsole(g_debugMode);
            if (g_debugMode) {
                ResetDebugTelemetry();
            }
            UpdateStatusText();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1003) {
            AutoMatchRatio();
        }
        if (LOWORD(wParam) == 1008) {
            AutoMatchAreaRatio();
        }
        if (LOWORD(wParam) == 1009) {
            g_antialiasing = !g_antialiasing;
            if (chkAntiAlias) InvalidateRect(chkAntiAlias, NULL, FALSE);
            InvalidateRect(hwnd, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1073) {
            SetStartWithWindows(!g_startWithWindows);
            if (chkStartWin) InvalidateRect(chkStartWin, NULL, FALSE);
            InvalidateRect(hwnd, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1076) {
            g_showAreaText = !g_showAreaText;
            if (chkAreaText) InvalidateRect(chkAreaText, NULL, FALSE);
            SaveConfig();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1077) {
            g_showAreaArrows = !g_showAreaArrows;
            if (chkAreaArrows) InvalidateRect(chkAreaArrows, NULL, FALSE);
            SaveConfig();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1074) {
            ShowPluginManager(hwnd);
        }
        if (LOWORD(wParam) == 1075) {
            g_pluginsBypass = !g_pluginsBypass;
            if (chkPluginsBypass) InvalidateRect(chkPluginsBypass, NULL, FALSE);
            InvalidateRect(hwnd, NULL, FALSE);
            // SaveConfig() refreshes g_lastConfigTime, so CheckConfigFileReload()
            // never sees this change — push the config into the pipeline directly
            // (bumps g_cfgStore sequence so cachedPluginsActive is re-read).
            TransformConfig cfg = g_cfgStore.Load();
            SetTransform(cfg.width_mm, cfg.height_mm, cfg.cx, cfg.cy, cfg.rotation_deg, g_target_monitor_idx);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1025) {
            g_extrapolation = !g_extrapolation;
            if (chkExtrapolate) InvalidateRect(chkExtrapolate, NULL, FALSE);
            UpdateValues();
        }
        if (LOWORD(wParam) == 1010) {
            std::string pBuf = GetComboSelectedText(hCboPreset);
            std::string curName = !pBuf.empty() ? pBuf : g_activePresetName;
            std::string newName = PromptPresetName(hwnd, curName);
            if (!newName.empty()) {
                SavePreset(newName);
            }
        }
        if (LOWORD(wParam) == 1011) {
            std::string pBuf = GetComboSelectedText(hCboPreset);
            if (!pBuf.empty()) {
                DeletePreset(pBuf);
            }
        }
        if (LOWORD(wParam) == 1012 && HIWORD(wParam) == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(hCboPreset, CB_GETCURSEL, 0, 0));
            if (sel != CB_ERR && sel < static_cast<int>(g_presets.size())) {
                ApplyPreset(g_presets[sel].name);
            }
        }
        if (LOWORD(wParam) == 1013 && HIWORD(wParam) == CBN_SELCHANGE) {
            int sel = static_cast<int>(SendMessage(hCboPalette, CB_GETCURSEL, 0, 0));
            if (sel >= 0 && sel < static_cast<int>(g_numPalettes)) {
                g_activePalette = g_availablePalettes[sel].id;
                UpdateSystemAccentPalette();
                g_bgImagePath = "";
                LoadBackgroundImage("");
                TriggerBackingRedraw(hwnd);
                SaveConfig();
            } else if (sel >= static_cast<int>(g_numPalettes) && sel < static_cast<int>(g_numPalettes + g_customPalettes.size())) {
                size_t custIdx = sel - g_numPalettes;
                g_activePalette = g_customPalettes[custIdx].name;
                UpdateSystemAccentPalette();
                g_bgImagePath = g_customPalettes[custIdx].bg_image;
                LoadBackgroundImage(g_bgImagePath);
                TriggerBackingRedraw(hwnd);
                SaveConfig();
            }
        }
        if (LOWORD(wParam) == 1016) {
            static COLORREF s_custColors[16] = { 0 };
            CHOOSECOLORA cc{};
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hwnd;
            cc.rgbResult = g_colorAccent;
            cc.lpCustColors = s_custColors;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorA(&cc)) {
                g_activePalette = "Custom";
                SaveCustomPalette("Custom", cc.rgbResult, g_bgImagePath);
                UpdateSystemAccentPalette();
                RefreshPaletteCombo();
                SaveConfig();
                g_backingDirty = true;
                RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
            }
        }
        if (LOWORD(wParam) == 1017) {
            std::string pBuf = GetComboSelectedText(hCboPalette);
            std::string curName = !pBuf.empty() ? pBuf : g_activePalette;
            if (_stricmp(curName.c_str(), "system") == 0 || _stricmp(curName.c_str(), "System Accent") == 0) curName = "Custom";
            std::string newName = PromptPaletteName(hwnd, curName);
            if (!newName.empty()) {
                SaveCustomPalette(newName, g_colorAccent, g_bgImagePath);
                g_activePalette = newName;
                UpdateSystemAccentPalette();
                RefreshPaletteCombo();
                SaveConfig();
                g_backingDirty = true;
                RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
            }
        }
        if (LOWORD(wParam) == 1018) {
            std::string pBuf = GetComboSelectedText(hCboPalette);
            if (!pBuf.empty()) {
                DeleteCustomPalette(pBuf);
                RefreshPaletteCombo();
                g_backingDirty = true;
                RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
            }
        }
        if (LOWORD(wParam) == 1019) g_uiOpacity = (std::max)(0, g_uiOpacity - 5);
        if (LOWORD(wParam) == 1020) g_uiOpacity = 80;
        if (LOWORD(wParam) == 1021) g_uiOpacity = (std::min)(100, g_uiOpacity + 5);
        if (LOWORD(wParam) >= 1019 && LOWORD(wParam) <= 1021) {
            UpdateOpacityDisplay();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1022) g_bgBlur = (std::max)(0, g_bgBlur - 2);
        if (LOWORD(wParam) == 1023) g_bgBlur = (g_bgBlur == 0) ? 6 : 0;
        if (LOWORD(wParam) == 1024) g_bgBlur = (std::min)(20, g_bgBlur + 2);
        if (LOWORD(wParam) >= 1022 && LOWORD(wParam) <= 1024) {
            UpdateBlurDisplay();
            ApplyBgBlur();
            TriggerBackingRedraw(hwnd);
        }
        if (LOWORD(wParam) == 1026) g_extrapolationMm = (std::max)(0.0, g_extrapolationMm - (g_transformConfig.unlock_limits ? 1.0 : 0.5));
        if (LOWORD(wParam) == 1027) g_extrapolationMm = (g_extrapolationMm == 0.0) ? 1.5 : 0.0;
        if (LOWORD(wParam) == 1028) {
            double maxV = g_transformConfig.unlock_limits ? 50.0 : 15.0;
            g_extrapolationMm = (std::min)(maxV, g_extrapolationMm + (g_transformConfig.unlock_limits ? 1.0 : 0.5));
        }
        if (LOWORD(wParam) >= 1026 && LOWORD(wParam) <= 1028) {
            g_transformConfig.extrapolation_mm = g_extrapolationMm;
            UpdateExtrapolateDisplay();
            UpdateValues();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1029) g_ratioPrecision = (std::max)(1, g_ratioPrecision - 1);
        if (LOWORD(wParam) == 1030) g_ratioPrecision = 2;
        if (LOWORD(wParam) == 1031) g_ratioPrecision = (std::min)(8, g_ratioPrecision + 1);
        if (LOWORD(wParam) >= 1029 && LOWORD(wParam) <= 1031) {
            UpdateRatioPrecisionDisplay();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1034) g_spinPercent = (std::max)(0, g_spinPercent - 10);
        if (LOWORD(wParam) == 1035) g_spinPercent = (g_spinPercent == 0) ? 20 : 0;
        if (LOWORD(wParam) == 1036) g_spinPercent = (std::min)(100, g_spinPercent + 10);
        if (LOWORD(wParam) >= 1034 && LOWORD(wParam) <= 1036) {
            UpdateSpinDisplay();
            UpdateValues();
            SaveConfig();
        }
        if (LOWORD(wParam) == 1014) {
            char szFile[MAX_PATH] = "";
            OPENFILENAMEA ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = "Image Files (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files (*.*)\0*.*\0";
            ofn.lpstrFile = szFile;
            ofn.nMaxFile = sizeof(szFile);
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameA(&ofn)) {
                ApplyBackgroundImageFile(hwnd, szFile);
            }
        }
        if (LOWORD(wParam) == 1032) {
            g_copyBgImage = !g_copyBgImage;
            if (chkCopyBgImage) InvalidateRect(chkCopyBgImage, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1033) {
            g_deleteOldBgImage = !g_deleteOldBgImage;
            if (chkDeleteOldBg) InvalidateRect(chkDeleteOldBg, NULL, FALSE);
            SaveConfig();
        }
        if (LOWORD(wParam) == 1015) {
            g_bgImagePath = "";
            LoadBackgroundImage("");
            TriggerBackingRedraw(hwnd);
            for (auto& cp : g_customPalettes) {
                if (_stricmp(cp.name.c_str(), g_activePalette.c_str()) == 0) {
                    cp.bg_image = "";
                    break;
                }
            }
            SaveConfig();
        }
        if (LOWORD(wParam) == 1002) {
            g_lockRatio = !g_lockRatio;
            InvalidateRect(chkRatio, NULL, FALSE);
            UpdateRatioRowLayout(hwnd);
            if (g_lockRatio) {
                char rBuf[32];
                GetWindowTextA(hRatio, rBuf, 32);
                double ratio = ParseAspectRatio(rBuf);
                double curW = ParseInput(hW);
                g_isUpdatingUI = true;
                SetWindowTextA(hH, FormatDouble(curW / ratio).c_str());
                g_isUpdatingUI = false;
                UpdateValues();
            }
            SaveConfig();
        }
        if (HIWORD(wParam) == EN_CHANGE && g_guiReady && !g_isUpdatingUI) {
            HWND src = reinterpret_cast<HWND>(lParam);
            if (src == hRatio) {
                char rBuf[64] = "";
                GetWindowTextA(hRatio, rBuf, sizeof(rBuf));
                std::string s = rBuf;
                size_t dotPos = s.find_first_of(".,");
                if (dotPos != std::string::npos && s.find(':') == std::string::npos) {
                    size_t decDigits = s.length() - (dotPos + 1);
                    if (static_cast<int>(decDigits) > g_ratioPrecision) {
                        s = s.substr(0, dotPos + 1 + g_ratioPrecision);
                        g_isUpdatingUI = true;
                        SetWindowTextA(hRatio, s.c_str());
                        SendMessage(hRatio, EM_SETSEL, s.length(), s.length());
                        g_isUpdatingUI = false;
                    }
                }
            }
            if (g_lockRatio && (src == hW || src == hH || src == hRatio)) {
                char rBuf[32];
                GetWindowTextA(hRatio, rBuf, 32);
                double ratio = ParseAspectRatio(rBuf);
                g_isUpdatingUI = true;
                if (src == hW || src == hRatio) {
                    double cw = ParseInput(hW);
                    SetWindowTextA(hH, FormatDouble(cw / ratio).c_str());
                }
                else if (src == hH) {
                    double ch = ParseInput(hH);
                    SetWindowTextA(hW, FormatDouble(ch * ratio).c_str());
                }
                g_isUpdatingUI = false;
            }
            UpdateValues();
        }
        if (LOWORD(wParam) == 1001) {
            ResetToFullArea();
        }
        if (LOWORD(wParam) == IDM_TRAY_OPEN) {
            RestoreWindow(hwnd);
        }
        if (LOWORD(wParam) == IDM_TRAY_EXIT) {
            ShutdownDriver();
        }
    }
    if (msg == WM_CTLCOLORBTN) {
        // owner-drawn buttons paint fully in WM_DRAWITEM; a hollow brush
        // prevents the default erase fill from flashing them
        return reinterpret_cast<LRESULT>(GetStockObject(HOLLOW_BRUSH));
    }
    if (msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX) {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, COLOR_TEXT);
        SetBkColor(hdc, COLOR_EDIT_BG);
        return reinterpret_cast<LRESULT>(g_hBrushEdit);
    }
    if (msg == WM_CTLCOLORSTATIC) {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        HWND hStatic = reinterpret_cast<HWND>(lParam);
        SetBkMode(hdc, TRANSPARENT);
        if (s_pBgBitmap) {
            if (s_hBackingDC && hStatic) {
                RECT rc;
                GetClientRect(hStatic, &rc);
                POINT pt = { 0, 0 };
                MapWindowPoints(hStatic, hwnd, &pt, 1);
                int rw = rc.right - rc.left;
                int rh = rc.bottom - rc.top;
                BitBlt(hdc, 0, 0, rw, rh, s_hBackingDC, pt.x, pt.y, SRCCOPY);

                double lum = GetBackingLuminance(pt.x, pt.y, rw, rh);
                bool isDarkBg = (lum <= 135.0);
                COLORREF mainTextColor = isDarkBg ? RGB(245, 245, 250) : RGB(15, 15, 20);
                COLORREF shadowColor = isDarkBg ? RGB(0, 0, 0) : RGB(255, 255, 255);

                char text[128] = "";
                GetWindowTextA(hStatic, text, sizeof(text));
                if (text[0] != '\0') {
                    RECT shadowRc = rc;
                    OffsetRect(&shadowRc, 1, 1);
                    SetTextColor(hdc, shadowColor);
                    SelectObject(hdc, g_hFont);
                    DrawTextA(hdc, text, -1, &shadowRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                }

                SetTextColor(hdc, mainTextColor);
            } else {
                SetTextColor(hdc, COLOR_TEXT);
            }
            return reinterpret_cast<LRESULT>(GetStockObject(HOLLOW_BRUSH));
        }
        SetTextColor(hdc, COLOR_TEXT);
        SetBkColor(hdc, COLOR_CARD_BG);
        return reinterpret_cast<LRESULT>(g_hBrushCard);
    }
    if (msg == WM_DRAWITEM) {
        auto pDIS = reinterpret_cast<LPDRAWITEMSTRUCT>(lParam);

        BlitBackdrop(pDIS->hDC, pDIS->hwndItem, pDIS->rcItem.right, pDIS->rcItem.bottom);

        // Main Tab switcher buttons (1050: Area, 1051: Settings, 1052: Misc)
        if (pDIS->CtlID >= 1050 && pDIS->CtlID <= 1052) {
            int tabIdx = pDIS->CtlID - 1050;
            bool isSelected = (g_activeTab == tabIdx);
            COLORREF bgCol = isSelected ? (g_isLightTheme ? RGB(225, 225, 235) : RGB(36, 36, 44)) : (g_isLightTheme ? RGB(242, 242, 248) : RGB(26, 26, 32));
            COLORREF baseBorderCol = isSelected ? g_colorAccent : g_theme.cardBorder;
            COLORREF borderCol = (g_uiOutlineOpacity != 0) ? BlendColor(baseBorderCol, g_theme.cardBg, GetEffectiveOutlineAlphaByte()) : baseBorderCol;
            HBRUSH tabBg = CreateSolidBrush(bgCol);
            HPEN tabPen = CreatePen(PS_SOLID, 1, borderCol);
            HGDIOBJ ob = SelectObject(pDIS->hDC, tabBg);
            HGDIOBJ op = SelectObject(pDIS->hDC, tabPen);
            if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
                Rectangle(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom);
            } else {
                RoundRect(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom, 6, 6);
            }
            if (isSelected) {
                HPEN accPen = CreatePen(PS_SOLID, 2, g_colorAccent);
                HGDIOBJ oldAcc = SelectObject(pDIS->hDC, accPen);
                MoveToEx(pDIS->hDC, pDIS->rcItem.left + 8, pDIS->rcItem.bottom - 2, NULL);
                LineTo(pDIS->hDC, pDIS->rcItem.right - 8, pDIS->rcItem.bottom - 2);
                SelectObject(pDIS->hDC, oldAcc);
                DeleteObject(accPen);
            }
            SetBkMode(pDIS->hDC, TRANSPARENT);
            COLORREF tabTextCol = isSelected ? COLOR_TEXT : (g_isLightTheme ? RGB(70, 70, 85) : RGB(190, 190, 205));
            SetTextColor(pDIS->hDC, tabTextCol);
            SelectObject(pDIS->hDC, g_hFont);
            const char* tabLabel = (pDIS->CtlID == 1050) ? "Area" : ((pDIS->CtlID == 1051) ? "Settings" : "Misc");
            DrawTextA(pDIS->hDC, tabLabel, -1, &pDIS->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(pDIS->hDC, ob);
            SelectObject(pDIS->hDC, op);
            DeleteGdiObjects(tabBg, tabPen);
            return TRUE;
        }

        // Subtab switcher buttons (1046: Tune, 1047: Look, 1048: Theme)
        if (pDIS->CtlID >= 1046 && pDIS->CtlID <= 1048) {
            int subIdx = pDIS->CtlID - 1046;
            bool isSelected = (static_cast<int>(g_settingsSubTab) == subIdx);
            COLORREF bgCol = isSelected ? (g_isLightTheme ? RGB(225, 225, 235) : RGB(36, 36, 44)) : (g_isLightTheme ? RGB(242, 242, 248) : RGB(26, 26, 32));
            COLORREF baseBorderCol = isSelected ? g_colorAccent : g_theme.cardBorder;
            COLORREF borderCol = (g_uiOutlineOpacity != 0) ? BlendColor(baseBorderCol, g_theme.cardBg, GetEffectiveOutlineAlphaByte()) : baseBorderCol;
            HBRUSH tabBg = CreateSolidBrush(bgCol);
            HPEN tabPen = CreatePen(PS_SOLID, 1, borderCol);
            HGDIOBJ ob = SelectObject(pDIS->hDC, tabBg);
            HGDIOBJ op = SelectObject(pDIS->hDC, tabPen);
            if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
                Rectangle(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom);
            } else {
                RoundRect(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom, 4, 4);
            }
            if (isSelected) {
                HPEN accPen = CreatePen(PS_SOLID, 2, g_colorAccent);
                HGDIOBJ oldAcc = SelectObject(pDIS->hDC, accPen);
                MoveToEx(pDIS->hDC, pDIS->rcItem.left + 6, pDIS->rcItem.bottom - 2, NULL);
                LineTo(pDIS->hDC, pDIS->rcItem.right - 6, pDIS->rcItem.bottom - 2);
                SelectObject(pDIS->hDC, oldAcc);
                DeleteObject(accPen);
            }
            SetBkMode(pDIS->hDC, TRANSPARENT);
            COLORREF tabTextCol = isSelected ? COLOR_TEXT : (g_isLightTheme ? RGB(70, 70, 85) : RGB(190, 190, 205));
            SetTextColor(pDIS->hDC, tabTextCol);
            SelectObject(pDIS->hDC, (g_hFontSmall ? g_hFontSmall : g_hFont));
            const char* subLabel = (pDIS->CtlID == 1046) ? "Tune" : ((pDIS->CtlID == 1047) ? "Look" : "Theme");
            DrawTextA(pDIS->hDC, subLabel, -1, &pDIS->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(pDIS->hDC, ob);
            SelectObject(pDIS->hDC, op);
            DeleteGdiObjects(tabBg, tabPen);
            return TRUE;
        }

        // Owner-drawn buttons
        if (pDIS->CtlID == 1001 || pDIS->CtlID == 1003 || pDIS->CtlID == 1008 ||
            pDIS->CtlID == 1010 || pDIS->CtlID == 1011 || pDIS->CtlID == 1014 || pDIS->CtlID == 1015 ||
            pDIS->CtlID == 1016 || pDIS->CtlID == 1017 || pDIS->CtlID == 1018 ||
            pDIS->CtlID == 1019 || pDIS->CtlID == 1020 || pDIS->CtlID == 1021 ||
            pDIS->CtlID == 1022 || pDIS->CtlID == 1023 || pDIS->CtlID == 1024 ||
            pDIS->CtlID == 1026 || pDIS->CtlID == 1027 || pDIS->CtlID == 1028 ||
            pDIS->CtlID == 1029 || pDIS->CtlID == 1030 || pDIS->CtlID == 1031 ||
            pDIS->CtlID == 1034 || pDIS->CtlID == 1035 || pDIS->CtlID == 1036 || pDIS->CtlID == 1043 || pDIS->CtlID == 1054 || pDIS->CtlID == 1055 || pDIS->CtlID == 1056 || pDIS->CtlID == 1069 || pDIS->CtlID == 1070 || pDIS->CtlID == 1071 || pDIS->CtlID == 1074) {

            const bool isClassicBtn = (_stricmp(g_themeBase.c_str(), "classic") == 0);
            bool pressed = (pDIS->itemState & ODS_SELECTED) || (s_pressedCtrl == pDIS->hwndItem);
            COLORREF fillCol = pressed ? g_colorAccentPressed : COLOR_EDIT_BG;
            COLORREF baseBorderCol = pressed ? g_colorAccent : COLOR_BORDER;
            COLORREF borderCol = (g_uiOutlineOpacity != 0) ? BlendColor(baseBorderCol, g_theme.cardBg, GetEffectiveOutlineAlphaByte()) : baseBorderCol;

            if (isClassicBtn) {
                // v0.1.0 fields/buttons: sharp rectangle, 1px border
                HBRUSH btnBrush = CreateSolidBrush(fillCol);
                HPEN btnPen = CreatePen(PS_SOLID, 1, borderCol);
                HGDIOBJ ob = SelectObject(pDIS->hDC, btnBrush);
                HGDIOBJ op = SelectObject(pDIS->hDC, btnPen);
                Rectangle(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom);
                SelectObject(pDIS->hDC, ob);
                SelectObject(pDIS->hDC, op);
                DeleteGdiObjects(btnBrush, btnPen);
            } else if (s_pBgBitmap && !pressed && g_uiOpacity < 100) {
                Gdiplus::Graphics g(pDIS->hDC);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                BYTE ba = GetEffectiveCardAlphaByte();
                BYTE oa = (g_uiOutlineOpacity != 0) ? GetEffectiveOutlineAlphaByte() : ba;
                float bx = static_cast<float>(pDIS->rcItem.left);
                float by = static_cast<float>(pDIS->rcItem.top);
                float bw = static_cast<float>(pDIS->rcItem.right - pDIS->rcItem.left - 1);
                float bh = static_cast<float>(pDIS->rcItem.bottom - pDIS->rcItem.top - 1);
                float d = 6.0f;
                Gdiplus::GraphicsPath gp;
                gp.AddArc(bx, by, d, d, 180.0f, 90.0f);
                gp.AddArc(bx + bw - d, by, d, d, 270.0f, 90.0f);
                gp.AddArc(bx + bw - d, by + bh - d, d, d, 0.0f, 90.0f);
                gp.AddArc(bx, by + bh - d, d, d, 90.0f, 90.0f);
                gp.CloseFigure();
                Gdiplus::SolidBrush br(Gdiplus::Color(ba, GetRValue(fillCol), GetGValue(fillCol), GetBValue(fillCol)));
                Gdiplus::Pen pn(Gdiplus::Color(oa, GetRValue(baseBorderCol), GetGValue(baseBorderCol), GetBValue(baseBorderCol)), 1.0f);
                g.FillPath(&br, &gp);
                g.DrawPath(&pn, &gp);
            } else {
                HBRUSH btnBrush = CreateSolidBrush(fillCol);
                HPEN btnPen = CreatePen(PS_SOLID, 1, borderCol);
                HGDIOBJ ob = SelectObject(pDIS->hDC, btnBrush);
                HGDIOBJ op = SelectObject(pDIS->hDC, btnPen);
                RoundRect(pDIS->hDC, pDIS->rcItem.left, pDIS->rcItem.top, pDIS->rcItem.right, pDIS->rcItem.bottom, 6, 6);
                SelectObject(pDIS->hDC, ob);
                SelectObject(pDIS->hDC, op);
                DeleteGdiObjects(btnBrush, btnPen);
            }

            SetBkMode(pDIS->hDC, TRANSPARENT);
            SetTextColor(pDIS->hDC, pressed ? RGB(255, 255, 255) : COLOR_TEXT);
            SelectObject(pDIS->hDC, isClassicBtn ? g_hFontClassic : ((pDIS->CtlID != 1001) ? g_hFontSmall : g_hFont));

            char btnText[64] = "";
            GetWindowTextA(pDIS->hwndItem, btnText, sizeof(btnText));
            const char* label = btnText;
            switch (pDIS->CtlID) {
                case 1001: label = "Area Reset"; break;
                case 1003: label = "Screen"; break;
                case 1008: label = "Area"; break;
                case 1010: case 1017: label = "Save"; break;
                case 1011: case 1018: label = "Del"; break;
                case 1014: label = "+ Image"; break;
                case 1015: label = "X"; break;
                case 1016: label = "Pick"; break;
                case 1043: label = "Help"; break;
                case 1074: label = "Plugin Manager"; break;
                case 1019: case 1022: case 1026: case 1029: case 1034: case 1054: case 1069: label = "-"; break;
                case 1021: case 1024: case 1028: case 1031: case 1036: case 1056: case 1071: label = "+"; break;
                default: break;
            }
            DrawTextA(pDIS->hDC, label, -1, &pDIS->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return TRUE;
        }

        // Owner-drawn checkboxes
        if (pDIS->CtlID == 1002 || pDIS->CtlID == 1004 || pDIS->CtlID == 1005 || pDIS->CtlID == 1006 || pDIS->CtlID == 1007 || pDIS->CtlID == 1009 || pDIS->CtlID == 1025 || pDIS->CtlID == 1032 || pDIS->CtlID == 1033 || pDIS->CtlID == 1053 || pDIS->CtlID == 1057 || pDIS->CtlID == 1058 || pDIS->CtlID == 1064 || pDIS->CtlID == 1073 || pDIS->CtlID == 1075 || pDIS->CtlID == 1076 || pDIS->CtlID == 1077) {
            bool isChecked = false;
            const char* label = "";
            switch (pDIS->CtlID) {
                case 1002: isChecked = g_lockRatio; label = "Ratio:"; break;
                case 1004: isChecked = g_lockDrag; label = "Lock"; break;
                case 1005: isChecked = g_clipArea; label = "Clip"; break;
                case 1006: isChecked = g_penClick.load(std::memory_order_relaxed); label = "Pen"; break;
                case 1007: isChecked = g_debugMode; label = "Debug Mode"; break;
                case 1009: isChecked = g_antialiasing; label = "Soft Edges"; break;
                case 1025: isChecked = g_extrapolation; label = "Extrapolate"; break;
                case 1032: isChecked = g_copyBgImage; label = "Copy to App"; break;
                case 1033: isChecked = g_deleteOldBgImage; label = "Delete Old"; break;
                case 1053: isChecked = g_uiOutline; label = "Outline Only"; break;
                case 1057: isChecked = g_transformConfig.unlock_limits; label = "Unlock Limits"; break;
                case 1058: isChecked = (g_uiOutlineOpacity != 0); label = "Outline Opacity"; break;
                case 1064: isChecked = (g_uiAreaOpacity != 0); label = "Area Opacity"; break;
                case 1073: isChecked = g_startWithWindows; label = "Start Win"; break;
                case 1075: isChecked = g_pluginsBypass; label = "Bypass"; break;
                case 1076: isChecked = g_showAreaText; label = "Area Text"; break;
                case 1077: isChecked = g_showAreaArrows; label = "Area Arrows"; break;
                default: break;
            }

            int boxSize = (std::max)(14, static_cast<int>(std::round(14.0 * g_uiScale)));
            int boxY = (pDIS->rcItem.bottom - pDIS->rcItem.top - boxSize) / 2;
            RECT boxRc = { 0, boxY, boxSize, boxY + boxSize };

            // all bases: square with 1px walls + inner accent square when checked
            HBRUSH boxBg = CreateSolidBrush(COLOR_EDIT_BG);
            HPEN boxPen = CreatePen(PS_SOLID, 1, isChecked ? g_colorAccent : COLOR_BORDER);
            HGDIOBJ ob = SelectObject(pDIS->hDC, boxBg);
            HGDIOBJ op = SelectObject(pDIS->hDC, boxPen);
            RECT walls[4] = {
                { boxRc.left, boxRc.top, boxRc.right, boxRc.top + 1 },
                { boxRc.left, boxRc.bottom - 1, boxRc.right, boxRc.bottom },
                { boxRc.left, boxRc.top, boxRc.left + 1, boxRc.bottom },
                { boxRc.right - 1, boxRc.top, boxRc.right, boxRc.bottom }
            };
            HBRUSH wallBrush = CreateSolidBrush(isChecked ? g_colorAccent : COLOR_BORDER);
            for (auto& wl : walls) FillRect(pDIS->hDC, &wl, wallBrush);
            DeleteObject(wallBrush);

            if (isChecked) {
                int inset = 3;
                RECT inner = { boxRc.left + inset, boxRc.top + inset,
                               boxRc.right - inset, boxRc.bottom - inset };
                HBRUSH innerBrush = CreateSolidBrush(g_colorAccent);
                FillRect(pDIS->hDC, &inner, innerBrush);
                DeleteObject(innerBrush);
            }

            SelectObject(pDIS->hDC, ob);
            SelectObject(pDIS->hDC, op);
            DeleteGdiObjects(boxBg, boxPen);

            SetBkMode(pDIS->hDC, TRANSPARENT);
            RECT txtRc = pDIS->rcItem;
            txtRc.left += boxSize + (std::max)(4, static_cast<int>(std::round(5.0 * g_uiScale)));

            COLORREF chkTextCol = COLOR_TEXT;
            if (s_pBgBitmap) {
                POINT pt = { 0, 0 };
                MapWindowPoints(pDIS->hwndItem, hwnd, &pt, 1);
                int tw = txtRc.right - txtRc.left;
                int th = txtRc.bottom - txtRc.top;
                double lum = GetBackingLuminance(pt.x + txtRc.left, pt.y, tw, th);
                bool isDarkBg = (lum <= 135.0);
                chkTextCol = isDarkBg ? RGB(245, 245, 250) : RGB(15, 15, 20);
                COLORREF shadowCol = isDarkBg ? RGB(0, 0, 0) : RGB(255, 255, 255);

                RECT shadowRc = txtRc;
                OffsetRect(&shadowRc, 1, 1);
                SetTextColor(pDIS->hDC, shadowCol);
                SelectObject(pDIS->hDC, g_hFont);
                DrawTextA(pDIS->hDC, label, -1, &shadowRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }

            SetTextColor(pDIS->hDC, chkTextCol);
            SelectObject(pDIS->hDC, g_hFont);
            DrawTextA(pDIS->hDC, label, -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            return TRUE;
        }
    }
    if (msg == WM_ERASEBKGND) {
        return 1;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        if (g_backingDirty || !s_hBackingDC) {
            RenderBackingBuffer(hwnd);
        }

        if (s_hBackingDC) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;

            if (!s_hMemDC) {
                s_hMemDC = CreateCompatibleDC(hdc);
            }
            if (!s_hMemBm || s_memW != w || s_memH != h) {
                if (s_hMemBm) {
                    SelectObject(s_hMemDC, s_hMemOldBm);
                    DeleteObject(s_hMemBm);
                }
                s_hMemBm = CreateCompatibleBitmap(hdc, w, h);
                s_memW = w;
                s_memH = h;
                s_hMemOldBm = reinterpret_cast<HBITMAP>(SelectObject(s_hMemDC, s_hMemBm));
            }

            BitBlt(s_hMemDC, 0, 0, w, h, s_hBackingDC, 0, 0, SRCCOPY);
            DrawPreview(s_hMemDC);

            int pw = ps.rcPaint.right - ps.rcPaint.left;
            int ph = ps.rcPaint.bottom - ps.rcPaint.top;
            if (pw > 0 && ph > 0) {
                BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, pw, ph,
                       s_hMemDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
            } else {
                BitBlt(hdc, 0, 0, w, h, s_hMemDC, 0, 0, SRCCOPY);
            }
        }

        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_TIMER && wParam == THEME_ANIM_TIMER_ID) {
        UINT el = GetTickCount() - s_themeAnimStart;
        double p = (std::min)(1.0, static_cast<double>(el) / THEME_ANIM_MS);
        p = 1.0 - (1.0 - p) * (1.0 - p) * (1.0 - p); // ease-out cubic
        COLORREF* cur = reinterpret_cast<COLORREF*>(&g_theme);
        const COLORREF* from = reinterpret_cast<const COLORREF*>(&s_themeFrom);
        const COLORREF* to = reinterpret_cast<const COLORREF*>(&s_themeTo);
        constexpr size_t tokCount = sizeof(ThemeTokens) / sizeof(COLORREF);
        for (size_t i = 0; i < tokCount; ++i) cur[i] = LerpColorref(from[i], to[i], p);
        // Keep solid GDI brushes in sync with the interpolated tokens
        DeleteGdiObjects(
            g_hBrushBg, g_hBrushCard, g_hBrushEdit, g_hPenCardBorder, g_hPenEditBorder,
            g_hBrushAccent, g_hBrushAccentSubtle, g_hPenAccent, g_hBrushText,
            g_hPenAccentThin, g_hBrushPreviewBezel, g_hBrushPreviewActive
        );
        g_hBrushBg = CreateSolidBrush(g_theme.bg);
        g_hBrushCard = CreateSolidBrush(g_theme.cardBg);
        g_hBrushEdit = CreateSolidBrush(g_theme.editBg);
        g_hPenCardBorder = CreatePen(PS_SOLID, 1, g_theme.cardBorder);
        g_hPenEditBorder = CreatePen(PS_SOLID, 1, g_theme.border);
        g_hBrushAccent = CreateSolidBrush(g_colorAccent);
        g_hBrushAccentSubtle = CreateSolidBrush(g_colorAccentSubtle);
        g_hPenAccent = CreatePen(PS_SOLID, 2, g_colorAccent);
        g_hBrushText = CreateSolidBrush(g_theme.text);
        g_hPenAccentThin = CreatePen(PS_SOLID, 1, g_colorAccent);
        g_hBrushPreviewBezel = CreateSolidBrush(g_theme.previewBezel);
        g_hBrushPreviewActive = CreateSolidBrush(g_theme.previewActive);
        g_backingDirty = true;
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
        if (p >= 1.0) {
            // Animation done: exact target colors, timer killed - zero overhead
            KillTimer(hwnd, THEME_ANIM_TIMER_ID);
            s_themeAnim = false;
            g_theme = s_themeTo;
            g_backingDirty = true;
            RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
        }
        return 0;
    }
    if (msg == WM_DWMCOLORIZATIONCOLORCHANGED || msg == WM_SETTINGCHANGE) {
        UpdateSystemAccentPalette();
        RefreshPaletteCombo();
        g_backingDirty = true;
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | RDW_UPDATENOW);
        return 0;
    }
    if (msg == WM_POWERBROADCAST) {
        if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
            LogMessage("WM_POWERBROADCAST: Resume detected - Forcing tablet re-handshake");
            extern std::atomic<bool> g_removalPending;
            g_removalPending.store(true, std::memory_order_release);
            if (g_hDeviceChangeEvent) {
                SetEvent(g_hDeviceChangeEvent);
            }
        }
        return TRUE;
    }
    if (msg == WM_CLOSE || msg == WM_DESTROY) {
        ShutdownDriver();
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Plugin Manager popup (Extrapolate / Anti-Noise / Motion Filter / Reconstructor / Temporal Resampler)
// ---------------------------------------------------------------------------
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

static HWND g_hPluginWnd = NULL;
static HWND g_plList = NULL;
static HWND g_plEnableChk = NULL;
static HWND g_plMaxFreqChk = NULL;
static HWND g_plLogStatsChk = NULL;
static const int PL_DESC_AREA_H = 60;
static int g_plDescScroll = 0;
static int g_plDescFullH = 0;
static HWND g_plRowLbl[5] = {}, g_plRowDec[5] = {}, g_plRowVal[5] = {}, g_plRowInc[5] = {};
static int g_plSelected = 0;
static bool g_plCreated = false;
static WNDPROC g_origPluginValProc = nullptr;
static WNDPROC g_origPluginBtnProc = nullptr;

static void UpdatePluginManagerTheme() {
    if (!g_hPluginWnd) return;
    const BOOL dark = g_isLightTheme ? FALSE : TRUE;
    const COLORREF caption = g_isLightTheme ? RGB(245, 245, 245) : RGB(32, 32, 36);
    DwmSetWindowAttribute(g_hPluginWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    DwmSetWindowAttribute(g_hPluginWnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    RedrawWindow(g_hPluginWnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// control IDs inside the popup
enum {
    PL_LIST = 2000,
    PL_ENABLE_CHK = 2001,
    PL_MAXFREQ_CHK = 2002,
    PL_LOGSTATS_CHK = 2003,
    PL_ROW_BASE = 2100  // row i: dec = 2100 + i*3, val = +1, inc = +2
};

static double ClampD(double v, double lo, double hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static const char* PluginName(int idx) {
    switch (idx) {
        case 0: return "Extrapolate";
        case 1: return "Anti-Noise";
        case 2: return "Motion Filter";
        case 3: return "Reconstructor";
        case 4: return "Temporal Resampler";
    }
    return "";
}

static const char* PluginDesc(int idx) {
    switch (idx) {
        case 0: return "Adaptive kinematic extrapolation. Predicts the cursor position between tablet reports using measured velocity. Useful on low report-rate tablets; adds a small amount of latency.";
        case 1: return "Anti-Noise (One-Euro style smoothing). Removes sensor jitter at low speeds without adding lag at high speeds. 0% = Off.";
        case 2: return "Adaptive motion filter. Smooths cursor movement based on speed with a configurable cutoff and velocity range. 0% = Off.";
        case 3: return "Reconstructor by X9VoiD - mathematically perfect anti-hardware-smoothing. Reverses the tablet's exponential moving average to restore the original input. Start at 0.5 and increase if the cursor overshoots on sudden stops.";
        case 4: return "Temporal Resampler by shmkle - improves cursor clarity on high refresh rate monitors with minimal latency. Prediction Ratio projects the cursor forward between reports, Follow Radius clamps the lead, Smoothing Latency adds a hawku-style EMA, Reverse EMA removes hardware smoothing, and Frequency sets the target output rate in Hz.";
    }
    return "";
}

static int PluginRowCount(int idx) {
    return (idx == 4) ? 5 : 1;
}

static const char* PluginParamName(int idx, int row) {
    switch (idx) {
        case 0: return "Lead:";
        case 1: case 2: return "Strength:";
        case 3: return "EMA Weight:";
        case 4:
            if (row == 0) return "Prediction Ratio:";
            if (row == 1) return "Follow Radius:";
            if (row == 2) return "Smoothing Latency:";
            if (row == 3) return "Reverse EMA:";
            return "Frequency:";
    }
    return "";
}

static bool PluginIsEnabled(int idx) {
    switch (idx) {
        case 0: return g_extrapolation && g_extrapolationMm > 0.0;
        case 1: return g_filterPercent > 0;
        case 2: return g_motionFilterPercent > 0;
        case 3: return g_reconEnabled;
        case 4: return g_resamplerEnabled;
    }
    return false;
}

static void PluginSetEnabled(int idx, bool on) {
    switch (idx) {
        case 0:
            g_extrapolation = on;
            if (on && g_extrapolationMm <= 0.0) g_extrapolationMm = 1.5;
            if (!on) g_extrapolationMm = 0.0;
            g_transformConfig.extrapolation = g_extrapolation;
            g_transformConfig.extrapolation_mm = g_extrapolationMm;
            UpdateExtrapolateDisplay();
            break;
        case 1:
            if (on) {
                if (g_filterPercent <= 0) g_filterPercent = 20;
            } else {
                g_filterPercent = 0;
            }
            g_transformConfig.filter_percent = g_filterPercent;
            UpdateAntiNoiseDisplay();
            break;
        case 2:
            if (on) {
                if (g_motionFilterPercent <= 0) g_motionFilterPercent = 20;
            } else {
                g_motionFilterPercent = 0;
            }
            g_transformConfig.motion_filter_percent = g_motionFilterPercent;
            UpdateMotionFilterDisplay();
            break;
        case 3: g_reconEnabled = on; break;
        case 4: g_resamplerEnabled = on; break;
    }
    // Persist and let the file-reload path feed the pipeline (cfgStore).
    SaveConfig();
}

static void PluginGetParam(int idx, int row, char* buf, size_t cap) {
    switch (idx) {
        case 0: snprintf(buf, cap, "%.1f mm", g_extrapolationMm); break;
        case 1: snprintf(buf, cap, "%d%%", g_filterPercent); break;
        case 2: snprintf(buf, cap, "%d%%", g_motionFilterPercent); break;
        case 3: snprintf(buf, cap, "%.2f", g_reconEmaWeight); break;
        case 4:
            if (row == 0) snprintf(buf, cap, "%.2f", g_resamplerPredRatio);
            else if (row == 1) snprintf(buf, cap, "%.1f mm", g_resamplerFollowRadius);
            else if (row == 2) snprintf(buf, cap, "%.0f ms", g_resamplerLatencyMs);
            else if (row == 3) snprintf(buf, cap, "%.2f", g_resamplerReverseEma);
            else snprintf(buf, cap, "%.0f Hz", g_resamplerFrequency);
            break;
    }
}

static void PluginStep(int idx, int row, bool increment) {
    const int dir = increment ? 1 : -1;
    switch (idx) {
        case 0:
            g_extrapolationMm = ClampD(g_extrapolationMm + dir * (g_transformConfig.unlock_limits ? 1.0 : 0.5), 0.0, g_transformConfig.unlock_limits ? 50.0 : 15.0);
            g_extrapolation = g_extrapolationMm > 0.0;
            g_transformConfig.extrapolation = g_extrapolation;
            g_transformConfig.extrapolation_mm = g_extrapolationMm;
            break;
        case 1:
            g_filterPercent = static_cast<int>(ClampD(g_filterPercent + dir * 5, 0, g_transformConfig.unlock_limits ? 500 : 100));
            g_transformConfig.filter_percent = g_filterPercent;
            break;
        case 2:
            g_motionFilterPercent = static_cast<int>(ClampD(g_motionFilterPercent + dir * 5, 0, g_transformConfig.unlock_limits ? 500 : 100));
            g_transformConfig.motion_filter_percent = g_motionFilterPercent;
            break;
        case 3:
            g_reconEmaWeight = ClampD(g_reconEmaWeight + dir * 0.05, 0.05, 1.0);
            break;
        case 4:
            if (row == 0) g_resamplerPredRatio = ClampD(g_resamplerPredRatio + dir * 0.05, 0.0, 1.0);
            else if (row == 1) g_resamplerFollowRadius = ClampD(g_resamplerFollowRadius + dir * 0.5, 0.0, 50.0);
            else if (row == 2) g_resamplerLatencyMs = ClampD(g_resamplerLatencyMs + dir * 1.0, 0.0, 100.0);
            else if (row == 3) g_resamplerReverseEma = ClampD(g_resamplerReverseEma + dir * 0.05, 0.05, 1.0);
            else g_resamplerFrequency = ClampD(g_resamplerFrequency + dir * 50.0, 1.0, 1000000.0);
            break;
    }
    // Persist and let the file-reload path feed the pipeline (cfgStore).
    SaveConfig();
}

static void PluginShowSettings() {
    const int idx = g_plSelected;
    // Measure description height for the scrollable text area (fixed width 405 - 16 padding).
    HDC hdc = GetDC(g_hPluginWnd);
    HFONT oldFont = (HFONT)SelectObject(hdc, g_hFont);
    RECT calc = { 0, 0, 389, 0 };
    DrawTextA(hdc, PluginDesc(idx), -1, &calc, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(hdc, oldFont);
    ReleaseDC(g_hPluginWnd, hdc);
    g_plDescFullH = (calc.bottom - calc.top);
    g_plDescScroll = 0;
    SendMessageA(g_plEnableChk, BM_SETCHECK, PluginIsEnabled(idx) ? BST_CHECKED : BST_UNCHECKED, 0);
    const int rows = PluginRowCount(idx);
    for (int i = 0; i < 5; i++) {
        const bool show = i < rows;
        if (g_plRowLbl[i]) ShowWindow(g_plRowLbl[i], show ? SW_SHOW : SW_HIDE);
        if (g_plRowDec[i]) ShowWindow(g_plRowDec[i], show ? SW_SHOW : SW_HIDE);
        if (g_plRowVal[i]) ShowWindow(g_plRowVal[i], show ? SW_SHOW : SW_HIDE);
        if (g_plRowInc[i]) ShowWindow(g_plRowInc[i], show ? SW_SHOW : SW_HIDE);
        if (show) {
            SetWindowTextA(g_plRowLbl[i], PluginParamName(idx, i));
            char buf[32];
            PluginGetParam(idx, i, buf, sizeof(buf));
            SetWindowTextA(g_plRowVal[i], buf);
        }
    }
    const bool mf = (idx == 4);
    if (g_plMaxFreqChk) {
        ShowWindow(g_plMaxFreqChk, mf ? SW_SHOW : SW_HIDE);
        if (mf) SendMessageA(g_plMaxFreqChk, BM_SETCHECK, g_resamplerMaxFreq ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (g_plLogStatsChk) {
        ShowWindow(g_plLogStatsChk, mf ? SW_SHOW : SW_HIDE);
        if (mf) SendMessageA(g_plLogStatsChk, BM_SETCHECK, g_resamplerLogStats ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    // Repaint the parent-drawn description so it follows the selected plugin.
    InvalidateRect(g_hPluginWnd, NULL, TRUE);
}

static void DrawPluginPush(const DRAWITEMSTRUCT* pDIS, const char* label) {
    HDC hdc = pDIS->hDC;
    FillRect(hdc, &pDIS->rcItem, g_hBrushBg);
    const bool pressed = (pDIS->itemState & ODS_SELECTED) != 0;
    RECT rc = pDIS->rcItem;
    InflateRect(&rc, -1, -1);
    HBRUSH bg = CreateSolidBrush(pressed ? g_colorAccent : COLOR_EDIT_BG);
    HPEN pen = CreatePen(PS_SOLID, 1, pressed ? g_colorAccent : COLOR_BORDER);
    HGDIOBJ ob = SelectObject(hdc, bg);
    HGDIOBJ op = SelectObject(hdc, pen);
    if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
        Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    } else {
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
    }
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(bg);
    DeleteObject(pen);
    SetTextColor(hdc, pressed ? RGB(255, 255, 255) : (g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225)));
    SetBkMode(hdc, TRANSPARENT);
    RECT textRc = pDIS->rcItem;
    DrawTextA(hdc, label, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void DrawPluginCheckbox(const DRAWITEMSTRUCT* pDIS, bool checked, const char* label) {
    HDC hdc = pDIS->hDC;
    FillRect(hdc, &pDIS->rcItem, g_hBrushBg);
    const int box = 14;
    const int boxY = pDIS->rcItem.top + ((pDIS->rcItem.bottom - pDIS->rcItem.top) - box) / 2;
    RECT boxRc = { pDIS->rcItem.left, boxY, pDIS->rcItem.left + box, boxY + box };
    HBRUSH boxBg = CreateSolidBrush(COLOR_EDIT_BG);
    HPEN boxPen = CreatePen(PS_SOLID, 1, checked ? g_colorAccent : COLOR_BORDER);
    HGDIOBJ ob = SelectObject(hdc, boxBg);
    HGDIOBJ op = SelectObject(hdc, boxPen);
    // same style as the main checkboxes: 1px walls + inner accent square
    RECT walls[4] = {
        { boxRc.left, boxRc.top, boxRc.right, boxRc.top + 1 },
        { boxRc.left, boxRc.bottom - 1, boxRc.right, boxRc.bottom },
        { boxRc.left, boxRc.top, boxRc.left + 1, boxRc.bottom },
        { boxRc.right - 1, boxRc.top, boxRc.right, boxRc.bottom }
    };
    HBRUSH wallBrush = CreateSolidBrush(checked ? g_colorAccent : COLOR_BORDER);
    for (auto& wl : walls) FillRect(hdc, &wl, wallBrush);
    DeleteObject(wallBrush);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(boxBg);
    DeleteObject(boxPen);
    if (checked) {
        int inset = 3;
        RECT inner = { boxRc.left + inset, boxRc.top + inset,
                       boxRc.right - inset, boxRc.bottom - inset };
        HBRUSH innerBrush = CreateSolidBrush(g_colorAccent);
        FillRect(hdc, &inner, innerBrush);
        DeleteObject(innerBrush);
    }
    RECT textRc = pDIS->rcItem;
    textRc.left = boxRc.right + 8;
    SetTextColor(hdc, g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225));
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, label, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static double PluginGetParamValue(int idx, int row) {
    switch (idx) {
        case 0: return g_extrapolationMm;
        case 1: return g_filterPercent;
        case 2: return g_motionFilterPercent;
        case 3: return g_reconEmaWeight;
        case 4:
            if (row == 0) return g_resamplerPredRatio;
            if (row == 1) return g_resamplerFollowRadius;
            if (row == 2) return g_resamplerLatencyMs;
            if (row == 3) return g_resamplerReverseEma;
            return g_resamplerFrequency;
    }
    return 0.0;
}

static double PluginStepAmount(int idx, int row) {
    switch (idx) {
        case 0: return 0.5;
        case 1: case 2: return 5.0;
        case 3: return 0.05;
        case 4:
            if (row == 0) return 0.05;
            if (row == 1) return 0.5;
            if (row == 2) return 1.0;
            if (row == 3) return 0.05;
            return 50.0;
    }
    return 1.0;
}

static void PluginSetParamValue(int idx, int row, double v) {
    switch (idx) {
        case 0:
            g_extrapolationMm = ClampD(v, 0.0, g_transformConfig.unlock_limits ? 50.0 : 15.0);
            g_extrapolation = g_extrapolationMm > 0.0;
            break;
        case 1:
            g_filterPercent = static_cast<int>(ClampD(v, 0, g_transformConfig.unlock_limits ? 500 : 100));
            break;
        case 2:
            g_motionFilterPercent = static_cast<int>(ClampD(v, 0, g_transformConfig.unlock_limits ? 500 : 100));
            break;
        case 3:
            g_reconEmaWeight = ClampD(v, 0.05, 1.0);
            break;
        case 4:
            if (row == 0) g_resamplerPredRatio = ClampD(v, 0.0, 1.0);
            else if (row == 1) g_resamplerFollowRadius = ClampD(v, 0.0, 50.0);
            else if (row == 2) g_resamplerLatencyMs = ClampD(v, 0.0, 100.0);
            else if (row == 3) g_resamplerReverseEma = ClampD(v, 0.05, 1.0);
            else g_resamplerFrequency = ClampD(v, 1.0, 1000000.0);
            break;
    }
}

static LRESULT CALLBACK PluginValDragProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    static double startVal = 0.0;
    static int startX = 0;
    static int row = 0;
    switch (msg) {
        case WM_LBUTTONDOWN: {
            row = static_cast<int>(GetWindowLongPtrA(h, GWLP_USERDATA));
            startX = static_cast<int>(static_cast<short>(LOWORD(lParam)));
            startVal = PluginGetParamValue(g_plSelected, row);
            SetCapture(h);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (GetCapture() == h) {
                const int dx = static_cast<int>(static_cast<short>(LOWORD(lParam))) - startX;
                const double step = PluginStepAmount(g_plSelected, row) / 4.0;
                PluginSetParamValue(g_plSelected, row, startVal + dx * step);
                char buf[32];
                PluginGetParam(g_plSelected, row, buf, sizeof(buf));
                SetWindowTextA(h, buf);
                InvalidateRect(h, NULL, TRUE);
            }
            break;
        }
        case WM_RBUTTONUP: {
            // Right-click: type an exact value, like the main window prompt fields.
            const int prow = static_cast<int>(GetWindowLongPtrA(h, GWLP_USERDATA));
            char cur[32];
            PluginGetParam(g_plSelected, prow, cur, sizeof(cur));
            char title[96];
            snprintf(title, sizeof(title), "%s - %s", PluginName(g_plSelected), PluginParamName(g_plSelected, prow));
            const std::string res = ShowPromptDialog(h, title, "Value:", cur);
            if (!res.empty()) {
                PluginSetParamValue(g_plSelected, prow, std::atof(res.c_str()));
                char buf[32];
                PluginGetParam(g_plSelected, prow, buf, sizeof(buf));
                SetWindowTextA(h, buf);
                InvalidateRect(h, NULL, TRUE);
                if (g_plSelected == 0) UpdateExtrapolateDisplay();
                SaveConfig();
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (GetCapture() == h) {
                ReleaseCapture();
                SaveConfig();
            }
            break;
        }
    }
    return CallWindowProcA(g_origPluginValProc, h, msg, wParam, lParam);
}

// Click-on-press for popup buttons: fire WM_COMMAND on press, swallow release,
// so rapid clicking never produces double-activation.
static LRESULT CALLBACK PluginBtnProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN: {
            const int id = GetDlgCtrlID(h);
            SendMessageA(GetParent(h), WM_COMMAND, MAKEWPARAM(id, 0), reinterpret_cast<LPARAM>(h));
            return 0;
        }
        case WM_LBUTTONUP:
            return 0;
    }
    return CallWindowProcA(g_origPluginBtnProc, h, msg, wParam, lParam);
}

static LRESULT CALLBACK PluginWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == PL_LIST && HIWORD(wParam) == LBN_SELCHANGE) {
                const int sel = static_cast<int>(SendMessageA(g_plList, LB_GETCURSEL, 0, 0));
                if (sel >= 0) {
                    g_plSelected = sel;
                    PluginShowSettings();
                }
                return 0;
            }
            if (id == PL_ENABLE_CHK) {
                PluginSetEnabled(g_plSelected, !PluginIsEnabled(g_plSelected));
                InvalidateRect(g_plEnableChk, NULL, TRUE);
                SaveConfig();
                return 0;
            }
            if (id == PL_MAXFREQ_CHK) {
                g_resamplerMaxFreq = !g_resamplerMaxFreq;
                InvalidateRect(g_plMaxFreqChk, NULL, TRUE);
                SaveConfig();
                return 0;
            }
            if (id == PL_LOGSTATS_CHK) {
                g_resamplerLogStats = !g_resamplerLogStats;
                InvalidateRect(g_plLogStatsChk, NULL, TRUE);
                SaveConfig();
                return 0;
            }
            if (id >= PL_ROW_BASE && id < PL_ROW_BASE + 15) {
                const int rel = id - PL_ROW_BASE;
                const int row = rel / 3;
                const bool inc = (rel % 3) == 2;
                PluginStep(g_plSelected, row, inc);
                char buf[32];
                PluginGetParam(g_plSelected, row, buf, sizeof(buf));
                SetWindowTextA(g_plRowVal[row], buf);
                SaveConfig();
                return 0;
            }
            break;
        }
        case WM_MEASUREITEM: {
            MEASUREITEMSTRUCT* mi = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mi && mi->CtlID == PL_LIST) {
                mi->itemHeight = 26;
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* pDIS = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (!pDIS) break;
            if (pDIS->CtlID == PL_LIST) {
                const bool sel = (pDIS->itemState & ODS_SELECTED) != 0;
                FillRect(pDIS->hDC, &pDIS->rcItem, g_hBrushBg);
                RECT rc = pDIS->rcItem;
                InflateRect(&rc, -3, -3);
                HBRUSH bg = CreateSolidBrush(sel ? g_colorAccent : COLOR_EDIT_BG);
                HPEN pen = CreatePen(PS_SOLID, 1, sel ? g_colorAccent : COLOR_BORDER);
                HGDIOBJ ob = SelectObject(pDIS->hDC, bg);
                HGDIOBJ op = SelectObject(pDIS->hDC, pen);
                if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
                    Rectangle(pDIS->hDC, rc.left, rc.top, rc.right, rc.bottom);
                } else {
                    RoundRect(pDIS->hDC, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
                }
                SelectObject(pDIS->hDC, ob);
                SelectObject(pDIS->hDC, op);
                DeleteObject(bg);
                DeleteObject(pen);
                char label[64];
                SendMessageA(g_plList, LB_GETTEXT, pDIS->itemID, reinterpret_cast<LPARAM>(label));
                SetTextColor(pDIS->hDC, sel ? RGB(255, 255, 255) : (g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225)));
                SetBkMode(pDIS->hDC, TRANSPARENT);
                RECT textRc = pDIS->rcItem;
                textRc.left += 14;
                textRc.right -= 6;
                DrawTextA(pDIS->hDC, label, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                return TRUE;
            }
            if (pDIS->CtlID == PL_ENABLE_CHK) {
                const bool checked = (g_plSelected == 0) ? g_extrapolation : (g_plSelected == 1) ? g_filterPercent > 0
                    : (g_plSelected == 2) ? g_motionFilterPercent > 0
                    : (g_plSelected == 3) ? g_reconEnabled : g_resamplerEnabled;
                DrawPluginCheckbox(pDIS, checked, "Enabled");
                return TRUE;
            }
            if (pDIS->CtlID == PL_MAXFREQ_CHK) {
                DrawPluginCheckbox(pDIS, g_resamplerMaxFreq, "Maximize Frequency");
                return TRUE;
            }
            if (pDIS->CtlID == PL_LOGSTATS_CHK) {
                DrawPluginCheckbox(pDIS, g_resamplerLogStats, "Log Stats");
                return TRUE;
            }
            if (pDIS->CtlID >= PL_ROW_BASE && pDIS->CtlID < PL_ROW_BASE + 15) {
                const int rel = pDIS->CtlID - PL_ROW_BASE;
                const int kind = rel % 3;
                char buf[32];
                if (kind == 1) {
                    PluginGetParam(g_plSelected, rel / 3, buf, sizeof(buf));
                } else {
                    strcpy_s(buf, kind == 0 ? "-" : "+");
                }
                DrawPluginPush(pDIS, buf);
                return TRUE;
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            FillRect(hdc, &ps.rcPaint, g_hBrushBg);
            // Description "vessel": fixed area, text scrolls inside it.
            RECT area = { 200, 10, 605, 10 + PL_DESC_AREA_H };
            FillRect(hdc, &area, g_hBrushBg);
            HBRUSH bg = CreateSolidBrush(COLOR_EDIT_BG);
            HPEN pen = CreatePen(PS_SOLID, 1, COLOR_BORDER);
            HGDIOBJ ob = SelectObject(hdc, bg);
            HGDIOBJ op = SelectObject(hdc, pen);
            if (_stricmp(g_themeBase.c_str(), "classic") == 0) {
                Rectangle(hdc, area.left, area.top, area.right, area.bottom);
            } else {
                RoundRect(hdc, area.left, area.top, area.right, area.bottom, 6, 6);
            }
            SelectObject(hdc, ob);
            SelectObject(hdc, op);
            DeleteObject(bg);
            DeleteObject(pen);

            const int savedDC = SaveDC(hdc);
            IntersectClipRect(hdc, area.left + 6, area.top + 6, area.right - 6, area.bottom - 6);
            SetTextColor(hdc, g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225));
            SetBkMode(hdc, TRANSPARENT);
            RECT textRc = { area.left + 8, area.top + 6 - g_plDescScroll, area.right - 8, area.top + 6 - g_plDescScroll + g_plDescFullH };
            SelectObject(hdc, g_hFont);
            DrawTextA(hdc, PluginDesc(g_plSelected), -1, &textRc, DT_LEFT | DT_WORDBREAK);
            RestoreDC(hdc, savedDC);

            // thin scroll indicator when the text overflows
            if (g_plDescFullH > PL_DESC_AREA_H) {
                const int trackH = PL_DESC_AREA_H - 8;
                const int maxScroll = g_plDescFullH - PL_DESC_AREA_H;
                const int thumbH = (std::max)(12, trackH * PL_DESC_AREA_H / g_plDescFullH);
                const int thumbY = area.top + 4 + (trackH - thumbH) * g_plDescScroll / maxScroll;
                RECT thumb = { area.right - 12, thumbY, area.right - 8, thumbY + thumbH };
                HBRUSH tb = CreateSolidBrush(g_colorAccent);
                FillRect(hdc, &thumb, tb);
                DeleteObject(tb);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            const int delta = static_cast<int>(static_cast<short>(HIWORD(wParam)));
            const int maxScroll = (g_plDescFullH > PL_DESC_AREA_H) ? g_plDescFullH - PL_DESC_AREA_H : 0;
            if (maxScroll > 0) {
                g_plDescScroll -= (delta / 120) * 14;
                if (g_plDescScroll < 0) g_plDescScroll = 0;
                if (g_plDescScroll > maxScroll) g_plDescScroll = maxScroll;
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
        case WM_CTLCOLORBTN:
            return reinterpret_cast<LRESULT>(g_hBrushBg);
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225));
            SetBkColor(hdc, g_isLightTheme ? RGB(245, 245, 245) : RGB(32, 32, 36));
            return reinterpret_cast<LRESULT>(g_hBrushBg);
        }
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, g_isLightTheme ? RGB(30, 30, 34) : RGB(220, 220, 225));
            SetBkColor(hdc, g_isLightTheme ? RGB(245, 245, 245) : RGB(32, 32, 36));
            return reinterpret_cast<LRESULT>(g_hBrushBg);
        }
        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void ShowPluginManager(HWND parent) {
    if (!g_plCreated) {
        WNDCLASSEXA wc = { 0 };
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PluginWndProc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = g_hBrushBg;
        wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));
        wc.hIconSm = wc.hIcon;
        wc.lpszClassName = "osuPoint_Plugins";
        RegisterClassExA(&wc);

        RECT rc = { 0, 0, 620, 296 };
        AdjustWindowRect(&rc, WS_CAPTION | WS_SYSMENU, FALSE);
        g_hPluginWnd = CreateWindowA("osuPoint_Plugins", "osu!Point - Plugin Manager",
            WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
            rc.right - rc.left, rc.bottom - rc.top, parent, NULL, wc.hInstance, NULL);

        BOOL dark = TRUE;
        COLORREF caption = g_isLightTheme ? RGB(245, 245, 245) : RGB(32, 32, 36);
        DwmSetWindowAttribute(g_hPluginWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        DwmSetWindowAttribute(g_hPluginWnd, DWMWA_CAPTION_COLOR, &caption, sizeof(caption));

        g_plList = CreateWindowA("LISTBOX", NULL, WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED,
            10, 10, 170, 276, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_LIST), NULL, NULL);
        g_plEnableChk = CreateWindowA("BUTTON", "Enabled", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            200, 72, 120, 20, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_ENABLE_CHK), NULL, NULL);
        for (int i = 0; i < 5; i++) {
            const int y = 100 + i * 28;
            g_plRowLbl[i] = CreateWindowA("STATIC", "", WS_CHILD, 200, y + 3, 150, 18, g_hPluginWnd, NULL, NULL, NULL);
            g_plRowDec[i] = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 356, y, 28, 22, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_ROW_BASE + i * 3), NULL, NULL);
            g_plRowVal[i] = CreateWindowA("BUTTON", "", WS_CHILD | BS_OWNERDRAW, 386, y, 70, 22, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_ROW_BASE + i * 3 + 1), NULL, NULL);
            g_plRowInc[i] = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 458, y, 28, 22, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_ROW_BASE + i * 3 + 2), NULL, NULL);
        }
        g_plMaxFreqChk = CreateWindowA("BUTTON", "Maximize Frequency", WS_CHILD | BS_OWNERDRAW,
            200, 240, 200, 20, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_MAXFREQ_CHK), NULL, NULL);
        g_plLogStatsChk = CreateWindowA("BUTTON", "Log Stats", WS_CHILD | BS_OWNERDRAW,
            200, 266, 200, 20, g_hPluginWnd, (HMENU)(LONG_PTR)(PL_LOGSTATS_CHK), NULL, NULL);

        for (int i = 0; i < 5; i++) {
            SendMessageA(g_plList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(PluginName(i)));
        }
        HWND fontCtrls[] = { g_plList, g_plEnableChk, g_plMaxFreqChk, g_plLogStatsChk };
        for (HWND h : fontCtrls) SendMessageA(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), TRUE);
        for (int i = 0; i < 5; i++) {
            SendMessageA(g_plRowLbl[i], WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontSmall ? g_hFontSmall : g_hFont), TRUE);
            SendMessageA(g_plRowDec[i], WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontSmall ? g_hFontSmall : g_hFont), TRUE);
            SendMessageA(g_plRowVal[i], WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontSmall ? g_hFontSmall : g_hFont), TRUE);
            SendMessageA(g_plRowInc[i], WM_SETFONT, reinterpret_cast<WPARAM>(g_hFontSmall ? g_hFontSmall : g_hFont), TRUE);
        }

        // Subclass value buttons: drag horizontally to adjust, like the main window
        for (int i = 0; i < 5; i++) {
            SetWindowLongPtrA(g_plRowVal[i], GWLP_USERDATA, static_cast<LONG_PTR>(i));
            if (!g_origPluginValProc) {
                g_origPluginValProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(g_plRowVal[i], GWLP_WNDPROC));
            }
            SetWindowLongPtrA(g_plRowVal[i], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(PluginValDragProc));
        }
        // Click-on-press for steppers and checkboxes (no release-time double fire)
        {
            HWND clickBtns[13] = {
                g_plRowDec[0], g_plRowInc[0], g_plRowDec[1], g_plRowInc[1],
                g_plRowDec[2], g_plRowInc[2], g_plRowDec[3], g_plRowInc[3],
                g_plRowDec[4], g_plRowInc[4],
                g_plEnableChk, g_plMaxFreqChk, g_plLogStatsChk
            };
            for (HWND b : clickBtns) {
                if (!b) continue;
                if (!g_origPluginBtnProc) {
                    g_origPluginBtnProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(b, GWLP_WNDPROC));
                }
                SetWindowLongPtrA(b, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(PluginBtnProc));
            }
        }

        g_plCreated = true;
    }

    SendMessageA(g_plList, LB_SETCURSEL, g_plSelected, 0);
    PluginShowSettings();
    ShowWindow(g_hPluginWnd, SW_SHOW);
    SetForegroundWindow(g_hPluginWnd);
}

bool InitUI(HINSTANCE hInst, int nCmdShow) {
    Gdiplus::GdiplusStartupInput gdiStartup;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &gdiStartup, NULL);

    UpdateSystemAccentPalette();

    UpdateAppFonts(96);

    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = g_hBrushBg;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(1));
    wc.lpszClassName = "osuPoint_Driver";
    RegisterClassA(&wc);

    // WS_CLIPCHILDREN is required: without it the parent's WM_PAINT blit
    // covers child windows that are not invalidated (parent-only repaints).
    DWORD winStyle = (WS_OVERLAPPEDWINDOW ^ (WS_THICKFRAME | WS_MAXIMIZEBOX)) | WS_CLIPCHILDREN;
    RECT winRc = { 0, 0, BASE_WIDTH, BASE_HEIGHT };
    AdjustWindowRect(&winRc, winStyle, FALSE);
    int winWidth = winRc.right - winRc.left;
    int winHeight = winRc.bottom - winRc.top;

    // WS_EX_COMPOSITED: parent and all children paint into one offscreen
    // buffer and hit the screen as a single frame - no staggered per-control
    // repaints during theme animation or rapid field updates.
    g_hwnd = CreateWindowExA(WS_EX_COMPOSITED, "osuPoint_Driver", "osu!Point",
        winStyle, CW_USEDEFAULT, CW_USEDEFAULT, winWidth, winHeight,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return false;

    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    DEV_BROADCAST_DEVICEINTERFACE_A devFilter{};
    devFilter.dbcc_size = sizeof(devFilter);
    devFilter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
    devFilter.dbcc_classguid = hidGuid;
    g_hDevNotify = RegisterDeviceNotificationA(g_hwnd, &devFilter, DEVICE_NOTIFY_WINDOW_HANDLE);

    BOOL useDarkMode = !g_isLightTheme;
    if (FAILED(DwmSetWindowAttribute(g_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof(useDarkMode)))) {
        DwmSetWindowAttribute(g_hwnd, 19, &useDarkMode, sizeof(useDarkMode));
    }
    int backdrop = 2; // DWMSBT_MAINWINDOW (Mica)
    DwmSetWindowAttribute(g_hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop, sizeof(backdrop));
    int cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(g_hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerPref, sizeof(cornerPref));

    HICON hIcon = wc.hIcon;
    if (!hIcon) {
        hIcon = CreateAppIcon();
        s_hCustomIcon = hIcon;
    }
    if (hIcon) {
        SendMessage(g_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon));
        SendMessage(g_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon));

        g_nid.cbSize = sizeof(NOTIFYICONDATAA);
        g_nid.hWnd = g_hwnd;
        g_nid.uID = 1;
        g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        g_nid.uCallbackMessage = WM_TRAYICON;
        g_nid.hIcon = hIcon;
        Shell_NotifyIconA(NIM_ADD, &g_nid);
        if (g_needsConflictWarning.exchange(false, std::memory_order_relaxed)) {
            PostMessageA(g_hwnd, WM_USER + 11, 0, 0);
        }
    }

    TransformConfig initialCfg = g_cfgStore.Load();

    int dpi = GetDpiForWindow(g_hwnd);
    if (dpi <= 0) dpi = 96;
    g_uiScale = dpi / 96.0;

    UpdateAppFonts(dpi);

    RECT scaledRc = { 0, 0, static_cast<int>(std::round(BASE_WIDTH * g_uiScale)), static_cast<int>(std::round(BASE_HEIGHT * g_uiScale)) };
    AdjustWindowRectForDpi(&scaledRc, winStyle, dpi);
    SetWindowPos(g_hwnd, NULL, 0, 0, scaledRc.right - scaledRc.left, scaledRc.bottom - scaledRc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    if (!g_bgImagePath.empty()) {
        LoadBackgroundImage(g_bgImagePath);
    }

        // Main Tabs (Area, Settings, Misc)
    btnTabMain = CreateWindowA("BUTTON", "Area", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1050), NULL, NULL);
    btnTabSettings = CreateWindowA("BUTTON", "Settings", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1051), NULL, NULL);
    btnTabMisc = CreateWindowA("BUTTON", "Misc", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1052), NULL, NULL);

    // Settings SubTabs (Tune, Look, Theme)
    btnSubTune = CreateWindowA("BUTTON", "Tune", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1046), NULL, NULL);
    btnSubLook = CreateWindowA("BUTTON", "Look", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1047), NULL, NULL);
    btnSubTheme = CreateWindowA("BUTTON", "Theme", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1048), NULL, NULL);

    // Area tab controls
    lblMon = CreateWindowA("STATIC", "Display:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboMon = CreateWindowA("COMBOBOX", "", WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    g_origCboProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(hCboMon, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc)));

    lblPreset = CreateWindowA("STATIC", "Preset:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboPreset = CreateWindowA("COMBOBOX", "", WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1012), NULL, NULL);
    btnSavePreset = CreateWindowA("BUTTON", "Save", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1010), NULL, NULL);
    btnDelPreset = CreateWindowA("BUTTON", "Del", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1011), NULL, NULL);
    SetWindowLongPtrA(hCboPreset, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc));

    for (size_t i = 0; i < g_monitors.size(); ++i) {
        char mDesc[64];
        int mw = g_monitors[i].rc.right - g_monitors[i].rc.left;
        int mh = g_monitors[i].rc.bottom - g_monitors[i].rc.top;
        snprintf(mDesc, sizeof(mDesc), "#%d (%dx%d)%s", static_cast<int>(i + 1), mw, mh, g_monitors[i].isPrimary ? " *" : "");
        SendMessageA(hCboMon, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(mDesc));
    }
    SendMessageA(hCboMon, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Entire Desktop"));

    if (g_target_monitor_idx >= 0 && g_target_monitor_idx < static_cast<int>(g_monitors.size())) {
        SendMessage(hCboMon, CB_SETCURSEL, g_target_monitor_idx, 0);
    } else {
        SendMessage(hCboMon, CB_SETCURSEL, g_monitors.size(), 0);
    }

    lblW = CreateWindowA("STATIC", "W:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hW = CreateWindowA("EDIT", FormatDouble(initialCfg.width_mm).c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);

    lblH = CreateWindowA("STATIC", "H:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hH = CreateWindowA("EDIT", FormatDouble(initialCfg.height_mm).c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);

    lblCX = CreateWindowA("STATIC", "X:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCX = CreateWindowA("EDIT", FormatDouble(initialCfg.cx).c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);

    lblCY = CreateWindowA("STATIC", "Y:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCY = CreateWindowA("EDIT", FormatDouble(initialCfg.cy).c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);

    lblRot = CreateWindowA("STATIC", "R:", WS_VISIBLE | WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hRot = CreateWindowA("EDIT", FormatDouble(initialCfg.rotation_deg).c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);

    chkRatio = CreateWindowA("BUTTON", "Ratio:", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1002), NULL, NULL);
    hRatio = CreateWindowA("EDIT", g_configRatio.c_str(), WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnAutoRatio = CreateWindowA("BUTTON", "Screen", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1003), NULL, NULL);
    btnArea = CreateWindowA("BUTTON", "Area", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1008), NULL, NULL);

    chkLockDrag = CreateWindowA("BUTTON", "Lock", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1004), NULL, NULL);
    chkClipArea = CreateWindowA("BUTTON", "Clip", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1005), NULL, NULL);
    chkPenClick = CreateWindowA("BUTTON", "Pen", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1006), NULL, NULL);
    btnReset = CreateWindowA("BUTTON", "Area Reset", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1001), NULL, NULL);

    // Tune subtab controls
    lblExtraLead = CreateWindowA("STATIC", "Extrapolate:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnExtraDec = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1026), NULL, NULL);
    btnExtraVal = CreateWindowA("BUTTON", "0.0 mm", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1027), NULL, NULL);
    btnExtraInc = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1028), NULL, NULL);

    lblAntiNoise = CreateWindowA("STATIC", "Anti-Noise:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnAntiNoiseVal = CreateWindowA("BUTTON", "0%", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1055), NULL, NULL);

    lblMotionFilter = CreateWindowA("STATIC", "Motion Filter:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnMotionFilterVal = CreateWindowA("BUTTON", "0%", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1070), NULL, NULL);

    lblSpin = CreateWindowA("STATIC", "Latency Spin:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnSpinDec = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1034), NULL, NULL);
    btnSpinVal = CreateWindowA("BUTTON", "Off (Eco)", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1035), NULL, NULL);
    btnSpinInc = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1036), NULL, NULL);

    lblRatioPrec = CreateWindowA("STATIC", "Ratio Decimals:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnRatioPrecDec = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1029), NULL, NULL);
    btnRatioPrecVal = CreateWindowA("BUTTON", "2 digits", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1030), NULL, NULL);
    btnRatioPrecInc = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1031), NULL, NULL);

    // Look subtab controls
    lblStyle = CreateWindowA("STATIC", "Style:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboStyle = CreateWindowA("COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1059), NULL, NULL);
    SetWindowLongPtrA(hCboStyle, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc));
    SendMessageA(hCboStyle, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Normal"));
    // Acrylic style removed: only Normal is offered now
    g_uiStyle = UI_STYLE_NORMAL;
    SendMessage(hCboStyle, CB_SETCURSEL, g_uiStyle, 0);

    lblBlurType = CreateWindowA("STATIC", "Blur Type:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboBlurType = CreateWindowA("COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1060), NULL, NULL);
    SetWindowLongPtrA(hCboBlurType, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc));
    SendMessageA(hCboBlurType, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Gaussian"));
    SendMessageA(hCboBlurType, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Acrylic"));
    SendMessageA(hCboBlurType, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Mosaic"));
    SendMessageA(hCboBlurType, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Radial"));
    SendMessage(hCboBlurType, CB_SETCURSEL, g_bgBlurType, 0);

    lblOpacity = CreateWindowA("STATIC", "Opacity:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnOpacityDec = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1019), NULL, NULL);
    btnOpacityVal = CreateWindowA("BUTTON", "80%", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1020), NULL, NULL);
    btnOpacityInc = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1021), NULL, NULL);

    lblBlur = CreateWindowA("STATIC", "Blur:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    btnBlurDec = CreateWindowA("BUTTON", "-", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1022), NULL, NULL);
    btnBlurVal = CreateWindowA("BUTTON", "Off", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1023), NULL, NULL);
    btnBlurInc = CreateWindowA("BUTTON", "+", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1024), NULL, NULL);

    chkAntiAlias = CreateWindowA("BUTTON", "Soft Edges", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1009), NULL, NULL);
    btnAreaOpacity = CreateWindowA("BUTTON", "Area Opacity", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1064), NULL, NULL);
    chkOutline = CreateWindowA("BUTTON", "Outline Only", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1053), NULL, NULL);
    btnOutlineOpacity = CreateWindowA("BUTTON", "Outline Opacity", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1058), NULL, NULL);

    btnSetBg = CreateWindowA("BUTTON", "+ Image", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1014), NULL, NULL);
    btnClearBg = CreateWindowA("BUTTON", "X", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1015), NULL, NULL);
    chkCopyBgImage = CreateWindowA("BUTTON", "Copy to App", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1032), NULL, NULL);
    chkDeleteOldBg = CreateWindowA("BUTTON", "Delete Old", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1033), NULL, NULL);
    chkDebugMode = CreateWindowA("BUTTON", "Debug Mode", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1007), NULL, NULL);
    chkStartWin = CreateWindowA("BUTTON", "Start Win", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1073), NULL, NULL);
    chkAreaText = CreateWindowA("BUTTON", "Area Text", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1076), NULL, NULL);
    chkAreaArrows = CreateWindowA("BUTTON", "Area Arrows", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1077), NULL, NULL);
    btnPluginManager = CreateWindowA("BUTTON", "Plugin Manager", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1074), NULL, NULL);
    chkPluginsBypass = CreateWindowA("BUTTON", "Bypass Plugins", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1075), NULL, NULL);

    // Theme subtab controls
    lblPalette = CreateWindowA("STATIC", "Theme:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboPalette = CreateWindowA("COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1013), NULL, NULL);
    SetWindowLongPtrA(hCboPalette, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc));

    lblBaseTheme = CreateWindowA("STATIC", "Base:", WS_CHILD, 0, 0, 0, 0, g_hwnd, NULL, NULL, NULL);
    hCboBaseTheme = CreateWindowA("COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1044), NULL, NULL);
    SetWindowLongPtrA(hCboBaseTheme, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CboSubclassProc));
    SendMessageA(hCboBaseTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("System"));
    SendMessageA(hCboBaseTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Dark"));
    SendMessageA(hCboBaseTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Light"));
    SendMessageA(hCboBaseTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Classic"));
    int themeBaseSel = (_stricmp(g_themeBase.c_str(), "light") == 0 ? 2 : (_stricmp(g_themeBase.c_str(), "dark") == 0 ? 1 : (_stricmp(g_themeBase.c_str(), "classic") == 0 ? 3 : 0)));
    SendMessage(hCboBaseTheme, CB_SETCURSEL, themeBaseSel, 0);

    btnPickPalette = CreateWindowA("BUTTON", "Pick", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1016), NULL, NULL);
    btnSavePalette = CreateWindowA("BUTTON", "Save", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1017), NULL, NULL);
    btnDelPalette = CreateWindowA("BUTTON", "Del", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1018), NULL, NULL);

    // Misc tab controls
    btnHelp = CreateWindowA("BUTTON", "Help", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1043), NULL, NULL);
    chkUnlockLimits = CreateWindowA("BUTTON", "Unlock Limits", WS_CHILD | BS_OWNERDRAW, 0, 0, 0, 0, g_hwnd, reinterpret_cast<HMENU>(1057), NULL, NULL);

    // Subclass clickable buttons & checkboxes so clicks trigger strictly on press (never on release)
    HWND clickButtons[] = {
        btnTabMain, btnTabSettings, btnTabMisc,
        btnSubTune, btnSubLook, btnSubTheme,
        btnSavePreset, btnDelPreset,
        chkRatio, btnAutoRatio, btnArea,
        chkLockDrag, chkClipArea, chkPenClick, btnReset,
        chkStartWin, btnPluginManager, chkPluginsBypass,
        btnExtraDec, btnExtraInc,
        btnSpinDec, btnSpinInc,
        btnRatioPrecDec, btnRatioPrecInc,
        btnOpacityDec, btnOpacityInc,
        btnBlurDec, btnBlurInc,
        chkAntiAlias, btnAreaOpacity,
        chkOutline, btnOutlineOpacity,
        btnSetBg, btnClearBg,
        chkCopyBgImage, chkDeleteOldBg,
        chkDebugMode, chkAreaText, chkAreaArrows,
        chkStartWin,
        btnPickPalette, btnSavePalette, btnDelPalette,
        btnHelp, chkUnlockLimits
    };
    for (HWND btn : clickButtons) {
        if (btn) {
            if (!g_origClickBtnProc) {
                g_origClickBtnProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(btn, GWLP_WNDPROC));
            }
            SetWindowLongPtrA(btn, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ClickOnPressSubclassProc));
        }
    }

    // Subclass draggable buttons
    HWND dragButtons[] = {
        btnOpacityVal, btnBlurVal, btnExtraVal,
        btnAntiNoiseVal, btnMotionFilterVal, btnRatioPrecVal, btnSpinVal
    };
    for (HWND btn : dragButtons) {
        if (btn) {
            if (!g_origDragValProc) {
                g_origDragValProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(btn, GWLP_WNDPROC));
            }
            SetWindowLongPtrA(btn, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(DragValSubclassProc));
        }
    }

    // Acrylic style removed: make sure no leftover accent stays enabled
    SetAcrylicBlur(g_hwnd, false);

    RefreshPresetCombo();
    RefreshPaletteCombo();
    UpdateOpacityDisplay();
    UpdateBlurDisplay();
    UpdateExtrapolateDisplay();
    UpdateAntiNoiseDisplay();
    UpdateMotionFilterDisplay();
    UpdateRatioPrecisionDisplay();
    UpdateSpinDisplay();

    HWND editBoxes[] = { hW, hH, hCX, hCY, hRot, hRatio };
    for (HWND ed : editBoxes) {
        if (ed) {
            if (!g_origEditProc) {
                g_origEditProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(ed, GWLP_WNDPROC));
            }
            SetWindowLongPtrA(ed, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc));
            SendMessage(ed, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(6, 6));
        }
    }

    UpdateAppFonts(dpi);
    RelayoutUI(g_hwnd);
    SwitchTab(g_activeTab);

    g_guiReady = true;
    UpdateValues();
    UpdateStatusText();

    SetTimer(g_hwnd, 1, 500, NULL);
    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    return true;
}

int RunUIMessageLoop() {
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
            const bool isCtrlV = (msg.wParam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000) != 0 && (GetKeyState(VK_MENU) & 0x8000) == 0);
            const bool isShiftIns = (msg.wParam == VK_INSERT && (GetKeyState(VK_SHIFT) & 0x8000) != 0 && (GetKeyState(VK_CONTROL) & 0x8000) == 0);
            if ((isCtrlV || isShiftIns) && btnSetBg && IsWindowVisible(btnSetBg)) {
                HWND fg = GetForegroundWindow();
                if (fg == g_hwnd) {
                    POINT pt{};
                    RECT btnRc{};
                    if (GetCursorPos(&pt) && GetWindowRect(btnSetBg, &btnRc) && PtInRect(&btnRc, pt)) {
                        PasteBgImageFromClipboard(g_hwnd);
                        continue;
                    }
                }
            }
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return static_cast<int>(msg.wParam);
}
