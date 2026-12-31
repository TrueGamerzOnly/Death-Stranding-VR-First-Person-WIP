// Scan marks, route line and grapple laser that differ between the eyes (FP15). Two of the game's per-view tables are still written
// for one eye: the line effects (exe+0x29a5bc0, EffectViewTables bit 8) and the area effects (exe+0x331f740 / 0x331fa70, TagSites
// bit 2). Both are off normally; the author of the mod split the first one off while hunting a crash near BTs.
static void FpScanSet(int m) { SetEffectViewTables((g_effViews & 7) | ((m & 1) ? 8 : 0)); SetTagSites(m & 2); }
static void FpScanApply() { Log("FPB scan marks setting %d", g_fpScan); FpScanSet(g_fpScan); }

// Per-frame updates: (effect, view list), true = drawn. An effect that is not updated in a frame is not drawn in it, so a skipped
// update hides it: that shows which effect a mark in the picture belongs to.
struct FpScanFx { uint32_t rva; const char* name; uint8_t want[6]; };
static const FpScanFx kFpScanFx[] = {
    {0x33174b0, "route line", {0x40, 0x55, 0x57, 0x41, 0x54, 0x41}},
    {0x3318cb0, "scan wave", {0x40, 0x56, 0x57, 0x41, 0x54, 0x48}},
    {0x3319d70, "outline", {0x40, 0x53, 0x41, 0x54, 0x41, 0x55}},
    {0x331a090, "effect 331a090", {0x40, 0x56, 0xB8, 0x20, 0x34, 0x00}},
    {0x32deda0, "grapple gun", {0x40, 0x53, 0x41, 0x54, 0x41, 0x57}},
    {0x364a640, "laser beam", {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48}},
};
// Table writers, only counted (with who called them).
static const FpScanFx kFpScanTab[] = {
    {0x29a5bc0, "line table (A)", {0x4C, 0x8B, 0xDC, 0x41, 0x54, 0x41}},
    {0x331f740, "area table 1 (B)", {0x4C, 0x8B, 0xDC, 0x53, 0x56, 0x41}},
    {0x331fa70, "area table 2 (B)", {0x4C, 0x8B, 0xDC, 0x57, 0x41, 0x55}},
};
using FnFpScanFx = uintptr_t(__fastcall*)(void*, uint8_t*, uintptr_t, uintptr_t);
using FnFpScanTab = uintptr_t(__fastcall*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
static FnFpScanFx o_fpScanFx[6];
static FnFpScanTab o_fpScanTab[3];
static volatile LONG g_fpScanHide = -1, g_fpScanBusy = 0, c_fpScanFx[6], c_fpScanDrawn[6];
struct FpScanCaller { volatile LONG64 from; volatile LONG n; };
static FpScanCaller g_fpScanCallers[3][12];
static volatile LONG g_fpScanWave = -1;  // the test's own value for the scan outline, -1 = the setting
static void* volatile g_fpLineOff[6] = {};  // the effect whose own drawing is off because the mod draws it
template <int I> static uintptr_t __fastcall H_FpScanFx(void* fx, uint8_t* views, uintptr_t a, uintptr_t b) {
    InterlockedIncrement(&c_fpScanFx[I]);
    int hide = g_fpScanHide == I ? 1 : 0;
    if (I == 1 && !hide) hide = g_fpScanWave >= 0 ? int(g_fpScanWave) : g_fpWave;
    // 1 = still there. 0 would mean finished: the game then drops the effect for good (FP15 lost the route line that way).
    // Every 8th update still runs, so an old scan ends instead of piling up.
    if (hide == 2) { static volatile LONG n = 0; if (InterlockedIncrement(&n) & 7) return 1; }
    volatile long* bits = reinterpret_cast<volatile long*>(static_cast<uint8_t*>(fx) + 0x28);
    constexpr bool mine = I == 0 || I == 1 || I >= 4;  // route line, circles, Bola gun, laser
    const long before = mine ? *bits : 0;
    if (mine) _InterlockedAnd(bits, long(0xfeffffff));
    const uintptr_t r = o_fpScanFx[I](fx, views, a, b);
    if (!(r & 0xff)) { if (I < 2 || I == 5) FpLineGone(fx); return r; }
    if (mine) {
        const bool done = (*bits & 0x1000000) != 0;
        if (!done && g_fpLineOff[I] != fx) _InterlockedOr(bits, before & 0x1000000);  // it did not get that far: as the game left it
        uint8_t* view = nullptr; uint32_t frame = 0, shown = 0;
        if (I == 5) { ++c_fpBeam[0]; if (FpShownByGame(fx)) ++c_fpBeam[1]; }
        if (done && !hide && FpRead(&view, views + 8, 8) && FpRead(&frame, view, 4) && FpRead(&shown, static_cast<uint8_t*>(fx) + 0x2c, 4) && frame == shown && (I == 0 ? FpLineTake(fx) : I == 1 ? FpRingTake(fx) : I == 5 ? FpBeamTake(fx) : FpGunTake(fx))) { g_fpLineOff[I] = fx; hide = 1; }
        else if (done) g_fpLineOff[I] = nullptr;
    }
    if (hide) _InterlockedAnd(reinterpret_cast<volatile long*>(static_cast<uint8_t*>(fx) + 0x28), long(0xfe7fffff));
    else InterlockedIncrement(&c_fpScanDrawn[I]);
    return r;
}
template <int I> static uintptr_t __fastcall H_FpScanTab(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e, uintptr_t f, uintptr_t g, uintptr_t h) {
    if (g_fpScanBusy) {
        const LONG64 from = LONG64(reinterpret_cast<uint8_t*>(_ReturnAddress()) - g_base);
        for (auto& s : g_fpScanCallers[I]) if (s.from == from || InterlockedCompareExchange64(&s.from, from, 0) == 0 || s.from == from) { InterlockedIncrement(&s.n); break; }
    }
    return o_fpScanTab[I](a, b, c, d, e, f, g, h);
}
typedef uint64_t(__fastcall* FnFpSend)(uint8_t* table, void* lock, void* msg, uint32_t flags);
static FnFpSend o_fpSend = nullptr;
static uint64_t __fastcall H_FpSend(uint8_t* table, void* lock, void* msg, uint32_t flags) {
    if (reinterpret_cast<uint8_t*>(_ReturnAddress()) == g_base + 0x2375682) FpRepPlace(table - 0x208);
    return o_fpSend(table, lock, msg, flags);
}
static void FpSendInstall() {
    static const uint8_t send[] = {0x44, 0x89, 0x4c, 0x24, 0x20, 0x41, 0x54, 0x48, 0x83, 0xec, 0x40, 0x48, 0x89, 0x74, 0x24, 0x60}, call[] = {0x48, 0x8d, 0x8b, 0x08, 0x02, 0x00, 0x00, 0xc5, 0xf8, 0x77, 0xe8};
    uint8_t* at = g_base + 0x237c430;
    if (memcmp(at, send, sizeof send) || memcmp(g_base + 0x2375673, call, sizeof call)) { Log("FPB things without a model: the game's code is different, they stay in the game's hand"); return; }
    MH_STATUS s = MH_CreateHook(at, reinterpret_cast<void*>(&H_FpSend), reinterpret_cast<void**>(&o_fpSend));
    if (s == MH_OK) s = MH_EnableHook(at);
    Log("FPB things without a model: hook %s", MH_StatusToString(s));
}
// Every kind of pad (type +0x28: 2 DualSense, 3 XInput, 4 Steam) gets its rumble through this one.
typedef void(__fastcall* FnFpRumble)(uint8_t* dev, uint8_t low, uint8_t high, uint8_t lowT, uint8_t highT);
static FnFpRumble o_fpRumble = nullptr;
static struct { std::atomic<uint8_t*> dev; std::atomic<uint32_t> v; std::atomic<ULONGLONG> at; } g_fpRumbles[4];
static std::atomic<uint32_t> c_fpRumble{0};
static void __fastcall H_FpRumble(uint8_t* dev, uint8_t low, uint8_t high, uint8_t lowT, uint8_t highT) {
    ++c_fpRumble;
    for (auto& r : g_fpRumbles) {
        uint8_t* e = nullptr;
        if (r.dev.load() != dev && !r.dev.compare_exchange_strong(e, dev)) continue;
        r.v = uint32_t(std::max(low, lowT)) | uint32_t(std::max(high, highT)) << 8; r.at = GetTickCount64(); break;
    }
    if (low | high | lowT | highT) { static std::atomic<int> n{0}; if (n++ < 6) Log("FPB rumble from the game: pad type %d, %u %u %u %u", *reinterpret_cast<int*>(dev + 0x28), low, high, lowT, highT); }
    o_fpRumble(dev, low, high, lowT, highT);
}
static void FpBuzzTick() {  // once per frame of the mod's own loop
    static double t0 = 0; static float top[2] = {}, tipTop = 0, trig[2] = {}; static int says = 0;
    if (!o_fpRumble) return;
    float low = 0, high = 0, out[2] = {}; const ULONGLONG now = GetTickCount64();
    for (auto& r : g_fpRumbles) if (r.dev.load() && now - r.at.load() < 3000) { const uint32_t v = r.v.load(); low = std::max(low, (v & 0xff) / 255.0f); high = std::max(high, (v >> 8 & 0xff) / 255.0f); }
    if (g_heldMenuOn || g_menuOpen.load()) low = high = 0;
    float tip = g_fpOn && Now() - g_fpTipAt.load() < 0.25 ? g_fpTip.load() : 0.0f;
    if (g_fpAttached.load() || g_fpVehicle.load() || std::fabs(tip) > 0.7f) tip = 0;  // hanging, riding or fallen over: nothing to balance
    VrBuzz(low, high, tip, g_fpOn && g_fpHandsWant.aimW > 0.5f, g_fpBuzz / 100.0f, out);
    { float tap[2]; for (int h = 0; h < 2; ++h) tap[h] = Now() - g_fpTapAt[h].load() < 0.08 ? 0.6f * g_fpBuzz / 100.0f : 0.0f; XrSetBuzz(std::max(out[0], std::min(tap[0], 1.0f)), std::max(out[1], std::min(tap[1], 1.0f))); }
    if (out[0] + out[1] > 0) {  // which way he tips and which trigger the player pulls, for the log
        if (t0 == 0) t0 = Now();
        for (int h = 0; h < 2; ++h) top[h] = std::max(top[h], out[h]);
        if (std::fabs(tip) > std::fabs(tipTop)) tipTop = tip;
        if (VrPad v; XrPad(&v)) { trig[0] = std::max(trig[0], v.lt); trig[1] = std::max(trig[1], v.rt); }
    } else if (t0 != 0) {
        if (says++ < 150) Log("FPB vibration %.1f s: left %.2f right %.2f, Sam tipped %.0f degrees to his %s, triggers pulled %.1f %.1f", Now() - t0, top[0], top[1], std::fabs(tipTop) * 57.2958f, tipTop > 0 ? "right" : "left", trig[0], trig[1]);
        t0 = 0; top[0] = top[1] = tipTop = trig[0] = trig[1] = 0;
    }
}
static void FpRumbleInstall() {
    static const uint8_t code[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xec, 0x30, 0x0f, 0xb6, 0x6c, 0x24, 0x60, 0x45, 0x0f, 0xb6, 0xf1};
    uint8_t* at = g_base + 0x19b36a0;
    if (memcmp(at, code, sizeof code)) { Log("FPB vibration: the game's code is different, off"); return; }
    MH_STATUS s = MH_CreateHook(at, reinterpret_cast<void*>(&H_FpRumble), reinterpret_cast<void**>(&o_fpRumble));
    if (s == MH_OK) s = MH_EnableHook(at);
    Log("FPB vibration: hook %s, strength %d%%", MH_StatusToString(s), g_fpBuzz);
}
// FP64: looking around in menus. The game has a switch "keep the last picture" (exe+0x1cd9180, its flag exe+0x6cdeae9, found 12-30 by comparing the running game with
// and without a menu): a few frames after a menu has set it, no 3D is drawn any more. In first person it stays off, the menu lies over the world.
static void (__fastcall* o_fpKeep)(bool) = nullptr;
static void __fastcall H_FpKeep(bool on) {
    const uintptr_t from = uintptr_t(_ReturnAddress()) - uintptr_t(g_base); const bool mine = on && g_fpLookOn && (g_fpOn || g_fpTerm || g_fpMenu) && g_vr.load() && g_module && *reinterpret_cast<int32_t*>(g_module + 0x20) <= 0;
    static int says = 0, was = -1; const int is = (on ? 1 : 0) | (mine ? 2 : 0);
    if (is != was && says++ < 200) Log("FPB the game %s its picture (from exe+0x%llx)%s", on ? "keeps" : "draws again, no longer keeps", (unsigned long long)from, mine ? ": not in first person, the world stays" : "");
    was = is; g_fpWorld = mine; if (!mine) o_fpKeep(on);
}
static void FpKeepInstall() {
    static const uint8_t code[] = {0x48, 0x83, 0xec, 0x28, 0x80, 0x3d}; uint8_t* at = g_base + 0x1cd9180;
    if (memcmp(at, code, sizeof code) || at[11] != 0x74) { Log("FPB looking around in menus: the game's code is different, off"); return; }
    MH_STATUS s = MH_CreateHook(at, reinterpret_cast<void*>(&H_FpKeep), reinterpret_cast<void**>(&o_fpKeep)); if (s == MH_OK) s = MH_EnableHook(at);
    Log("FPB looking around in menus: hook %s", MH_StatusToString(s));
}
static void FpScanInstall() {
    FpSendInstall(); FpRumbleInstall(); FpKeepInstall();
    void* fx[] = {(void*)&H_FpScanFx<0>, (void*)&H_FpScanFx<1>, (void*)&H_FpScanFx<2>, (void*)&H_FpScanFx<3>, (void*)&H_FpScanFx<4>, (void*)&H_FpScanFx<5>};
    void* tab[] = {(void*)&H_FpScanTab<0>, (void*)&H_FpScanTab<1>, (void*)&H_FpScanTab<2>};
    auto one = [](const FpScanFx& f, void* to, void** old) {
        uint8_t* at = g_base + f.rva;
        if (memcmp(at, f.want, sizeof f.want)) { Log("FPB scan test: the game's code is different at %x (%s), left alone", f.rva, f.name); return; }
        MH_STATUS s = MH_CreateHook(at, to, old);
        if (s == MH_OK) s = MH_EnableHook(at);
        if (s != MH_OK) Log("FPB scan test hook %s: %s", f.name, MH_StatusToString(s));
    };
    if (!IniInt(L"FirstPerson", L"ScanTestHooks", 1)) return;
    for (int i = 0; i < 6; ++i) one(kFpScanFx[i], fx[i], reinterpret_cast<void**>(&o_fpScanFx[i]));
    for (int i = 0; i < 3; ++i) one(kFpScanTab[i], tab[i], reinterpret_cast<void**>(&o_fpScanTab[i]));
}
static void FpScanCounts(const char* when) {
    std::string l; char t[120];
    for (int i = 0; i < 6; ++i) { const LONG n = InterlockedExchange(&c_fpScanFx[i], 0), d = InterlockedExchange(&c_fpScanDrawn[i], 0); sprintf_s(t, " | %s %ld updates, %ld drawn", kFpScanFx[i].name, n, d); l += t; }
    for (int i = 0; i < 3; ++i) {
        sprintf_s(t, " | %s", kFpScanTab[i].name); l += t;
        for (auto& s : g_fpScanCallers[i]) if (const LONG n = InterlockedExchange(&s.n, 0)) { sprintf_s(t, " %llx x%ld", (unsigned long long)s.from, n); l += t; }
    }
    Log("FPB scan test %s%s", when, l.c_str());
}
static DWORD WINAPI FpScanThread(void*) {
    // now = the normal setting, between the others because the marks fade
    // tables: EffectViewTables for the step (7 normal, 3 = each eye its own entry, 15 = line effects shared as well); wave: 0 shown, 1 hidden, 2 not updated
    struct Step { const wchar_t* name; int tables, hide, wave; };
    static const Step steps[] = {{L"wave_on", 7, -1, 0}, {L"wave_off", 7, -1, 1}, {L"wave_on", 7, -1, 0}, {L"wave_offB", 7, -1, 2}, {L"wave_on_own", 3, -1, 0}, {L"wave_off_own", 3, -1, 1},
        {L"wave_on", 7, -1, 0}, {L"wave_off", 7, -1, 1}, {L"wave_on_no_line", 7, 0, 0}, {L"wave_on_15", 15, -1, 0}, {L"wave_offB", 7, -1, 2}, {L"wave_on", 7, -1, 0}, {L"wave_off", 7, -1, 1}};
    const int tables = g_effViews;
    CreateDirectoryW((g_dir + L"vrlab_snaps").c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t);
    Sleep(700); FpScanCounts("before");
    int i = 0;
    for (const Step& s : steps) {
        g_fpScanHide = s.hide; g_fpScanWave = s.wave; if (g_effViews != s.tables) SetEffectViewTables(s.tables);
        Sleep(300);
        wchar_t n[96];
        swprintf_s(n, L"DSVR_%04d%02d%02d_%02d%02d%02d_t%02d_%ls.jpg", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, ++i, s.name);
        XrSnapshot((g_dir + L"vrlab_snaps\\" + n).c_str());
        Sleep(450);
        char w[120]; sprintf_s(w, "step %d %ls", i, s.name); FpScanCounts(w);
        for (int e = 0; e < 2; ++e) { const EyeCamRec& c = g_eyeCam[e]; Log("FPB   %s eye at %.2f %.2f %.2f looking %.1f up %.1f", e ? "right" : "left", c.pos[0], c.pos[1], c.pos[2], std::atan2(c.F[1], c.F[0]) * 57.2958f, std::asin(std::clamp(c.F[2], -1.0f, 1.0f)) * 57.2958f); }
    }
    g_fpScanHide = -1; g_fpScanWave = -1; if (g_effViews != tables) SetEffectViewTables(tables);
    InterlockedExchange(&g_fpScanBusy, 0);
    Log("FPB scan test done, outline setting %d and tables %d again", g_fpWave, g_effViews);
    return 0;
}
static void FpScanTest() {
    if (InterlockedCompareExchange(&g_fpScanBusy, 1, 0)) return;
    HANDLE h = CreateThread(nullptr, 0, FpScanThread, nullptr, 0, nullptr);
    if (h) CloseHandle(h); else InterlockedExchange(&g_fpScanBusy, 0);
}
