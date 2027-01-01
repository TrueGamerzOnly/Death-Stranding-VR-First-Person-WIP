// Death Stranding VR, first person build. Copyright (c) 2026 TrueGamerzOnly. MIT licence.
// FP89: what the game's window on the PC shows while VR runs, and that window without a frame over the whole screen.
// The game is never told that its window changed size: it would change its render size, and Windows scales the picture anyway.
// Included by main.cpp before H_Present.

static int g_pcView = 2, g_pcWide = 95;      // [Viewer] View: 0 both eyes, 1 left, 2 right; Width: degrees
static bool g_pcFull = false, g_pcSteady = true;  // FullScreen, Steady
static std::atomic<HWND> g_gameWnd{nullptr};

static void ViewerLoad() {
    g_pcView = std::clamp(IniInt(L"Viewer", L"View", 2), 0, 2);
    g_pcFull = IniInt(L"Viewer", L"FullScreen", 0) != 0;
    g_pcWide = std::clamp(IniInt(L"Viewer", L"Width", 95), 60, 110);
    g_pcSteady = IniInt(L"Viewer", L"Steady", 1) != 0;
    XrSetViewer(g_pcView, g_pcWide, g_pcSteady);
    Log("SETTINGS PC window: %s, full screen %d, %d degrees, steady %d", g_pcView == 1 ? "left eye" : g_pcView == 2 ? "right eye" : "both eyes", g_pcFull ? 1 : 0, g_pcWide, g_pcSteady ? 1 : 0);
}
static void ViewerSave(const char* why) {
    IniPut(L"Viewer", L"View", g_pcView);
    IniPut(L"Viewer", L"FullScreen", g_pcFull ? 1 : 0);
    IniPut(L"Viewer", L"Width", g_pcWide);
    IniPut(L"Viewer", L"Steady", g_pcSteady ? 1 : 0);
    XrSetViewer(g_pcView, g_pcWide, g_pcSteady);
    Log("SETTINGS PC window (%s): view %d, full screen %d, %d degrees, steady %d", why, g_pcView, g_pcFull ? 1 : 0, g_pcWide, g_pcSteady ? 1 : 0);
}

static void ViewerDraw(void* sc) {
    if (!g_pcView) return;
    __try {
        RECT rc{};
        const HWND h = g_gameWnd.load();
        const bool known = h && GetClientRect(h, &rc) && rc.right > 0 && rc.bottom > 0;
        IDXGISwapChain3* chain = sc ? *reinterpret_cast<IDXGISwapChain3**>(static_cast<uint8_t*>(sc) + 0x30) : nullptr;
        ID3D12Resource* bb = nullptr;
        if (chain && SUCCEEDED(chain->GetBuffer(chain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&bb))) && bb) {
            static bool said = false;
            if (!said) {
                said = true;
                DXGI_SWAP_CHAIN_DESC1 d{};
                if (SUCCEEDED(chain->GetDesc1(&d))) Log("VIEWER the window's pictures: %ux%u, format %d, scaling %d, effect %d; window %ldx%ld", d.Width, d.Height, int(d.Format), int(d.Scaling), int(d.SwapEffect), rc.right, rc.bottom);
            }
            XrDrawViewer(bb, known ? float(rc.right) / float(rc.bottom) : 16.0f / 9.0f);
            bb->Release();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ---- full screen: done on the window's own thread, asked for by a message
static UINT FullMsg() { static const UINT m = RegisterWindowMessageW(L"DeathStrandingVR.FullScreen"); return m; }
static std::atomic<bool> g_fullNow{false};  // the window is changed by the mod
static bool g_fullBusy = false;             // window thread: being changed right now
static LONG_PTR g_fullStyle = 0, g_fullEx = 0;
static RECT g_fullWas{};

static bool ScreenOf(HWND h, RECT* r) {
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    *r = mi.rcMonitor;
    return true;
}
static bool FullWanted() { return g_pcFull && g_vr.load(); }
static bool FullFits(HWND h) {  // nothing left to do
    RECT w{}, s{};
    if (!g_fullNow.load()) return !FullWanted();
    if (!FullWanted()) return false;
    return GetWindowRect(h, &w) && ScreenOf(h, &s) && EqualRect(&w, &s) && !(GetWindowLongPtrW(h, GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME) & ~WS_BORDER);
}
static void FullApply(HWND h) {
    if (FullFits(h) || IsIconic(h)) return;
    RECT s{};
    const bool on = FullWanted();
    if (on && !ScreenOf(h, &s)) return;
    g_fullBusy = true;
    if (on) {
        const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
        if (!g_fullNow.load()) { g_fullStyle = style; g_fullEx = GetWindowLongPtrW(h, GWL_EXSTYLE); GetWindowRect(h, &g_fullWas); }
        SetWindowLongPtrW(h, GWL_STYLE, (style & ~LONG_PTR(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU)) | WS_POPUP);
        SetWindowLongPtrW(h, GWL_EXSTYLE, g_fullEx & ~LONG_PTR(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
        SetWindowPos(h, nullptr, s.left, s.top, s.right - s.left, s.bottom - s.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        g_fullNow = true;
    } else {
        // the game starts with a window as big as the screen: nothing smaller to go back to, so the size it has in VR
        if (ScreenOf(h, &s) && EqualRect(&g_fullWas, &s) && s.right - s.left > 1920 && s.bottom - s.top > 1080) g_fullWas = {s.left, s.top, s.left + 1920, s.top + 1080};
        SetWindowLongPtrW(h, GWL_STYLE, g_fullStyle);
        SetWindowLongPtrW(h, GWL_EXSTYLE, g_fullEx);
        SetWindowPos(h, nullptr, g_fullWas.left, g_fullWas.top, g_fullWas.right - g_fullWas.left, g_fullWas.bottom - g_fullWas.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        g_fullNow = false;
    }
    g_fullBusy = false;
    static int says = 0;
    RECT w{};
    GetWindowRect(h, &w);
    if (says++ < 40) Log("VIEWER window %s: %ld,%ld to %ld,%ld (before %ld,%ld to %ld,%ld)", on ? "over the whole screen" : "as it was", w.left, w.top, w.right, w.bottom, g_fullWas.left, g_fullWas.top, g_fullWas.right, g_fullWas.bottom);
}
// true: not for the game
static bool FullMessage(HWND h, UINT msg, WPARAM w, LPARAM l, LRESULT* r) {
    if (g_fullBusy) { *r = IsWindowUnicode(h) ? DefWindowProcW(h, msg, w, l) : DefWindowProcA(h, msg, w, l); return true; }
    if (msg != FullMsg()) return false;
    FullApply(h);
    *r = 0;
    return true;
}
static void ViewerWatch() {  // once a second: as wanted? (the game puts its window back when its own settings change)
    static ULONGLONG at = 0;
    static bool was = false;
    const ULONGLONG now = GetTickCount64();
    if (now - at < 1000 && was == g_pcFull) return;
    at = now;
    was = g_pcFull;
    const HWND h = g_gameWnd.load();
    if (h && !FullFits(h)) PostMessageW(h, FullMsg(), 0, 0);
}
