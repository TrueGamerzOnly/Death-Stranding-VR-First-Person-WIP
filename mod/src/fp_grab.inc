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

// FP84: exe+0x2c50950(who carries, slot, why, speed, 3 flags) lets go of what is in a slot (measured 12-31): why 0 and 1 = put down, 2 = thrown. Both ways Sam's own
// movement comes first: a throw ends there 0.5 s after the hand opened, always about 26 m/s, a put-down after 1.1 s. So a moving hand that opens calls it itself, at once.
typedef void*(__fastcall* FnFpRelease)(uint8_t* carrier, uint8_t slot, uint8_t why, const float* v, uint8_t a, uint8_t b, uint8_t c);
static FnFpRelease o_fpRelease = nullptr;
static std::atomic<uint8_t*> g_fpCarrier{nullptr};
static void* __fastcall H_FpRelease(uint8_t* carrier, uint8_t slot, uint8_t why, const float* v, uint8_t a, uint8_t b, uint8_t c) {  // only for the log
    float w[4] = {}; static std::atomic<int> says{0};
    if ((slot & ~1) == 6 && carrier == g_fpCarrier.load() && FpRead(w, v, 16) && says++ < 200) Log("FPB %s hand, the game lets go: why %u from %x, speed %.2f %.2f %.2f %.2f, flags %u %u %u", (slot & 1) ? "right" : "left", why, uint32_t(static_cast<uint8_t*>(_ReturnAddress()) - g_base), w[0], w[1], w[2], w[3], a, b, c);
    return o_fpRelease(carrier, slot, why, v, a, b, c);
}
// The game's push for a throw is a speed times the package's weight (exe+0x28670b0), so the weight is asked for the same way.
static float FpPackWeight(uint8_t* pack) {
    static const uint8_t kW[20] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0xd9, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x20, 0x48, 0x8b, 0x49, 0x28, 0xf6}, kO[20] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x4c, 0x8b, 0x89, 0xb8, 0xdf};
    static const bool ok = !memcmp(g_base + 0x2c5f5e0, kW, 20) && !memcmp(g_base + 0x2c5acc0, kO, 20);
    uint8_t *mgr = nullptr, *what = nullptr, *q = nullptr; uint32_t flags = 0; float w = 0;
    if (!ok || !FpRead(&mgr, g_base + 0x7bf4968, 8) || !mgr || !FpRead(&what, pack + 0x28, 8) || !what || !FpRead(&flags, pack + 0x204, 4)) return 0;
    q = reinterpret_cast<uint8_t*(__fastcall*)(uint8_t*, uint8_t*, uint8_t)>(g_base + 0x2c5acc0)(mgr, what, uint8_t(flags >> 5 & 1));
    if (q && FpRead(&q, q + 0x30, 8) && q && FpRead(&q, q + 0x20, 8) && FpRead(&q, q + 0x48, 8) && q && FpRead(&w, q + 0x54, 4) && w > 0) return w;
    w = reinterpret_cast<float(__fastcall*)(uint8_t*)>(g_base + 0x2c5f5e0)(pack); return w > 0 && w < 2000 ? w : 0;
}
// FP85: the spin of a thrown package. The game gives its new body the push and then no turn at all: exe+0x1c46420(body, rad/s about its own axes), called from
// exe+0x2c9bf9c. There the hand's own turn goes in. Hands: Sam's wrists, joints 38 and 9.
typedef void(__fastcall* FnFpSpin)(uint8_t* body, const float* w); static FnFpSpin o_fpSpin = nullptr;
static SRWLOCK g_fpSpinLock = SRWLOCK_INIT; static struct { float w[3] = {}; double t = -9; } g_fpSpin; static float g_fpWristTurn[2][3] = {};
static void __fastcall H_FpSpin(uint8_t* body, const float* w) {
    if (static_cast<uint8_t*>(_ReturnAddress()) == g_base + 0x2c9bfa1) {
        AcquireSRWLockExclusive(&g_fpSpinLock); const auto s = g_fpSpin; g_fpSpin.t = -9; ReleaseSRWLockExclusive(&g_fpSpinLock);
        if (Now() - s.t < 0.5) { alignas(16) const float to[4] = {s.w[0], s.w[1], s.w[2], 0}; static std::atomic<int> says{0}; if (says++ < 200) Log("FPB   it spins %.1f %.1f %.1f rad/s, %.3f s after the hand opened", to[0], to[1], to[2], Now() - s.t); o_fpSpin(body, to); return; }
    }
    o_fpSpin(body, w);
}
static void FpTurnTick(int h) {  // game thread, once a frame: the fastest turn of the wrist over 40 ms or more of the last 150
    struct Rec { double t; float ax[9]; }; static Rec ring[2][32]; static int n[2] = {};
    AcquireSRWLockShared(&g_fpHeadLock); const FpJointNow v = g_fpJoints[h ? 9 : 38]; ReleaseSRWLockShared(&g_fpHeadLock);
    float best[3] = {}, top = 0;
    if (v.moved && Now() - v.t < 0.1 && (!n[h] || v.t > ring[h][(n[h] - 1) & 31].t)) { auto& r = ring[h][n[h]++ & 31]; r.t = v.t; memcpy(r.ax, v.ax, 36); }
    for (int i = std::max(0, n[h] - 32); i < n[h]; ++i) for (int j = i + 1; j < n[h]; ++j) {
        const Rec &a = ring[h][i & 31], &b = ring[h][j & 31]; const double dt = b.t - a.t; if (Now() - a.t > 0.15 || dt < 0.04) continue;
        float w[3]; fparm::Spin(a.ax, b.ax, float(dt), w); const float s = std::sqrt(fparm::Dot(w, w)); if (s > top) { top = s; memcpy(best, w, 12); } break;
    }
    if (top > 12) for (float& x : best) x *= 12 / top;
    memcpy(g_fpWristTurn[h], best, 12);
}
static bool FpThrowNow(int h, const float* hand, uint8_t* pack, const double* palm) {
    float v[3]; memcpy(v, hand, 12);
    uint8_t* const carrier = g_fpCarrier.load(); const float s = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    AcquireSRWLockShared(&g_fpTouchLock); const FpTouchHold g = g_fpTouch[h]; ReleaseSRWLockShared(&g_fpTouchLock); const bool touched = Now() - g.seenAt < 0.1;
    if (!g_fpToss || !o_fpRelease || !carrier || !(s >= 1.0f || (touched && g.on && g.tested))) return false;  // held where touched: let go is let go, also slowly; otherwise Sam puts it down
    const float kg = FpPackWeight(pack); if (!(kg > 0)) return false;
    if (o_fpSpin) {  // held by a corner its middle goes round the hand: faster or slower than the hand itself
        const float* const w = g_fpWristTurn[h]; FpPlace is{}; float r[3], add[3], own[3]; if (touched) is = g.seen; else FpRead(&is, pack + 0x38, 60);
        for (int k = 0; k < 3; ++k) r[k] = std::clamp(float(is.p[k] - palm[k]), -1.0f, 1.0f);
        fparm::Cross(w, r, add); const float a = std::sqrt(fparm::Dot(add, add)), f = a > 2 ? 2 / a : 1; for (int k = 0; k < 3; ++k) v[k] += add[k] * f;
        for (int k = 0; k < 3; ++k) own[k] = fparm::Dot(w, is.a + k * 3);  // the game takes it about the package's own axes (measured 12-31)
        AcquireSRWLockExclusive(&g_fpSpinLock); memcpy(g_fpSpin.w, own, 12); g_fpSpin.t = Now(); ReleaseSRWLockExclusive(&g_fpSpinLock);
    }
    alignas(16) const float w[4] = {v[0] * kg, v[1] * kg, v[2] * kg, 0}; double at[3] = {}; if (touched) memcpy(at, g.seen.p, 24); else FpRead(at, pack + 0x38, 24);
    static int says = 0; if (says++ < 200) Log("FPB %s hand opened: thrown, %.1f m/s (%.2f %.2f %.2f), wrist %.1f %.1f %.1f rad/s, %.1f kg; the package is %.2f %.2f %.2f m from the hand%s", h ? "right" : "left", s, v[0], v[1], v[2], g_fpWristTurn[h][0], g_fpWristTurn[h][1], g_fpWristTurn[h][2], kg, at[0] - palm[0], at[1] - palm[1], at[2] - palm[2], touched ? "" : ", not seen lately");
    if (touched) { SIZE_T done = 0; WriteProcessMemory(GetCurrentProcess(), pack + 0x38, &g.seen, 60, &done); }  // it starts where it is seen, not in Sam's own grip
    o_fpRelease(carrier, uint8_t(6 | h), 2, w, 1, 0, 0); return true;
}
static SRWLOCK g_fpFlingLock = SRWLOCK_INIT; static struct { double p[3] = {}, t = -9; float v[3] = {}, top = 0; } g_fpFling;
// FP85: exe+0x2cb2a70(what is seen of a package, place) puts it there, each frame (its caller has it from Sam's hand as drawn). While a touched package is held, its place is
// the one it had against the hand when the hand closed on it. What is seen of a package hangs on its record at +0x148.
typedef void*(__fastcall* FnFpShowAt)(uint8_t* seen, const FpPlace* at); static FnFpShowAt o_fpShowAt = nullptr;
static std::atomic<uint8_t*> g_fpTouchVis[2]{};
static bool FpTouchNow(int h, const FpPlace& given, FpPlace& to) {
    using namespace fparm;
    AcquireSRWLockShared(&g_fpTouchLock); const FpTouchHold g = g_fpTouch[h]; ReleaseSRWLockShared(&g_fpTouchLock);
    if (!g.on || !g.tested || !g.s.n) return false;
    const FpTouchShot::J& j = g.s.j[0]; AcquireSRWLockShared(&g_fpHeadLock); const FpJointNow v = g_fpJoints[j.bone]; ReleaseSRWLockShared(&g_fpHeadLock);
    if (!v.moved || Now() - v.t > 0.25) return false;
    float back[9], d[3], rel[3], rot[9], o[3]; for (int a = 0; a < 3; ++a) { d[a] = float(g.s.pack.p[a] - j.p[a]); for (int c = 0; c < 3; ++c) back[a * 3 + c] = j.ax[c * 3 + a]; }
    Turn(d, back, rel); Mul(g.s.pack.a, back, rot); Mul(rot, v.ax, to.a); Turn(rel, v.ax, o);
    for (int k = 0; k < 3; ++k) to.p[k] = v.at[k] + v.to[k] + o[k];
    const float e = std::clamp(float(Now() - g.t) / 0.12f, 0.0f, 1.0f); if (e < 1) for (int k = 0; k < 3; ++k) to.p[k] = g.s.pack.p[k] + (to.p[k] - g.s.pack.p[k]) * e;  // from the ground to the hand, which moved on while Sam reached for it
    double q = 0; for (int k = 0; k < 3; ++k) q += (to.p[k] - given.p[k]) * (to.p[k] - given.p[k]);
    return q < 2.5 * 2.5;
}
static void* __fastcall H_FpShowAt(uint8_t* seen, const FpPlace* at) {
    if (g_fpOn && seen && at) for (int h = 0; h < 2; ++h) if (g_fpTouchVis[h].load() == seen) {
        alignas(16) FpPlace to; const bool mine = FpTouchNow(h, *at, to); if (!mine) to = *at;
        AcquireSRWLockExclusive(&g_fpTouchLock); g_fpTouch[h].seen = to; g_fpTouch[h].seenAt = Now(); ReleaseSRWLockExclusive(&g_fpTouchLock);
        return o_fpShowAt(seen, &to);
    }
    return o_fpShowAt(seen, at);
}
// The hand's speed when it opened: the fastest 40 ms or more of the last 150.
static bool FpHandSpeed(int h, const FpHandsWant& w, bool opened, float* best) {
    static struct { double p[3], t; } was[2][16] = {}; static int n[2] = {}; const bool fling = h == 1 && XrFlung() < 0.35;
    if (w.on[h] && w.t > was[h][(n[h] + 15) & 15].t) { auto& e = was[h][n[h]++ & 15]; n[h] &= 15; memcpy(e.p, w.palm[h], 24); e.t = w.t; }
    if (!opened && !fling) return false;
    float top = 0; best[0] = best[1] = best[2] = 0;
    for (const auto& a : was[h]) for (const auto& b : was[h]) {
        const double d = b.t - a.t; if (w.t - a.t > 0.15 || d < 0.04) continue;
        float v[3]; for (int k = 0; k < 3; ++k) v[k] = float((b.p[k] - a.p[k]) / d);
        const float s = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (s > top && s < 25) { top = s; memcpy(best, v, 12); }
    }
    if (fling) {  // FP84: the grenade leaves Sam later than the hand threw it: the fastest moment of the swing is kept for it
        AcquireSRWLockExclusive(&g_fpFlingLock);
        if (w.t - g_fpFling.t > 0.6) g_fpFling.top = 0;
        if (top > g_fpFling.top) { g_fpFling.top = top; memcpy(g_fpFling.v, best, 12); memcpy(g_fpFling.p, w.palm[1], 24); g_fpFling.t = w.t; }
        ReleaseSRWLockExclusive(&g_fpFlingLock);
    }
    return opened;
}

