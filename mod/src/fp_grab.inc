// FP36: packages by hand. The game asks one function for the package each empty hand would take (exe+0x28ddd70, right hand: bit 0 of
// request+0x60); it answers from up to four packages picked by the game's single aim. Here each hand gets the one it is nearest to or points
// at, out of the game's own list of what is in reach. Reaching, holding and dropping stay the game's. Over the shoulder: a package let go of
// there goes to his back by the request the game itself uses (exe+0x28af520 stores it at the hand's action+0x2d0).
typedef uint8_t*(__fastcall* FnFpChoose)(uint8_t* req);
typedef bool(__fastcall* FnFpGate)(uint8_t* chooser);
typedef uint8_t*(__fastcall* FnFpSlot)(uint8_t* carrier, uint8_t slot);
typedef bool(__fastcall* FnFpFits)(uint8_t* package, uint8_t* slot);
static FnFpChoose o_fpChoose = nullptr;
static constexpr int kFpPackages = 0x1e98, kFpPackageSize = 0x240;
static uint8_t* FpPackages() { uint8_t* m = nullptr; return FpRead(&m, g_base + 0x7bf4968, 8) && m ? m + 0x20 : nullptr; }

static uint8_t* __fastcall H_FpChoose(uint8_t* req) {
    uint8_t* own = o_fpChoose(req);
    if (!g_fpGrab || !g_fpOn || g_fpVehicle.load()) return own;
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    const double now = Now(); uint8_t side = 0;
    if (now - w.t > 0.25 || !FpRead(&side, req + 0x60, 1)) return own;
    const int h = side & 1;
    if (!w.on[h]) return own;
    uint8_t *chooser = nullptr, *reach = nullptr, *other = nullptr, *me = nullptr, *carrier = nullptr, *picks[4] = {};
    struct { int n, cap; uint8_t** at; } list{}; uint32_t taken = 0x1fffff;
    static thread_local uint8_t* all[256];
    uint8_t* base = FpPackages();
    if (!base || !FpRead(&chooser, req + 0x50, 8) || !FpRead(&reach, chooser + 0x60, 8) || !FpRead(&list, reach + 0xed0, 16) || list.n <= 0 || list.n > 4096) return own;
    const int n = std::min(list.n, 256);
    if (!FpRead(all, list.at, n * 8) || !FpRead(picks, chooser + 0x240, 32) || !FpRead(&other, req + 0x58, 8) || !FpRead(&taken, other + 0x68, 4)) return own;
    if (!FpRead(&me, req + 0x18, 8) || !FpRead(&carrier, me + 0x54d0, 8) || !FpRead(&carrier, carrier + 0x50, 8) || !carrier) return own;
    if (!own && !picks[0] && !picks[1] && !picks[2] && !picks[3] && !reinterpret_cast<FnFpGate>(g_base + 0x28b5f80)(chooser)) return nullptr;  // not now, says the game
    static uint32_t last[2] = {}; static double lastAt[2] = {};
    struct { uint8_t* p; uint32_t id; float s, far_; } best[4]; int have = 0;
    for (int i = 0; i < n; ++i) {
        const ptrdiff_t off = all[i] - base;
        if (off < 0 || off >= ptrdiff_t(kFpPackages) * kFpPackageSize || off % kFpPackageSize) continue;
        uint8_t r[0xd8]; if (!FpRead(r, all[i], sizeof r)) continue;
        const uint8_t type = r[0x21]; double at[3]; uint32_t id; memcpy(at, r + 0x38, 24); memcpy(&id, r + 0xd4, 4); id = (id & 0x1fff) | 0x6000;
        if (type == 0 || (type > 8 && type < 0xb) || r[0x80] == 1 || id == taken) continue;
        float far_ = 0; const float s = FpReach(w.palm[h], w.point[h], at, id == last[h] && now - lastAt[h] < 0.5, &far_);
        if (s < 0) continue;
        int k = std::min(have, 3); if (have == 4 && s >= best[3].s) continue;
        while (k > 0 && best[k - 1].s > s) { best[k] = best[k - 1]; --k; }
        best[k] = {all[i], id, s, far_}; have = std::min(have + 1, 4);
    }
    if (!have) return own;
    uint8_t* slot = reinterpret_cast<FnFpSlot>(g_base + 0x2c52010)(carrier, uint8_t(6 | h));
    if (!slot) return own;
    for (int i = 0; i < have; ++i) {
        if (best[i].p != own && !reinterpret_cast<FnFpFits>(g_base + 0x2cd21d0)(best[i].p, slot)) continue;
        if (best[i].id != last[h] || now - lastAt[h] > 0.5) { static int says = 0; if (says++ < 250) Log("FPB %s hand: package %u, %.0f cm from it%s (%d in reach)", h ? "right" : "left", best[i].id & 0x1fff, best[i].far_ * 100, best[i].p == own ? ", the game's choice too" : own ? ", the game would take another one" : ", the game had none", list.n); }
        last[h] = best[i].id; lastAt[h] = now;
        return best[i].p;
    }
    return own;
}
// Game thread, once per frame: what the hands hold, and packages let go of over the shoulder.
static void FpGrabTick(uint8_t* sam) {
    static bool held[2] = {}, armed[2] = {}, behind[2] = {}; static double until[2] = {}, sent[2] = {}; static uint32_t what[2] = {}; static int says = 0;
    uint8_t *me = nullptr, *acts = nullptr, *base = nullptr;
    const bool ok = sam && o_fpChoose && g_fpGrab && g_fpOn && (base = FpPackages()) && FpRead(&me, sam + 0x330, 8) && me && FpRead(&acts, me - 0x20 + 0x5370, 8) && acts;
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    const double now = Now();
    for (int h = 0; h < 2; ++h) {
        uint8_t* act = nullptr; uint32_t id = 0; bool holds = false; uint8_t at = 0;
        auto slotOf = [&](uint32_t i) { uint8_t c = 0, s = 0; uint8_t* so = nullptr, *r = base + size_t(i & 0x1fff) * kFpPackageSize; return (i & 0x1fff) < uint32_t(kFpPackages) && FpRead(&c, r + 0x80, 1) && c == 1 && FpRead(&so, r + 0x90, 8) && FpRead(&s, so + 1, 1) ? s : uint8_t(0); };
        if (ok && FpRead(&act, acts + (h ? 0x20 : 0x21) * 8, 8) && FpRead(&id, act + 0x288, 4) && (id & ~0x1fffu) == 0x6000) holds = slotOf(id) == (6 | h);
        if (holds != held[h]) {
            held[h] = holds; if (says++ < 300) Log("FPB %s hand %s package %u", h ? "right" : "left", holds ? "holds" : "no longer holds", (holds ? id : what[h]) & 0x1fff);
            if (holds) what[h] = id;
        }
        const bool over = holds && now - w.t < 0.25 && w.on[h] && w.over[h];
        if (over && !armed[h]) g_fpTapAt[h] = now;  // a short buzz: let go here and it goes to his back
        armed[h] = over;
        const bool tips = now - g_fpTipAt.load() < 0.25 && std::fabs(g_fpTip.load()) > 0.12f;  // the grips hold him up now
        const bool back = sam && g_fpOn && g_fpRack && !g_fpDs2 && !holds && !tips && now - w.t < 0.25 && w.back[h];
        if (back && !behind[h]) g_fpTapAt[h] = now;
        behind[h] = back;
        XrSetPack(h, over, holds, back); XrSetLow(h, sam && g_fpOn && !holds && now - w.t < 0.25 && w.back[h]);
        if (XrPackAsked(h) && holds) { until[h] = now + 1.0; sent[h] = 0; }
        if (until[h] > 0) {
            uint8_t busy = 7;
            if (!holds) until[h] = 0;
            else if (FpRead(&busy, act + 0x284, 1) && !(busy & 7)) {  // as exe+0x28af76e does it: the package's number, then the slot (1 = back)
                InterlockedExchange64(reinterpret_cast<volatile LONG64*>(act + 0x2d0), LONG64(id) | LONG64(1) << 32);
                until[h] = 0; sent[h] = now; what[h] = id; Log("FPB %s hand let go over the shoulder: package %u to his back", h ? "right" : "left", id & 0x1fff);
            } else if (now > until[h]) { until[h] = 0; Log("FPB %s hand let go over the shoulder: Sam is busy (%u), nothing done", h ? "right" : "left", busy); }
        }
        if (sent[h] > 0 && (!ok || (at = slotOf(what[h])) != (6 | h) || now - sent[h] > 2.5)) { Log("FPB   that package after %.1f s: %s (place %u)", now - sent[h], !ok ? "unknown" : at == 1 ? "on his back" : at == (6 | h) ? "STILL IN THE HAND" : at ? "elsewhere on him" : "no longer on him", at); sent[h] = 0; }
    }
}
// The game's functions by number. exe+0x26a0fa0(controller) collects what the pad and the keys ask for this frame: one bit each at +0x48a0, how far at +0x4950.
// Its only caller (exe+0x26d3820) then makes held, pressed, released and the times of it and looks at the game's own locks. So a function added here is a real one.
typedef void(__fastcall* FnFpRaw)(uint8_t* ctrl);
static FnFpRaw o_fpRaw = nullptr;
static void __fastcall H_FpRaw(uint8_t* ctrl) {
    o_fpRaw(ctrl);
    const uint32_t want = XrFunc(); if (!ctrl || ctrl != g_fpCtrl.load()) return;
    if ((want & 1) || (*reinterpret_cast<uint32_t*>(ctrl + 0x48a0 + (239 / 32) * 4) >> (239 % 32) & 1)) g_fpReloadAsk = Now();
    if (!want) return;
    if (want & 16) for (int k = 233; k <= 238; ++k) { *reinterpret_cast<uint32_t*>(ctrl + 0x48a0 + (k / 32) * 4) &= ~(1u << (k % 32)); *reinterpret_cast<float*>(ctrl + 0x4950 + k * 4) = 0; }  // FP74: LeftSideAction to RightBrace, while the spray works
    static const int kFunc[4] = {239, 247, 272, 273};  // Reload, InventoryMenu, Vehicle_Booster, Vehicle_Jump
    for (int i = 0; i < 4; ++i) if (want >> i & 1) { const int k = kFunc[i]; *reinterpret_cast<uint32_t*>(ctrl + 0x48a0 + (k / 32) * 4) |= 1u << (k % 32); *reinterpret_cast<float*>(ctrl + 0x4950 + k * 4) = 1.0f; }
}
// The action prompts ("Activate Terminal" with its button): exe+0x3052e40(hud, dt) shows them. The list hangs on hud +0x80: eight of 0x40 bytes from +0x10 on.
// Of each: +0x14 what it is for (EDSActionIconType, 8 = InteractTerminal), +0x20 the button's function (242 = Access), +0x38 shown or not.
static std::atomic<double> g_fpBugAsk{-9.0}; static std::atomic<bool> g_fpBugEat{false};  // FP82: when a cryptobiote was last offered; 125 "Consume" (low health) instead of 126 "Pick Up", same button (measured 12-31)
typedef void(__fastcall* FnFpPrompt)(uint8_t* o, float dt);
static FnFpPrompt o_fpPrompt = nullptr;
static void __fastcall H_FpPrompt(uint8_t* o, float dt) {
    uint8_t *d = nullptr, b[8][0x40];
    if (FpRead(&d, o + 0x80, 8) && d && FpRead(b, d + 0x10, sizeof b)) {
        static uint32_t old[8] = {}; static int says = 0; bool term = false;
        for (int i = 0; i < 8; ++i) {
            uint32_t kind, func; memcpy(&kind, b[i] + 0x14, 4); memcpy(&func, b[i] + 0x20, 4); const bool shown = b[i][0x38] != 0;
            if (shown && kind == 8 && func == 242) term = true;
            if (shown && func == 243 && (kind == 68 || kind == 67)) XrSetSprayTo(kind == 68 ? 1 : 2);  // FP74: "Point Backwards" / "Point Forwards" (measured 12-30)
    if (shown && func == 243 && kind == 153) XrSetGripped();  // FP71: the BTs' hands have him (measured 12-30)
            if (shown) { if (func == 242 && (kind == 43 || kind == 125 || kind == 126)) { XrSetCollect(kind == 43 ? 1 : kind == 126 ? 2 : 3); if (kind != 43) { g_fpBugEat = kind == 125; g_fpBugAsk = Now(); } } else if (func == 242) g_fpAskAt[0] = Now(); else if (func == 243 && kind == 5) g_fpAskAt[1] = Now(); else if (func == 220) g_fpRoomBack = Now(); else if (func == 243 && kind == 203) g_fpLouAsk = Now(); else if (func == 261 && kind == 177) g_fpAskAt[2] = Now(); }
            const uint32_t is = shown ? kind << 12 | func : 0; if (is == old[i]) continue;
            if ((old[i] >> 12) == 43 || (old[i] >> 12) == 125 || (old[i] >> 12) == 126) { static int gone = 0; if (gone++ < 100) Log("FPB prompt %d: kind %u is gone", i, old[i] >> 12); }
            old[i] = is; if (shown && says++ < 200) Log("FPB prompt %d: kind %u, function %u", i, kind, func);
        }
        if (term) g_fpTermAt = Now();
    }
    o_fpPrompt(o, dt);
}
// FP67: prompts with a place, as in a private room: exe+0x3099e70(prompt, dt). What it is for at +0xf8: kind +0, function +4, place +0x10 (3 doubles). State +0x138: 0 not there, 2 the one looked at.
typedef void*(__fastcall* FnFpPlaced)(uint8_t* o, float x);
static FnFpPlaced o_fpPlaced = nullptr;
static void* __fastcall H_FpPlaced(uint8_t* o, float x) {
    uint8_t *d = nullptr, b[0x28]; int state = 0;
    if (FpRead(&state, o + 0x138, 4) && FpRead(&d, o + 0xf8, 8) && d && FpRead(b, d, sizeof b)) {
        FpRoomThing r; r.o = o; r.t = Now(); memcpy(&r.func, b + 4, 4); memcpy(r.p, b + 0x10, 24);
        {   // FP80: what other things with a place there are (crystals?): each kind, function and state once in a while
            uint32_t kind; memcpy(&kind, b, 4); static uint32_t seen[32] = {}; static double at[32] = {}; static int says = 0;
            const uint32_t is = kind << 14 | uint32_t(r.func & 0xfff) << 2 | uint32_t(state & 3); int k = -1;
            for (int i = 0; i < 32; ++i) { if (seen[i] == is) { k = i; break; } if (!seen[i] && k < 0) k = i; }
            if (k >= 0 && (seen[k] != is || r.t - at[k] > 20) && says < 300) { seen[k] = is; at[k] = r.t; ++says; Log("FPB prompt with a place: kind %u, function %d, state %d, at %.2f %.2f %.2f", kind, r.func, state, r.p[0], r.p[1], r.p[2]); }
        }
        if (r.func >= 292 && r.func <= 295) {
            g_fpRoomSeen = r.t;
            if (state != 2) return o_fpPlaced(o, x);
            AcquireSRWLockExclusive(&g_fpRoomLock); FpRoomThing* s = &g_fpRoomThings[0]; for (auto& q : g_fpRoomThings) { if (q.o == o) { s = &q; break; } if (q.t < s->t) s = &q; }
            *s = r; ReleaseSRWLockExclusive(&g_fpRoomLock);
        }
    }
    return o_fpPlaced(o, x);
}
static void FpRawInstall() {
    {   static const uint8_t head[15] = {0x57, 0x48, 0x81, 0xec, 0xa0, 0x00, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x70, 0xc5}; MH_STATUS q = MH_ERROR_NOT_EXECUTABLE;
        if (!memcmp(g_base + 0x3099e71, head, sizeof head) || !memcmp(g_base + 0x3099e70, head, sizeof head)) { q = MH_CreateHook(g_base + 0x3099e70, reinterpret_cast<void*>(&H_FpPlaced), reinterpret_cast<void**>(&o_fpPlaced)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x3099e70); }
        Log("FPB prompts with a place: hook %s", MH_StatusToString(q)); }
    {   static const uint8_t head[18] = {0x48, 0x8b, 0xc4, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xec, 0xc8, 0x00, 0x00, 0x00}; MH_STATUS q = MH_ERROR_NOT_EXECUTABLE;
        if (!memcmp(g_base + 0x3052e40, head, sizeof head)) { q = MH_CreateHook(g_base + 0x3052e40, reinterpret_cast<void*>(&H_FpPrompt), reinterpret_cast<void**>(&o_fpPrompt)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x3052e40); }
        Log("FPB action prompts: hook %s", MH_StatusToString(q)); }
    static const uint8_t code[20] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0xf9, 0x48, 0x8b, 0x49, 0x48, 0x48, 0x85, 0xc9, 0x0f, 0x84, 0xc0, 0x02};
    if (memcmp(g_base + 0x26a0fa0, code, sizeof code)) { Log("FPB functions of the game: its code is different, off"); return; }
    MH_STATUS s = MH_CreateHook(g_base + 0x26a0fa0, reinterpret_cast<void*>(&H_FpRaw), reinterpret_cast<void**>(&o_fpRaw));
    if (s == MH_OK) s = MH_EnableHook(g_base + 0x26a0fa0);
    Log("FPB functions of the game: hook %s", MH_StatusToString(s));
}
static void FpCollectInstall();  // fp_collect.inc
static void FpGrabInstall() {
    FpRawInstall(); FpCollectInstall();
    static const struct { uint32_t rva; uint8_t code[20]; } kCode[] = {
        {0x28ddd70, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x4c, 0x8b, 0x41, 0x50, 0x48, 0x8b, 0xd1, 0x49, 0x8b, 0x98, 0x40, 0x02, 0x00, 0x00}},
        {0x28b5f80, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0x8b, 0x49, 0x28, 0x8b, 0x91, 0x58, 0x53, 0x00, 0x00, 0x8b}},
        {0x2cd21d0, {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xf9, 0x48, 0x8b, 0xda, 0x48, 0x8d, 0x0d, 0x01}},
        {0x2698090, {0x4c, 0x8b, 0x81, 0x70, 0x53, 0x00, 0x00, 0x4d, 0x85, 0xc0, 0x74, 0x08, 0x48, 0x63, 0xc2, 0x49, 0x8b, 0x04, 0xc0, 0xc3}},
        {0x2c52010, {0x48, 0x8b, 0x41, 0x18, 0x48, 0x63, 0x49, 0x10, 0x4c, 0x8d, 0x04, 0xc8, 0x49, 0x3b, 0xc0, 0x74, 0x11, 0x48, 0x8b, 0x08}},
        {0x28dc980, {0x89, 0x54, 0x24, 0x08, 0x44, 0x88, 0x44, 0x24, 0x0c, 0x48, 0x8b, 0x44, 0x24, 0x08, 0x48, 0x89, 0x81, 0x20, 0x01, 0x00}},
    };
    for (const auto& c : kCode) if (memcmp(g_base + c.rva, c.code, sizeof c.code)) { Log("FPB packages by hand: the game's code is different at %x, off", c.rva); return; }
    MH_STATUS s = MH_CreateHook(g_base + 0x28ddd70, reinterpret_cast<void*>(&H_FpChoose), reinterpret_cast<void**>(&o_fpChoose));
    if (s == MH_OK) s = MH_EnableHook(g_base + 0x28ddd70);
    if (s != MH_OK) o_fpChoose = nullptr;
    Log("FPB packages by hand: hook %s, %s", MH_StatusToString(s), g_fpGrab ? "on" : "off");
}
