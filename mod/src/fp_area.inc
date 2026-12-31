// The game's own route line, ground circles, strands and scan effects in the right place in both eyes (FP52).
// The forward pass that draws them (exe+0x1c663a0, list type 0x17, called from exe+0x1cf66cd) changes its render target between items at
// two places. Setting a target (exe+0x19a9c20) resets the drawing area to the whole target = both eyes side by side, and the game puts the
// view's own rectangle back only at the end of the pass. With one view that is the same rectangle; with two, everything drawn after a
// change was stretched over both eyes: it slid at twice the speed and showed in one eye only.
// Fix: after each of the two target changes the view's rectangle (view + 0x1490) is set again with the game's own function
// (exe+0x19aad90, as at the start of the pass). [Fix] EffectArea (default 1), live `fxarea 0|1`.
static volatile LONG g_fxArea = 1, c_fxArea[2] = {0, 0};
using FnSetArea = void(__fastcall*)(void*, const int*);
static FnSetArea g_fxSetArea = nullptr;
static void __fastcall FxAreaBack(void* ctx, const uint8_t* view) {
    if (!g_fxArea || g_rectsFor != 2) return;
    const int* r = reinterpret_cast<const int*>(view + 0x1490);
    if (r[2] <= r[0] || r[3] <= r[1]) return;
    g_fxSetArea(ctx, r);
    InterlockedIncrement(&c_fxArea[r[0] > 0 ? 1 : 0]);
}
static void FxAreaInstall() {
    g_fxArea = IniInt(L"Fix", L"EffectArea", 1) ? 1 : 0;
    static const uint32_t site[2] = {0x1c66856, 0x1c668e9};
    static const uint32_t kTarget = 0x19a9c20, kArea = 0x19aad90;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(g_base + reinterpret_cast<IMAGE_DOS_HEADER*>(g_base)->e_lfanew);
    static const uint8_t type17[4] = {0x41, 0x83, 0xFE, 0x17}, area[10] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20};
    static const uint8_t back[7] = {0x49, 0x8D, 0x97, 0x90, 0x14, 0x00, 0x00};  // lea rdx, [r15 + 0x1490] at the end of the pass: r15 is the view
    bool ok = nt->FileHeader.TimeDateStamp == 0x65b642b2 && !memcmp(g_base + 0x1c667ab, type17, 4) && !memcmp(g_base + kArea, area, 10) && !memcmp(g_base + 0x1c66c8b, back, 7);
    for (uint32_t a : site) { int32_t rel = 0; if (ok) memcpy(&rel, g_base + a + 1, 4); ok = ok && g_base[a] == 0xE8 && uint32_t(int32_t(a) + 5 + rel) == kTarget; }
    if (!ok) { Log("FIX effect area: the game's code is not as expected, left alone"); return; }
    uint8_t* pad = NearPage(g_base + site[0]);
    if (!pad) { Log("FIX effect area: no page near the exe"); return; }
    g_fxSetArea = reinterpret_cast<FnSetArea>(g_base + kArea);
    int n = 0;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t v : b) pad[n++] = v; };
    auto far_ = [&](const void* p) { put({0x48, 0xB8}); const uint64_t v = reinterpret_cast<uint64_t>(p); memcpy(pad + n, &v, 8); n += 8; put({0xFF, 0xD0}); };  // mov rax, p; call rax
    put({0x48, 0x83, 0xEC, 0x28});              // sub rsp, 28h
    far_(g_base + kTarget);                     // the game's own call, rcx and rdx as it set them
    put({0x48, 0x8B, 0xCE, 0x49, 0x8B, 0xD7});  // mov rcx, rsi (context); mov rdx, r15 (view)
    far_(reinterpret_cast<const void*>(&FxAreaBack));
    put({0x48, 0x83, 0xC4, 0x28, 0xC3});        // add rsp, 28h; ret
    FlushInstructionCache(GetCurrentProcess(), pad, n);
    int done = 0;
    for (uint32_t a : site) {
        uint8_t* at = g_base + a; uint8_t orig[5], call[5] = {0xE8};
        memcpy(orig, at, 5);
        const int32_t rel = int32_t(pad - (at + 5));
        memcpy(call + 1, &rel, 4);
        done += PatchCode(at, orig, call, 5, "effect area") ? 1 : 0;
    }
    Log("FIX effect area (route line, circles, strands drawn inside their own eye) %s: %d of 2 places", g_fxArea ? "on" : "off", done);
}