static uint8_t* FpChooseFor(uint8_t* req) {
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
    g_fpCarrier = carrier;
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
static uint8_t* __fastcall H_FpChoose(uint8_t* req) {
    uint8_t* const p = FpChooseFor(req); uint8_t* const base = FpPackages(); uint8_t side = 0; uint32_t id = 0;
    if (p && base && g_fpOn && p >= base && (p - base) % kFpPackageSize == 0 && FpRead(&side, req + 0x60, 1) && FpRead(&id, p + 0xd4, 4)) FpTouchSnap(side & 1, (id & 0x1fff) | 0x6000, p);
    return p;
}
// FP90: from hand to hand. The free hand closes at the package the other one holds: the game's own request (number, then slot 6 left, 7 right) moves it there.
static std::atomic<int> g_fpLabPack{-1}; static FpTouchShot g_fpPassShot[2]; static double g_fpPassAt[2] = {-9, -9};  // by the hand that gets it
static bool FpPassAsk(int h, uint32_t id, uint8_t* rec, uint8_t* act) {  // h: the hand that has it
    const int k = 1 - h; uint8_t* vis = nullptr; if (!FpRead(&vis, rec + 0x148, 8) || !vis) return false;
    FpTouchSnap(k, id, rec); FpTouchShot s; AcquireSRWLockShared(&g_fpTouchLock); s = g_fpTouchShot[k]; const FpTouchHold was = g_fpTouch[h]; ReleaseSRWLockShared(&g_fpTouchLock);
    if (Now() - was.seenAt < 0.1) s.pack = was.seen;  // where it is seen, not where Sam's own grip has it
    float size[3] = {}, to[3] = {}; const float gap = FpTouchGap(s, vis, size, to); static int says = 0;
    if (gap > 0.20f) { if (says++ < 100) Log("FPB %s hand closed, %.2f m from the package in the other hand: not at it", k ? "right" : "left", gap); return false; }
    uint8_t busy = 7; if (!FpRead(&busy, act + 0x284, 1)) return false;
    g_fpPassShot[k] = s; g_fpPassAt[k] = Now(); if (says++ < 100) Log("FPB package %u to the %s hand, %.2f m from it%s", id & 0x1fff, k ? "right" : "left", gap, busy & 7 ? ", Sam is busy, wait" : ""); return true;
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
            if (holds) what[h] = id; const bool passed = holds && now - g_fpPassAt[h] < 2.5 && g_fpPassShot[h].id == id; if (passed) Log("FPB   it is in the %s hand, %.2f s after it closed", h ? "right" : "left", now - g_fpPassAt[h]);
            AcquireSRWLockExclusive(&g_fpTouchLock); auto& g = g_fpTouch[h]; if (passed) g_fpTouchShot[h] = g_fpPassShot[h]; const auto s = g_fpTouchShot[h]; if (passed) g_fpPassAt[h] = -9;
            if (holds) { g = FpTouchHold{}; g.id = id; g.rec = base + size_t(id & 0x1fff) * kFpPackageSize; g.t = now; g.s = s; g.on = g_fpTouchOn && g_fpLeft != 1 && s.id == id && now - s.t < 3 && s.n; } else g = FpTouchHold{};
            ReleaseSRWLockExclusive(&g_fpTouchLock);
            if (holds && says < 300) { double q = 0; for (int k = 0; k < 3; ++k) q += (s.pack.p[k] - w.palm[h][k]) * (s.pack.p[k] - w.palm[h][k]); uint8_t* e[2] = {}, *vt[2] = {}; FpRead(&e[0], g.rec + 0x148, 8); FpRead(&vt[0], e[0], 8); Log("FPB   last offered %.2f s ago (%s), the hand is %.2f m from where it lay, thing at +148 %p type %llx", now - s.t, s.id == id ? "the same" : "ANOTHER", std::sqrt(q), e[0], (unsigned long long)(vt[0] - g_base)); }
        }
        { uint8_t* vis = nullptr; if (holds) FpRead(&vis, base + size_t(id & 0x1fff) * kFpPackageSize + 0x148, 8);
          AcquireSRWLockShared(&g_fpTouchLock); const FpTouchHold g = g_fpTouch[h]; ReleaseSRWLockShared(&g_fpTouchLock); bool on = g.on;
          if (vis && on && !g.tested) {  // only a hand that was at the package keeps it as it was touched; pulled from further away it lies in Sam's grip
              float size[3] = {}, to[3] = {}; const float gap = FpTouchGap(g.s, vis, size, to); const bool wait = gap > 8 && now - g.t < 1.0; on = !wait && gap <= 0.15f;  // the box comes a few frames after the package
              AcquireSRWLockExclusive(&g_fpTouchLock); g_fpTouch[h].tested = !wait; if (!wait) { g_fpTouch[h].on = on; if (on) for (int k = 0; k < 3; ++k) g_fpTouch[h].s.pack.p[k] -= to[k]; }  /* the last few cm: it comes to the hand */ ReleaseSRWLockExclusive(&g_fpTouchLock);
              static int told = 0; if (!wait && told++ < 200) Log("FPB   the hand was %.2f m from the box (%.2f x %.2f x %.2f m), the package %.2f %.2f %.2f from it, after %.2f s: %s", gap, size[0], size[1], size[2], g.s.pack.p[0] - g.s.j[0].p[0], g.s.pack.p[1] - g.s.j[0].p[1], g.s.pack.p[2] - g.s.j[0].p[2], now - g.t, on ? "held where touched" : "Sam's grip"); }
          g_fpTouchVis[h] = vis; }
        const bool over = holds && now - w.t < 0.25 && w.on[h] && w.over[h];
        if (over && !armed[h]) g_fpTapAt[h] = now;  // a short buzz: let go here and it goes to his back
        armed[h] = over;
        const bool tips = now - g_fpTipAt.load() < 0.25 && std::fabs(g_fpTip.load()) > 0.12f;  // the grips hold him up now
        const bool back = sam && g_fpOn && g_fpRack && !g_fpDs2 && !holds && !tips && now - w.t < 0.25 && w.back[h];
        if (back && !behind[h]) g_fpTapAt[h] = now;
        behind[h] = back;
        FpTurnTick(h);
        { float v[3]; if (FpHandSpeed(h, w, XrPackLet(h), v) && holds && !w.over[h]) FpThrowNow(h, v, base + size_t(id & 0x1fff) * kFpPackageSize, w.palm[h]); }
        if (!h) XrSetToss(ok && o_fpRelease && g_fpToss);
        XrSetPack(h, over, holds, back); XrSetLow(h, sam && g_fpOn && !holds && now - w.t < 0.25 && w.back[h]);
        {   // FP90
            static double asks[2] = {}, sentTo[2] = {}; const int k = 1 - h; uint8_t* rec = base ? base + size_t(id & 0x1fff) * kFpPackageSize : nullptr; const bool shut = XrPackShut(k); int lab = -1;
            if (shut && holds && !held[k] && FpPassAsk(h, id, rec, act)) asks[h] = now;
            if (holds && (lab = g_fpLabPack.exchange(-1)) >= 0) { InterlockedExchange64(reinterpret_cast<volatile LONG64*>(act + 0x2d0), LONG64(id) | LONG64(lab) << 32); Log("LAB package %u asked to slot %d", id & 0x1fff, lab); }
            if (asks[h] > 0) {
                uint8_t busy = 7; if (!holds || now - asks[h] > 2.0) { if (holds) Log("FPB   the package stays in the %s hand", h ? "right" : "left"); asks[h] = sentTo[h] = 0; if (holds) g_fpPassAt[k] = -9; }
                else if (now - sentTo[h] > 0.6 && FpRead(&busy, act + 0x284, 1) && !(busy & 7)) { InterlockedExchange64(reinterpret_cast<volatile LONG64*>(act + 0x2d0), LONG64(id) | LONG64(6 | k) << 32); sentTo[h] = now; }
            }
            XrSetPass(h, asks[h] > 0);
        }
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
static void FpGearInstall(); static void FpCollectInstall();  // fp_collect.inc
static void FpGrabInstall() {
    FpRawInstall(); FpCollectInstall(); FpGearInstall();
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
    static const uint8_t rel[24] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}; MH_STATUS r = MH_ERROR_NOT_EXECUTABLE;
    if (!memcmp(g_base + 0x2c50950, rel, sizeof rel)) { r = MH_CreateHook(g_base + 0x2c50950, reinterpret_cast<void*>(&H_FpRelease), reinterpret_cast<void**>(&o_fpRelease)); if (r == MH_OK) r = MH_EnableHook(g_base + 0x2c50950); }
    if (r != MH_OK) o_fpRelease = nullptr;
    {   static const uint8_t sho[11] = {0x40, 0x56, 0x41, 0x57, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00}; MH_STATUS q = MH_ERROR_NOT_EXECUTABLE;
        if (!memcmp(g_base + 0x2cb2a70, sho, sizeof sho)) { q = MH_CreateHook(g_base + 0x2cb2a70, reinterpret_cast<void*>(&H_FpShowAt), reinterpret_cast<void**>(&o_fpShowAt)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x2cb2a70); }
        static const uint8_t spn[17] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x50, 0x80, 0xb9, 0xdb, 0, 0, 0, 0}, cal[5] = {0xe8, 0x7f, 0xa4, 0xfa, 0xfe}; MH_STATUS u = MH_ERROR_NOT_EXECUTABLE;
        if (!memcmp(g_base + 0x1c46420, spn, sizeof spn) && !memcmp(g_base + 0x2c9bf9c, cal, sizeof cal)) { u = MH_CreateHook(g_base + 0x1c46420, reinterpret_cast<void*>(&H_FpSpin), reinterpret_cast<void**>(&o_fpSpin)); if (u == MH_OK) u = MH_EnableHook(g_base + 0x1c46420); if (u != MH_OK) o_fpSpin = nullptr; }
        Log("FPB spin of thrown packages: hook %s", MH_StatusToString(u));
        Log("FPB packages held where touched: hook %s, %s", MH_StatusToString(q), g_fpTouchOn ? "on" : "off"); }
    Log("FPB packages thrown by hand: hook %s, %s", MH_StatusToString(r), g_fpToss ? "on" : "off");
    Log("FPB packages by hand: hook %s, %s", MH_StatusToString(s), g_fpGrab ? "on" : "off");
}
