// FP86: hats and glasses taken off by hand, the hood by hand. What Sam wears lies in his holder [Sam+0x54c8]: 64 slots of 0x40 from +0x37f0 on, each +8 there or not, +9 its
// kind (the game's equipment list), +0x26 worn or not (read 12-31 in exe+0x27db6c0, measured in the game). The game wears and takes off by lists of kinds that this function
// works through: exe+0x26b48e0(system, kind) puts a kind on the one, exe+0x26b5350(system, kind) on the other; both lock.
struct FpWorn { uint8_t kind = 0; bool there = false, on = false; };
static bool FpWornRead(uint8_t* hold, FpWorn* w) {
    uint8_t b[0x1000]; if (!hold || !FpRead(b, hold + 0x37f0, sizeof b)) return false;
    for (int i = 0; i < 64; ++i) { const uint8_t* s = b + i * 0x40; w[i].there = s[8] != 0; w[i].kind = s[9]; w[i].on = s[0x26] != 0; }
    return true;
}
// 0 glasses, 1 hats, -1 neither. By the game's own table of what cannot be worn together (exe+0x27dd038): 0x31 to 0x34 have no names there. The otter hood (0x0c) is a hood: it goes up and down by hand like the other one.
static int FpGearCat(int kind) { switch (kind) { case 0x0d: case 0x0e: case 0x33: case 0x34: return 0; case 0x0f: case 0x24: case 0x31: case 0x32: return 1; } return -1; }
static bool g_fpWearOk = false; static std::atomic<int> g_fpLabWear{0}, g_fpLabHood{-1}, g_fpLabRain{0};  // lab: fpwear kind, -kind takes it off; fphood 1 / 0; fprain 1: the hood thinks it rains
static bool FpWear(int kind, bool on) {
    uint8_t* sys = nullptr; if (!g_fpWearOk || !FpRead(&sys, g_base + 0x7be7980, 8) || !sys) return false;
    reinterpret_cast<void(__fastcall*)(uint8_t*, uint8_t)>(g_base + (on ? 0x26b48e0 : 0x26b5350))(sys, uint8_t(kind)); return true;
}
// The hood: exe+0x28125a0(holder, dt) decides once a frame. +0x4c7d bit 0x10 asks for it whatever the weather; +0x4c7a bit 1 = up, +0x4c7c bit 0x20 = for the rain. Asked for
// only inside that call: rain, shelters and scenes go on deciding as the game does, so it cannot be pulled down in the rain.
static std::atomic<bool> g_fpHoodAsk{false}, g_fpHoodOk{false}; static std::atomic<int> g_fpHoodNow{0}; static std::atomic<uint8_t*> g_fpHold{nullptr};
typedef void(__fastcall* FnFpHood)(uint8_t* hold, float dt); static FnFpHood o_fpHood = nullptr;
static void __fastcall H_FpHood(uint8_t* hold, float dt) {
    const bool his = hold && hold == g_fpHold.load(), mine = his && g_fpHoodAsk.load() && !(hold[0x4c7d] & 0x10);
    float* wet = nullptr; float was_ = 0; uint8_t *sam = nullptr, *st_ = nullptr;
    if (his && g_fpLabRain.load() && FpRead(&sam, hold + 0x60, 8) && FpRead(&st_, sam + 0x54c0, 8) && st_) { wet = reinterpret_cast<float*>(st_ + 0x4394); was_ = *wet; *wet = -1; }
    if (mine) hold[0x4c7d] |= 0x10;
    o_fpHood(hold, dt);
    if (mine) hold[0x4c7d] &= uint8_t(~0x10);
    if (wet) *wet = was_;
    if (his) {
        int st = 0; memcpy(&st, hold + 0x4970, 4); const int now = (hold[0x4c7a] & 1) | (hold[0x4c7c] & 0x20 ? 2 : 0) | st << 8; g_fpHoodNow = now;
        static int was = -1, says = 0; if (now != was && says++ < 300) Log("FPB hood: %s, step %d, by hand %d, rain %d", now & 1 ? "up" : "down", st, g_fpHoodAsk.load() ? 1 : 0, now >> 1 & 1); was = now;
    }
}
// What is in the hands. While a piece is held the game goes on having Sam wear it, so it is drawn; only its place is the hand's.
struct FpGearHeld { int hand = -1; uint32_t n = 0; bool fresh = false; };  // n: which grab this is; fresh: it came from behind the back, held by the middle
static SRWLOCK g_fpGearLock = SRWLOCK_INIT; static FpGearHeld g_fpGearHeld[2];  // glasses, hat
static bool FpGearPlace(FpHat* h, int cat, const FpHeadMove& m, FpPlace& to) {
    AcquireSRWLockShared(&g_fpGearLock); const FpGearHeld g = g_fpGearHeld[cat]; ReleaseSRWLockShared(&g_fpGearLock); if (g.hand < 0) return false;
    FpHandsWant w = FpHandsSam(); FpMirror mir; if (FpMirrorNow(&mir)) { FpMirV(mir.n, w.fingers[g.hand]); FpMirV(mir.n, w.thumb[g.hand]); FpMirP(mir, w.eye); }
    float f[9]; const bool ok = w.on[g.hand] && Now() - w.t < 0.25 && FpFist(w, g.hand, f); const double* const p = w.palm[g.hand];
    if (h->heldN != g.n) {
        if (!ok) return false;
        FpPlace at = to; if (g.fresh) {  // the front to where the fingers point, the top to the thumb, its middle a little out of the fist
            float head[9], d[9]; memcpy(head + 3, m.f, 12); memcpy(head + 6, m.u, 12); for (int k = 0; k < 3; ++k) head[k] = m.f[(k + 1) % 3] * m.u[(k + 2) % 3] - m.f[(k + 2) % 3] * m.u[(k + 1) % 3];
            FpMulT3(head, f, d); FpMul3(to.a, d, at.a); float v[3];
            for (int k = 0; k < 3; ++k) v[k] = float(to.p[k] - w.eye[k]) - (cat ? m.u[k] * 0.12f - m.f[k] * 0.07f : m.f[k] * 0.02f);
            for (int k = 0; k < 3; ++k) at.p[k] = p[k] + f[3 + k] * 0.07f + v[0] * d[k] + v[1] * d[3 + k] + v[2] * d[6 + k];
        }
        for (int r = 0; r < 3; ++r) { double s = 0; for (int k = 0; k < 3; ++k) s += (at.p[k] - p[k]) * f[r * 3 + k]; h->rel.p[r] = s; for (int c = 0; c < 3; ++c) h->rel.a[r * 3 + c] = at.a[r * 3] * f[c * 3] + at.a[r * 3 + 1] * f[c * 3 + 1] + at.a[r * 3 + 2] * f[c * 3 + 2]; }
        h->heldN = g.n;
    }
    if (!ok) return true;  // the hand is away for a moment
    FpMul3(h->rel.a, f, to.a); for (int k = 0; k < 3; ++k) to.p[k] = p[k] + h->rel.p[0] * f[k] + h->rel.p[1] * f[3 + k] + h->rel.p[2] * f[6 + k];
    return true;
}
static int g_fpGearBag = -1;  // [FirstPerson] WearPutAway: the last three kinds put away behind the back, the newest in the lowest byte
static void FpBagTake(int kind) { int o = 0, n = 0; for (int i = 0; i < 3; ++i) { const int k = g_fpGearBag >> (i * 8) & 255; if (k && k != kind) o |= k << (n++ * 8); } g_fpGearBag = o; }
static void FpBagPut(int kind) { FpBagTake(kind); g_fpGearBag = (g_fpGearBag << 8 | kind) & 0xffffff; }
static void FpGearTick(uint8_t* sam) {  // game thread, once per frame
    uint8_t* hold = nullptr; if (!sam || !FpRead(&hold, sam + 0x54c8, 8)) hold = nullptr;
    if (g_fpHold.exchange(hold) != hold) g_fpHoodAsk = false;
    if (g_fpGearBag < 0) g_fpGearBag = IniInt(L"FirstPerson", L"WearPutAway", 0) & 0xffffff;
    static struct { int kind = 0, cat = 0; bool from = false; double t = 0, end = 0; } q[2]; static uint32_t n = 0; static int says = 0; const double now = Now();
    FpWorn w[64];
    if (!hold || !FpWornRead(hold, w)) { XrSetGear(0); for (int h = 0; h < 2; ++h) q[h] = {}; AcquireSRWLockExclusive(&g_fpGearLock); g_fpGearHeld[0] = g_fpGearHeld[1] = FpGearHeld{}; ReleaseSRWLockExclusive(&g_fpGearLock); XrHoodPull(); return; }
    const int lab = g_fpLabWear.exchange(0); if (lab) { const bool ok = FpWear(std::abs(lab), lab > 0); Log("LAB wear %d: %s", lab, ok ? "sent" : "off"); }
    const int hood = g_fpLabHood.exchange(-1); if (hood >= 0) { g_fpHoodAsk = hood != 0; Log("LAB hood %d", hood); }
    { static uint32_t was[64] = {}; for (int i = 0; i < 64; ++i) { const uint32_t is = w[i].there ? w[i].kind | (w[i].on ? 256 : 0) | 512 : 0; if (is != was[i] && FpGearCat(w[i].kind) >= 0 && says++ < 400) Log("FPB wear: kind %02x %s", w[i].kind, !w[i].there ? "is gone" : w[i].on ? "is worn" : "is not worn"); was[i] = is; } }
    auto worn = [&](int cat) { for (const FpWorn& x : w) if (x.there && x.on && FpGearCat(x.kind) == cat) return int(x.kind); return 0; };
    auto has = [&](int kind) { for (const FpWorn& x : w) if (x.there && x.kind == kind) return x.on ? 2 : 1; return 0; };
    const int bag = g_fpGearBag; int away = 0; for (int i = 0; i < 3 && !away; ++i) { const int k = g_fpGearBag >> (i * 8) & 255; if (k && has(k) == 1) away = k; }
    for (int h = 0; h < 2; ++h) {
        const int what = XrGearHeld(h), laid = XrGearLaid(h); auto& g = q[h];
        if (what && !g.kind && !g.end) {
            const int kind = what == 3 ? away : worn(what - 1), cat = FpGearCat(kind);
            if (!kind || (q[1 - h].kind && q[1 - h].cat == cat)) { if (says++ < 400) Log("FPB %s hand: nothing to take", h ? "right" : "left"); g.end = 1; continue; }  // until it opens
            g = {}; g.kind = kind; g.cat = cat; g.from = what == 3; g.t = now;
            if (g.from) { if (const int other = worn(cat)) FpBagPut(other); FpWear(kind, true); FpBagTake(kind); }
            AcquireSRWLockExclusive(&g_fpGearLock); g_fpGearHeld[cat].hand = h; g_fpGearHeld[cat].n = ++n; g_fpGearHeld[cat].fresh = g.from; ReleaseSRWLockExclusive(&g_fpGearLock);
            if (says++ < 400) Log("FPB %s hand has the %s, kind %02x, %s", h ? "right" : "left", cat ? "hat" : "glasses", kind, g.from ? "from behind the back" : "off his head"); away = 0;
        } else if (!what && g.end == 1 && !g.kind) g = {};
        if (!g.kind) continue;
        if (!what && !g.end) {
            const bool off = laid ? laid == 2 : g.from; g.end = now + (off ? 0.25 : 0);  // the game takes a frame or two until it is gone
            if (off) { FpWear(g.kind, false); FpBagPut(g.kind); }
            if (says++ < 400) Log("FPB   let go of after %.1f s: %s", now - g.t, off ? "put away" : "worn");
        }
        if ((g.end > 1 && now >= g.end) || (now - g.t > 0.7 && !g.end && has(g.kind) != 2)) {
            AcquireSRWLockExclusive(&g_fpGearLock); if (g_fpGearHeld[g.cat].hand == h) g_fpGearHeld[g.cat].hand = -1; ReleaseSRWLockExclusive(&g_fpGearLock);
            const bool still = what != 0; g = {}; if (still) g.end = 1;
        }
    }
    if (const int pull = XrHoodPull()) {
        const int is = g_fpHoodNow.load(); if (pull == 1) g_fpHoodAsk = true; else if (!(is & 2)) g_fpHoodAsk = false;
        if (says++ < 400) Log("FPB hood pulled %s by hand%s", pull == 1 ? "up" : "down", pull == 2 && (is & 2) ? ": it rains, it stays up" : "");
    }
    for (const FpWorn& x : w) if (x.there && x.on && x.kind && FpGearCat(x.kind) >= 0 && q[0].kind != x.kind && q[1].kind != x.kind) for (int i = 0; i < 3; ++i) if ((g_fpGearBag >> (i * 8) & 255) == x.kind) FpBagTake(x.kind);  // worn again by the game's own wheel
    if (g_fpGearBag != bag) IniPut(L"FirstPerson", L"WearPutAway", g_fpGearBag);
    const bool can = g_fpGearOn && g_fpOn && !g_fpDs2; const int left = [&] { for (int i = 0; i < 3; ++i) { const int k = g_fpGearBag >> (i * 8) & 255; if (k && has(k) == 1) return k; } return 0; }();
    XrSetGear((g_fpWearOk && worn(0) ? 1 : 0) | (g_fpWearOk && worn(1) ? 2 : 0) | (g_fpHoodNow.load() & 1 ? 4 : 0) | (can && g_fpHoodOk ? 8 : 0) | (g_fpWearOk && left ? 16 : 0));
}
// FP88: the repair spray's mist (particle systems vfx/particles/item/fx_itmspr..., one made for each spraying) hung where the game's own Sam holds the
// can. exe+0x1e0b020(particle system, place) puts any of them somewhere; resource +0x278, the name of its model there +0x28.
static void(__fastcall* o_fpFxPut)(uint8_t*, const FpPlace*) = nullptr;
static std::atomic<uint32_t> c_fpMist{0}; static std::atomic<int> g_fpMistOn{1};
static bool FpIsMist(uint8_t* fx) {
    uint8_t* res = nullptr, *name = nullptr; char t[96] = {};
    if (!FpRead(&res, fx + 0x278, 8) || !res || !FpRead(&name, res + 0x28, 8) || !name || !FpRead(t, name, 32)) return false;
    return !memcmp(t, "vfx/particles/item/fx_itmspr", 28);
}
static void __fastcall H_FpFxPut(uint8_t* fx, const FpPlace* to) {
    if (!g_fpMistOn || !g_fpOn || !g_fpArms || (g_fpGunKind.load() & 255) != 0x0c || !fx || !to || !FpIsMist(fx) || !FpByHand(to->p)) { o_fpFxPut(fx, to); return; }
    const FpHandNow v = FpHandGet(1); FpPlace p = *to; FpWithHand(p.p);
    for (int r = 0; r < 3; ++r) { fparm::Turn(to->a + r * 3, v.d, p.a + r * 3); }
    if (g_fpLeft == 1) { AcquireSRWLockShared(&g_fpHeadLock); const FpMirror m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock); for (int r = 0; r < 3; ++r) FpMirV(m.n, p.a + r * 3); for (int k = 0; k < 3; ++k) p.a[k] = -p.a[k]; }
    double q = 0; for (int k = 0; k < 3; ++k) q += (p.p[k] - to->p[k]) * (p.p[k] - to->p[k]);
    if (!(q < 9.0)) { o_fpFxPut(fx, to); return; }
    ++c_fpMist; static std::atomic<double> said{0}; static std::atomic<int> says{0}; const double now = Now();
    if (now - said > 1.0 && says < 100) { said = now; ++says; Log("FPB mist of the spray: %.0f cm from the game's hand to yours, put %u times", std::sqrt(q) * 100, c_fpMist.load()); }
    o_fpFxPut(fx, &p);
}
static void FpGearInstall() {
    {   static const uint8_t put[6] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x70}; MH_STATUS z = MH_ERROR_NOT_EXECUTABLE; uint8_t* const f = g_base + 0x1e0b020; static const uint8_t end[4] = {0xff, 0x50, 0x78, 0x48};
        if (!memcmp(f, put, sizeof put) && !memcmp(f + 0x82, end, sizeof end)) { z = MH_CreateHook(f, reinterpret_cast<void*>(&H_FpFxPut), reinterpret_cast<void**>(&o_fpFxPut)); if (z == MH_OK) z = MH_EnableHook(f); }
        Log("FPB mist of the spray in your hand: hook %s", MH_StatusToString(z)); }
    static const uint8_t hood[20] = {0x40, 0x56, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xec, 0xa0, 0x00, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0x7c, 0x24, 0x70, 0x48},
        on[13] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x1d}, off[18] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8d, 0x99};
    MH_STATUS q = MH_ERROR_NOT_EXECUTABLE;
    if (!memcmp(g_base + 0x28125a0, hood, sizeof hood)) { q = MH_CreateHook(g_base + 0x28125a0, reinterpret_cast<void*>(&H_FpHood), reinterpret_cast<void**>(&o_fpHood)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x28125a0); }
    g_fpWearOk = !memcmp(g_base + 0x26b48e0, on, sizeof on) && !memcmp(g_base + 0x26b5350, off, sizeof off); g_fpHoodOk = q == MH_OK;
    Log("FPB hood by hand: hook %s; hats and glasses by hand: %s, %s", MH_StatusToString(q), g_fpWearOk ? "found" : "the game's code is different, off", g_fpGearOn ? "on" : "off");
}
