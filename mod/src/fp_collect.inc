// FP82: the crystal or plant itself in the hand. The game keeps what grows near Sam in one manager (exe+0x7bf5f68, read 12-31): how many slots at +0x31310, pointers to them from
// +0x31320. A slot: +0x10 its entry (type +0x12, place +0x20), +0x20 and +0x28 its meshes: StaticMeshInstance (vtable exe+0x3bbcf28) with place and axes at +0x20, and what is
// written there is drawn there. The hand that closes on it (ds2pad.h Collect) gets it, smaller; the game takes it away when it is collected; let go of before: back where it grew.
struct FpGrown { uint8_t *slot = nullptr, *entry = nullptr, *mesh[2] = {}; FpPlace own[2]; int type = 0; double t = 0, seen = 0, gone = 0, put[3] = {}; bool away = false; };  // away: put away behind the back, there it stays, put = from Sam;  // seen: the hand had it last; gone: the game took it then
static bool FpGrownMesh(uint8_t* m) { uint8_t* vt = nullptr; return m && FpRead(&vt, m, 8) && vt == g_base + 0x3bbcf28; }
// FP90: exe+0x1e0b020(mesh, place) is how the game itself moves one: the place, and the box that says whether it is in the picture (exe+0x1c82920). With only the place written it
// was left out of the picture as long as the spot where it grew was out of view (simulator 01-01: a crystal right under Sam, hand in view, never showed).
static void FpGrownPut(uint8_t* mesh, const FpPlace& at) {
    static const uint8_t code[10] = {0x48, 0x8b, 0x05, 0x03, 0x60, 0x15, 0x03, 0x48, 0x33, 0xc4}; static const bool ok = !memcmp(g_base + 0x1e0b026, code, sizeof code);  // from its 7th byte on: the first ones are the hook of fp_gear.inc (spray mist)
    static bool told = false; if (!told) { told = true; Log("FPB what grows is moved %s", ok ? "by the game's own function" : "by its place only: the game's code is different"); }
    if (ok) { alignas(32) FpPlace p = at; reinterpret_cast<void(__fastcall*)(uint8_t*, const FpPlace*)>(g_base + 0x1e0b020)(mesh, &p); } else memcpy(mesh + 0x20, &at, 60);
}
static bool FpGrownStill(const FpGrown& g) {  // the game may take it away at any time
    uint8_t *e = nullptr, *m[2] = {}; if (!FpRead(&e, g.slot + 0x10, 8) || e != g.entry || !FpRead(m, g.slot + 0x20, 16)) return false;
    for (int i = 0; i < 2; ++i) if (g.mesh[i] && (m[i] != g.mesh[i] || !FpGrownMesh(m[i]))) return false;
    return true;
}
static bool FpGrownFind(const double* at, FpGrown& g) {
    uint8_t *mg = nullptr, *slots[64] = {}; int n = 0;
    if (!FpRead(&mg, g_base + 0x7bf5f68, 8) || !mg || !FpRead(&n, mg + 0x31310, 4) || n <= 0 || n > 64 || !FpRead(slots, mg + 0x31320, size_t(n) * 8)) return false;
    double best = 3.0;
    for (int i = 0; i < n; ++i) {
        uint8_t *e = nullptr, *m[2] = {}, type = 0; double p[3];
        if (!slots[i] || !FpRead(&e, slots[i] + 0x10, 8) || !e || !FpRead(&type, e + 0x12, 1) || !(type <= 3 || (type >= 14 && type <= 19)) || !FpRead(p, e + 0x20, 24) || !FpRead(m, slots[i] + 0x20, 16)) continue;
        const double d = std::hypot(p[0] - at[0], p[1] - at[1]); if (!(d < best) || std::fabs(p[2] - at[2]) > 3 || !FpGrownMesh(m[0])) continue;
        FpGrown f; f.slot = slots[i]; f.entry = e; f.type = type; f.mesh[0] = m[0]; if (type != 3 && FpGrownMesh(m[1])) f.mesh[1] = m[1];
        bool ok = true; for (int k = 0; k < 2; ++k) if (f.mesh[k]) ok = ok && FpRead(&f.own[k], f.mesh[k] + 0x20, 60) && std::fabs(f.own[k].p[0] - p[0]) < 1.5 && std::fabs(f.own[k].p[1] - p[1]) < 1.5;
        if (ok) { best = d; g = f; }
    }
    return g.slot != nullptr;
}
// The hand as things lie in it: right, along the fingers, out on the thumb's side.
static bool FpFist(const FpHandsWant& w, int h, float* to) {
    const float* f = w.fingers[h]; float up[3], d = 0; for (int k = 0; k < 3; ++k) d += w.thumb[h][k] * f[k]; for (int k = 0; k < 3; ++k) up[k] = w.thumb[h][k] - d * f[k];
    const float n = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]); if (!(n > 0.1f)) return false; for (float& x : up) x /= n;
    const float r[9] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0], f[0], f[1], f[2], up[0], up[1], up[2]}; memcpy(to, r, 36); return true;
}
// Cryptobiotes: 48 entities (DSCryptobiosisEntity, vtable exe+0x3dec358), all made when the world is loaded; place +0xc8, state +0x380: the third byte is set when the game has
// taken it, 1.2 s after the button went down (measured 12-31). It takes the one nearest to Sam: that one is in the hand until then. Let go of before: it swims off.
static std::atomic<uint8_t*> g_fpBugs[256]{}; static std::atomic<uint32_t> g_fpBugN{0};
typedef uint8_t*(__fastcall* FnFpBugNew)(uint8_t* e); static FnFpBugNew o_fpBugNew = nullptr;
static uint8_t* __fastcall H_FpBugNew(uint8_t* e) {
    uint8_t* r = o_fpBugNew(e); for (auto& b : g_fpBugs) if (b.load() == e) return r;
    g_fpBugs[g_fpBugN.fetch_add(1) % 256] = e; return r;
}
static void FpCollectInstall() {
    static const uint8_t code[18] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xf1}; MH_STATUS q = MH_ERROR_NOT_EXECUTABLE;
    if (!memcmp(g_base + 0x2d7a860, code, sizeof code)) { q = MH_CreateHook(g_base + 0x2d7a860, reinterpret_cast<void*>(&H_FpBugNew), reinterpret_cast<void**>(&o_fpBugNew)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x2d7a860); }
    Log("FPB cryptobiotes in the hand: hook %s", MH_StatusToString(q));
}
static bool FpBugAt(uint8_t* e, FpPlace* p, uint32_t* state) { uint8_t* vt = nullptr; return e && FpRead(&vt, e, 8) && vt == g_base + 0x3dec358 && FpRead(p, e + 0xc8, 60) && FpRead(state, e + 0x380, 4) && std::isfinite(p->p[0]); }
// A nest (slot of type 4 to 7) takes off when its time at +0xf8 is up (seconds, counted down from Sam's arrival by exe+0x2d8cdc0, read 12-31), 2 to 3 s; its offer goes with it.
// While one of them is in the fist on its way to the mouth, that time does not run out.
static void FpNestWaits(const double* at) {
    uint8_t *mg = nullptr, *slots[64] = {}; int n = 0; static double said = -99;
    if (!FpRead(&mg, g_base + 0x7bf5f68, 8) || !mg || !FpRead(&n, mg + 0x31310, 4) || n <= 0 || n > 64 || !FpRead(slots, mg + 0x31320, size_t(n) * 8)) return;
    for (int i = 0; i < n; ++i) {
        uint8_t *e = nullptr, type = 0; double p[3]; float left = 0;
        if (!slots[i] || !FpRead(&e, slots[i] + 0x10, 8) || !e || !FpRead(&type, e + 0x12, 1) || type < 4 || type > 7 || !FpRead(p, e + 0x20, 24) || std::hypot(p[0] - at[0], p[1] - at[1]) > 5 || !FpRead(&left, slots[i] + 0xf8, 4)) continue;
        if (left > 0 && left < 0.7f) { left = 0.7f; memcpy(slots[i] + 0xf8, &left, 4); if (Now() - said > 10) { said = Now(); Log("FPB   the nest waits for the one in the hand"); } }
    }
}
static void FpBugTick(uint8_t* sam, int bits) {  // game thread, once per frame
    static struct { uint8_t* e = nullptr; FpPlace from; double t = 0, seen = 0, put[3] = {}; bool away = false, gone[256] = {}; } g[2]; static double until[2] = {}, stay = 0, nest[3] = {}; static bool done[2] = {}; static int says = 0; const double now = Now();
    double him[3] = {}; bool seen_ = false; const bool him_ = sam && FpSamPos(him, &seen_); if (him_ && now < stay) FpNestWaits(nest);  // one was taken: time for the next grab
    auto mark = [&](bool* gone) { for (int i = 0; i < 256; ++i) { FpPlace o; uint32_t s = 0; gone[i] = FpBugAt(g_fpBugs[i].load(), &o, &s) && (s & 0x10000); } };
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    for (int h = 0; h < 2; ++h) {
        auto& q = g[h]; const bool on = sam && (bits >> (h + 4) & 1); FpPlace p; uint32_t st = 0;
        if (!on) done[h] = false;
        if (auto& z = g[1 - h]; on && !q.e && !done[h] && z.e && !z.away && !(bits >> (5 - h) & 1)) {  // FP90: from hand to hand
            if (FpBugAt(z.e, &p, &st) && !(st & 0x10000)) { q.e = z.e; q.from = p; memcpy(q.gone, z.gone, sizeof q.gone); q.away = false; q.t = q.seen = now; z.e = nullptr; if (says++ < 200) Log("FPB   the cryptobiote goes to the %s hand", h ? "right" : "left"); }
        }
        if (!q.e) {
            double at[3]; bool shown = false; if (!on || done[h] || now < until[h] || now - g_fpBugAsk.load() > 0.7 || !FpSamPos(at, &shown)) continue;
            double best = 3.0; int near_ = 0;
            for (auto& b : g_fpBugs) { uint8_t* e = b.load(); if (!FpBugAt(e, &p, &st) || (st & 0x10000) || e == g[1 - h].e) continue; const double d = std::hypot(p.p[0] - at[0], p.p[1] - at[1]); if (!(d < 3.0) || std::fabs(p.p[2] - at[2] - 1) > 2.5) continue; ++near_; if (d < best) { best = d; q.e = e; q.from = p; } }
            if (!q.e) { until[h] = now + 0.5; if (says++ < 200) Log("FPB %s hand: no cryptobiote near (%u known)", h ? "right" : "left", g_fpBugN.load()); continue; }
            mark(q.gone); q.away = false; q.t = q.seen = now; if (says++ < 200) Log("FPB %s hand has a cryptobiote, it was %.2f m from Sam (%d near)", h ? "right" : "left", best, near_);
        }
        if (!FpBugAt(q.e, &p, &st) || (st & 0x10000)) {
            auto& z = g[1 - h]; stay = now + 3; memcpy(nest, q.from.p, 24);
            if (on && z.e && !(bits >> (h + 6) & 5) && (bits >> (7 - h) & 5)) {  // the other hand put one away or ate one and the game took this hand's: this hand gets that one
                q.e = z.e; z.e = nullptr; done[1 - h] = true; mark(q.gone); if (says++ < 200) Log("FPB   the game took the other hand's: they change hands"); continue;
            }
            done[h] = true; mark(z.gone); if (says++ < 200) Log("FPB   the game took it, %.2f s after the grab", now - q.t); q.e = nullptr; continue; }
        if (on) q.seen = now;
        // The game picks one itself, and when they have moved about it may be a neighbour: then the one in the hand is gone all the same, it takes the neighbour's place at the nest.
        bool other = false;
        for (int i = 0; i < 256 && !other; ++i) {
            uint8_t* e = g_fpBugs[i].load(); FpPlace o; uint32_t s = 0; if (!e || e == q.e || e == g[1 - h].e || !FpBugAt(e, &o, &s)) continue;
            if (!(s & 0x10000)) { q.gone[i] = false; continue; }
            if (q.gone[i] || std::hypot(o.p[0] - q.from.p[0], o.p[1] - q.from.p[1]) > 6 || !g_sigs[S_FPSETXF].at) continue;
            struct alignas(32) { double p[3]; float a[9]; float pad[7]; } r{}; memcpy(r.p, o.p, 24); memcpy(r.a, q.from.a, 36);
            reinterpret_cast<void(__fastcall*)(uint8_t*, const void*)>(g_sigs[S_FPSETXF].at)(q.e, &r);
            if (says++ < 200) Log("FPB   the game took its neighbour, %.2f s after the grab: they change places", now - q.t);
            other = true;
        }
        if (other) { done[h] = true; mark(g[1 - h].gone); stay = now + 3; memcpy(nest, q.from.p, 24); q.e = nullptr; until[h] = now + 0.1; continue; }
        if (on) FpNestWaits(q.from.p);
        if (now - q.seen > 0.2 || now - q.t > 24) {
            if (says++ < 200) { Log("FPB   it gets away, %.2f s after the grab", now - q.t); for (auto& b : g_fpBugs) { FpPlace o; uint32_t s = 0; uint8_t* e = b.load(); if (FpBugAt(e, &o, &s) && (s & 0x10000) && std::hypot(o.p[0] - p.p[0], o.p[1] - p.p[1]) < 4) { Log("FPB   (another one is taken here)"); break; } } }
            until[h] = now + 0.5; done[h] = true; q.e = nullptr; continue;
        }
        if (him_ && !q.away && (bits >> (h + 6) & 1)) { q.away = true; for (int k = 0; k < 3; ++k) q.put[k] = p.p[k] - him[k]; }
        if (q.away) {
            struct alignas(32) { double p[3]; float a[9]; float pad[7]; } r{}; memcpy(r.a, p.a, 36); for (int k = 0; k < 3; ++k) r.p[k] = him[k] + q.put[k];
            if (him_ && g_sigs[S_FPSETXF].at) reinterpret_cast<void(__fastcall*)(uint8_t*, const void*)>(g_sigs[S_FPSETXF].at)(q.e, &r); continue;
        }
        float to[9]; if (!w.on[h] || now - w.t > 0.25 || !g_sigs[S_FPSETXF].at || !FpFist(w, h, to)) continue;
        float e = float(std::clamp((now - q.t) / 0.18, 0.0, 1.0)); e = e * e * (3 - 2 * e);
        const float lie[9] = {to[3], to[4], to[5], to[6], to[7], to[8], to[0], to[1], to[2]};  // its head out on the thumb's side
        struct alignas(32) { double p[3]; float a[9]; float pad[7]; } r{}; fparm::Mix(q.from.a, lie, e, r.a); for (int k = 0; k < 3; ++k) r.p[k] = q.from.p[k] + (w.palm[h][k] + to[6 + k] * 0.03f - q.from.p[k]) * e;
        reinterpret_cast<void(__fastcall*)(uint8_t*, const void*)>(g_sigs[S_FPSETXF].at)(q.e, &r);
    }
}
static void FpGrownTick(uint8_t* sam) {  // game thread, once per frame
    FpBugTick(sam, sam ? XrCollects() : 0);
    static FpGrown g[2]; static bool was[2] = {}; static int says = 0; const int bits = sam ? XrCollects() : 0; const double now = Now();
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    for (int h = 0; h < 2; ++h) {
        FpGrown& q = g[h]; const bool on = bits >> h & 1, took = bits >> (h + 2) & 1, rise = on && !was[h]; was[h] = on; XrSetLeaf(h, q.slot && q.type == 3 && !q.gone);
        if (FpGrown& z = g[1 - h]; rise && !q.slot && z.slot && !z.gone && !z.away && !(bits >> (1 - h) & 1)) { q = z; q.seen = now; z = FpGrown{}; XrSetLeaf(h, q.type == 3); if (says++ < 200) Log("FPB   the plant goes to the %s hand", h ? "right" : "left"); }  // FP90
        if (!q.slot) {
            double at[3]; bool shown = false; if (!rise || !FpSamPos(at, &shown)) continue;
            FpGrown f; if (!FpGrownFind(at, f) || f.slot == g[1 - h].slot) { if (says++ < 200) Log("FPB %s hand: nothing found that grows here", h ? "right" : "left"); continue; }
            q = f; q.t = q.seen = now; if (says++ < 200) Log("FPB %s hand has what grows here: type %d, %d mesh(es)", h ? "right" : "left", q.type, q.mesh[1] ? 2 : 1); XrSetLeaf(h, q.type == 3);
        }
        if (!FpGrownStill(q)) { if (says++ < 200) Log("FPB   the game took it away, %.2f s after the grab", now - q.t); q = FpGrown{}; continue; }
        if (on) q.seen = now; if (took && !q.gone) q.gone = now;
        // The hands are away for a moment now and then: only after 0.2 s it is let go of. A plant loses its pods 0.8 s after it was taken (measured) and stands where it grew again.
        if (q.type == 3 && q.gone ? now - q.gone > 0.9 : !took && now - q.seen > 0.2) { for (int i = 0; i < 2; ++i) if (q.mesh[i]) FpGrownPut(q.mesh[i], q.own[i]); if (says++ < 200) Log("FPB   put back where it grew, %.2f s after the grab", now - q.t); q = FpGrown{}; continue; }
        {   // put away: it stays where it was put, on his back
            double him[3]; bool shown = false; FpPlace r;
            if ((q.away || (bits >> (h + 6) & 1)) && FpSamPos(him, &shown) && FpRead(&r, q.mesh[0] + 0x20, 60)) {
                if (!q.away) { q.away = true; for (int k = 0; k < 3; ++k) q.put[k] = r.p[k] - him[k]; }
                for (int k = 0; k < 3; ++k) r.p[k] = him[k] + q.put[k]; FpGrownPut(q.mesh[0], r); continue;
            }
        }
        if (!w.on[h] || now - w.t > 0.25) continue;
        // in the fist: its stem out on the thumb's side
        float to[9]; if (!FpFist(w, h, to)) continue; const float* const up = to + 6;
        const int t = q.type >= 17 ? q.type - 17 : q.type >= 14 ? q.type - 14 : q.type; static const float kSize[4] = {0.45f, 0.32f, 0.22f, 0.28f}, kStem[4] = {0.05f, 0.05f, 0.05f, 0.08f};  // small, medium, large crystal, sandalweed
        float e = float(std::clamp((now - q.t) / 0.22, 0.0, 1.0)); e = e * e * (3 - 2 * e);
        for (int i = 0; i < 2; ++i) if (q.mesh[i]) {
            FpPlace r; const FpPlace& o = q.own[i]; float turned[9], own[9], len[3];
            for (int x = 0; x < 3; ++x) { len[x] = std::sqrt(o.a[x * 3] * o.a[x * 3] + o.a[x * 3 + 1] * o.a[x * 3 + 1] + o.a[x * 3 + 2] * o.a[x * 3 + 2]); for (int k = 0; k < 3; ++k) own[x * 3 + k] = len[x] > 1e-4f ? o.a[x * 3 + k] / len[x] : to[x * 3 + k]; }
            fparm::Mix(own, to, e, turned); const float s = 1 + (kSize[t] - 1) * e;
            for (int x = 0; x < 9; ++x) r.a[x] = turned[x] * len[x / 3] * s;
            for (int k = 0; k < 3; ++k) r.p[k] = o.p[k] + (w.palm[h][k] - up[k] * kStem[t] - o.p[k]) * e;
            FpGrownPut(q.mesh[i], r);
        }
    }
}