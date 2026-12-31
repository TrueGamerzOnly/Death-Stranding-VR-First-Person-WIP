// The route line drawn by the mod (FP18). The game's own line lands in the wrong place, and differently in each eye, in some looking
// directions. Its dashes are taken from the game each frame (ds.exe 1.0.0.4, object = effect - 0x60: count +0x470, start points +0x478,
// end points +0x488, level part +0x4b8, settings +0xc8), the game's drawing is switched off, and fp_lines_xr.inc draws them per eye.
#include "fp_lines.h"
static bool FpRead(void* d, const void* src, size_t n);
static int g_fpRoute = 1;  // [FirstPerson] RouteLineByMod: 1 = drawn by the mod, 0 = by the game
static int g_fpGun = 1;    // [FirstPerson] GunLineByMod: the same for the Bola gun's aiming line
static int g_fpRings = 1;  // [FirstPerson] CirclesByMod: circles under shelters, around chargers
static int g_fpBeam = 1;   // [FirstPerson] LaserByMod: laser beams and their dots
static int g_fpBeamPct = 45;  // [FirstPerson] LaserStrength, percent: gun lasers and the line on ziplines
struct FpRingRec { void* fx = nullptr; ULONGLONG at = 0, real = 0; void* vt = nullptr; double c[3]; XrLines::Ring g; };
static FpRingRec g_fpRingRec[24];
struct FpBeamRec { void* fx = nullptr; ULONGLONG at = 0, real = 0; void* vt = nullptr; double raw[3] = {}; double a[3], b[3], end[3]; float n[3], half, dotR, col[4]; bool dot; };
static FpBeamRec g_fpBeamRec[16];
struct FpSightRec { ULONGLONG at = 0; bool red = false; double c[3], to[3]; float u[3], v[3], ahead[3]; };  // the window: middle, half its width and height; what the reticle stands on
static FpSightRec g_fpSightRec;
static std::atomic<uint32_t> c_fpBeam[4]{};  // laser updates, switched on by the game, in this frame's picture, taken by the mod
// The game's own on/off switch of an effect: bit 8 of its flags. A laser is still updated after aiming ends, with this bit cleared.
static bool FpShownByGame(void* fx) { uint32_t f = 0; return FpRead(&f, static_cast<uint8_t*>(fx) + 0x28, 4) && (f & 0x100); }
struct FpGunLine { ULONGLONG at = 0; double from[3], a[3], b[3]; float half, onCol[4], offCol[4]; int stencil; };
static FpGunLine g_fpGunLine;
struct FpLineSeg { float a[3], b[3], col[3]; };
struct FpLineFx { void* fx = nullptr; ULONGLONG at = 0, read = 0, real = 0; void* vt = nullptr; void* from = nullptr; int n = 0; float fade = 0, half = 0.075f; std::vector<FpLineSeg> seg; };
static FpLineFx g_fpLines[4];
static SRWLOCK g_fpLineLock = SRWLOCK_INIT;
static std::atomic<ULONGLONG> g_fpLineAt{0};    // last time the game showed the line
struct FpLineCam { EyeCamRec c[2]; };
static FpLineCam g_fpLineCam[16];               // both eyes' cameras by pose serial
static ID3D12Resource* g_fpLineDepth = nullptr;
static std::atomic<uint64_t> g_fpLineDepthN{0};
static void FpLineKeepCam(int eye, const EyeCamRec& c) { g_fpLineCam[c.serial & 15].c[eye] = c; }

// At the DLSS evaluate, on the game's list: one copy of its depth (both eyes side by side), only while a line shows.
static void FpLineCopyDepth(ID3D12GraphicsCommandList* cl, const NVSDK_NGX_Parameter* p) {
    if (g_rectsFor != 2 || GetTickCount64() - g_fpLineAt.load() > 300) return;
    ID3D12Resource* depth = nullptr;
    p->Get(NVSDK_NGX_Parameter_Depth, &depth);
    if (!depth) return;
    if (g_watch[2].load() != depth) { g_watch[2] = depth; g_watchSeen[2] = 0; return; }  // its state is known after its next barrier
    if (!g_watchSeen[2].load()) return;
    const uint32_t st = g_watchState[2].load();
    const D3D12_RESOURCE_DESC dd = depth->GetDesc();
    static bool s_bad = false;
    if (dd.Format != DXGI_FORMAT_R32G8X24_TYPELESS || dd.SampleDesc.Count != 1 || dd.DepthOrArraySize != 1) { if (!s_bad) { s_bad = true; Log("FPB line: depth format %u not usable, the line is not hidden behind things", unsigned(dd.Format)); } return; }
    static UINT64 s_w = 0; static UINT s_h = 0;
    if (!g_fpLineDepth || s_w != dd.Width || s_h != dd.Height) {
        ID3D12Device* dev = nullptr;
        if (FAILED(depth->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return;
        s_w = dd.Width; s_h = dd.Height;  // the old one stays: it may still be in use on the card
        g_fpLineDepth = RbTexture(dev, UINT(dd.Width), dd.Height, dd.Format, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        dev->Release();
        g_fpLineDepthN = 0;
        XrSetLineDepth(nullptr);
        Log("FPB line depth %llux%u, game state %#x, %s", dd.Width, dd.Height, st, g_fpLineDepth ? "ready" : "failed");
        if (!g_fpLineDepth) return;
    }
    RbBarrier(cl, depth, st, D3D12_RESOURCE_STATE_COPY_SOURCE);
    RbBarrier(cl, g_fpLineDepth, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    cl->CopyResource(g_fpLineDepth, depth);
    RbBarrier(cl, g_fpLineDepth, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    RbBarrier(cl, depth, D3D12_RESOURCE_STATE_COPY_SOURCE, st);
    if (++g_fpLineDepthN == 3) XrSetLineDepth(g_fpLineDepth);
}

// After the game's own update of a route line that shows this frame: take its dashes. False = leave the drawing to the game.
static bool FpLineTake(void* fxp) {
    if (!g_fpRoute || g_rectsFor != 2 || !g_poseValid || !g_vr.load()) return false;
    uint8_t* fx = static_cast<uint8_t*>(fxp), *obj = fx - 0x60;
    struct List { int32_t n, cap; uint8_t* p; } a{}, b{}, v{};
    uint8_t* res = nullptr;
    if (!FpRead(&a, obj + 0x470, 16) || !FpRead(&b, obj + 0x480, 16) || !FpRead(&v, obj + 0x4b0, 16) || !FpRead(&res, obj + 0xc8, 8) || !res) return false;
    int32_t mode = 0; float set[0x1f0 / 4] = {}, fade = 0;
    if (!FpRead(&mode, res + 0xe0, 4) || !FpRead(set, res, sizeof set) || !FpRead(&fade, fx + 0x6e8, 4)) return false;
    static int s_logged = 0;
    const auto S = [&](int o) { return set[o / 4]; };
    if (s_logged < 3) {
        ++s_logged;
        float p0[3] = {}, p1[3] = {}; if (a.n > 0) { FpRead(p0, a.p, 12); } if (b.n > 0) FpRead(p1, b.p, 12);
        Log("FPB line from the game: mode %d, %d dashes (%d ends, %d slopes), first %.2f %.2f %.2f to %.2f %.2f %.2f, fade %.2f", mode, a.n, b.n, v.n, p0[0], p0[1], p0[2], p1[0], p1[1], p1[2], fade);
        Log("FPB line settings: width %.3f / %.3f, lift %.3f, x1c0 %.3f, gap %.3f / %.3f, slopes %.2f+%.2f %.2f+%.2f, near-far %.2f %.2f %.2f %.2f", S(0xe4), S(0x158), S(0x1d0), S(0x1c0), S(0xf0), S(0x164), S(0x194), S(0x198), S(0x19c), S(0x1a0), S(0x17c), S(0x180), S(0x184), S(0x188));
        for (int k = 0; k < 6; ++k) { static const int mul[] = {0x1a4, 0x1a8, 0x1b4, 0x1b8, 0x1ac, 0x1b0}; Log("FPB line colour %d: %.3f %.3f %.3f x %.3f", k, S(0x50 + k * 16), S(0x54 + k * 16), S(0x58 + k * 16), S(mul[k])); }
    }
    if (mode == 0) return false;  // heights only known to the game's shader
    if (a.n <= 0 || a.n > 20000 || b.n != a.n || !a.p || !b.p) return false;
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_fpLineLock);
    FpLineFx* L = nullptr;
    for (auto& x : g_fpLines) if (x.fx == fxp) L = &x;
    if (!L) { L = &g_fpLines[0]; for (auto& x : g_fpLines) if (x.at < L->at) L = &x; L->fx = fxp; L->n = 0; L->from = nullptr; }
    bool ok = true;
    if (L->n != a.n || L->from != a.p || now - L->read > 400) {
        static std::vector<float> A, B, V;
        A.assign(size_t(a.n) * 4, 0); B.assign(size_t(a.n) * 4, 0); V.assign(size_t(a.n), 1.0f);
        ok = FpRead(A.data(), a.p, size_t(a.n) * 16) && FpRead(B.data(), b.p, size_t(a.n) * 16);
        if (v.n == a.n && v.p) FpRead(V.data(), v.p, size_t(a.n) * 4);
        // plain, middle and steep colour as shown on a screen; the redder of the two others is the steep one
        float c[3][3];
        static const int at[3] = {0x50, 0x70, 0x90};
        for (int i = 0; i < 3; ++i) {
            float m = 0; for (int k = 0; k < 3; ++k) { c[i][k] = std::max(S(at[i] + k * 4), 0.0f); if (!(c[i][k] < 1e6f)) c[i][k] = 0; m = std::max(m, c[i][k]); }
            static const float own[3][3] = {{0.45f, 0.70f, 1.0f}, {1.0f, 0.72f, 0.05f}, {1.0f, 0.25f, 0.08f}};
            for (int k = 0; k < 3; ++k) c[i][k] = m > 1e-4f ? std::pow(c[i][k] / m, 1 / 2.2f) : own[i][k];
        }
        if (c[1][0] - c[1][1] > c[2][0] - c[2][1]) for (int k = 0; k < 3; ++k) std::swap(c[1][k], c[2][k]);
        float t1 = S(0x194), w1 = S(0x198), t2 = S(0x19c), w2 = S(0x1a0);
        if (t1 > t2) { std::swap(t1, t2); std::swap(w1, w2); }
        if (!(t1 > 0.5f && t2 < 90 && w1 >= 0 && w2 >= 0)) { t1 = 20; w1 = 5; t2 = 35; w2 = 5; }
        const float lift = 0.01f + (std::fabs(S(0x1d0)) < 3 ? S(0x1d0) : 0.0f);
        if (ok) {
            L->seg.resize(size_t(a.n));
            for (int i = 0; i < a.n; ++i) {
                FpLineSeg& s = L->seg[size_t(i)];
                for (int k = 0; k < 3; ++k) { s.a[k] = A[size_t(i) * 4 + k] + (k == 2 ? lift : 0); s.b[k] = B[size_t(i) * 4 + k] + (k == 2 ? lift : 0); if (!std::isfinite(s.a[k]) || !std::isfinite(s.b[k])) ok = false; }
                FpDashColour(V[size_t(i)], t1, w1, t2, w2, c, s.col);
            }
        }
        L->n = ok ? a.n : 0; L->from = a.p; L->read = now;
        const float w = S(0x158); L->half = w > 0.02f && w < 0.6f ? w * 0.5f : 0.075f;
    }
    L->fade = std::isfinite(fade) ? std::clamp(fade, 0.0f, 1.0f) : 1.0f;
    L->at = L->real = ok ? now : 0; if (!FpRead(&L->vt, fx, 8)) L->vt = nullptr;
    ReleaseSRWLockExclusive(&g_fpLineLock);
    if (ok) g_fpLineAt = now;
    return ok;
}

// FP57: the pale fan along the path of the Bola gun's shot is a mesh the game makes itself (SimpleGeneratedMesh, prepare exe+0x365f4d0; d = object + 0x60:
// points d+0x78 how many, d+0x80 where, 80 bytes each, place first as doubles in the world). It starts where the game's own Sam holds the gun. While the
// game copies the points for the picture they start at the gun as it is seen; the shift is gone 15 m on, so the far end stays where the shot goes.
static void FpWithHand(double* p);  // fp_hands.inc
static bool FpByHand(const double* p);
static bool FpGunNow(double* p, float* a);
struct FpMeshKeep { uint8_t* at = nullptr; int n = 0; double own[256][3], put[256][3]; };
static thread_local FpMeshKeep t_fpMesh;
static void FpMeshCarry(uint8_t* d) {
    FpMeshKeep& m = t_fpMesh; m.n = 0; m.at = nullptr;
    int32_t n = 0; uint8_t* at = nullptr; double gun[3], v[3], to[3], off[3]; float ga[9];
    if (g_rectsFor != 2 || !g_vr.load() || !d || !FpShownByGame(d) || !FpRead(&n, d + 0x78, 4) || n < 4 || n > 256 || !FpRead(&at, d + 0x80, 8) || !at || !FpRead(v, at, 24)) return;
    if (!FpGunNow(gun, ga) || !FpByHand(v)) return;
    static thread_local uint8_t all[256 * 80]; if (!FpRead(all, at, size_t(n) * 80)) return;
    memcpy(to, v, 24); FpWithHand(to); double q = 0;
    for (int k = 0; k < 3; ++k) { off[k] = to[k] - v[k]; q += off[k] * off[k]; if (!std::isfinite(off[k])) return; }
    if (q > 2.0 * 2.0) return;
    for (int i = 0; i < n; ++i) {
        memcpy(m.own[i], all + size_t(i) * 80, 24); double l = 0;
        for (int k = 0; k < 3; ++k) l += (m.own[i][k] - v[k]) * (m.own[i][k] - v[k]);
        const double w = std::clamp(1.0 - std::sqrt(l) / 15.0, 0.0, 1.0);
        for (int k = 0; k < 3; ++k) m.put[i][k] = m.own[i][k] + off[k] * w;
        memcpy(at + size_t(i) * 80, m.put[i], 24);
    }
    m.at = at; m.n = n;
    static ULONGLONG said = 0; static int says = 0; const ULONGLONG now = GetTickCount64();
    if (now - said > 1500 && says < 60) { said = now; ++says; Log("FPB fan of the shot: %d points, from %.2f %.2f %.2f to the seen gun %.2f %.2f %.2f (%.0f cm), far end %.2f %.2f %.2f", n, v[0], v[1], v[2], to[0], to[1], to[2], std::sqrt(q) * 100, m.own[n - 1][0], m.own[n - 1][1], m.own[n - 1][2]); }
}
static void FpMeshBack() {  // the game's own numbers again, unless it has written new ones
    FpMeshKeep& m = t_fpMesh; double v[3];
    for (int i = 0; i < m.n; ++i) if (FpRead(v, m.at + size_t(i) * 80, 24) && !memcmp(v, m.put[i], 24)) memcpy(m.at + size_t(i) * 80, m.own[i], 24);
    m.n = 0;
}
// The Bola gun's aiming line (DSBolagunEffectInstance, object = effect - 0x60): TargetLineStart +0x140, TargetLineEnd +0x158,
// ProjectionStart +0x170 (doubles, world), settings +0xc8: BaseColor +0x40 x +0x60, OutTargetColor +0x50 x +0x64, Width +0x68, stencil value +0x6c, used +0x6d.
static bool FpGunTake(void* fxp) {
    if (!g_fpGun || g_rectsFor != 2 || !g_poseValid || !g_vr.load()) return false;
    uint8_t* obj = static_cast<uint8_t*>(fxp) - 0x60, *res = nullptr;
    double p[9]; float set[12], inst[4]; FpGunLine g;
    if (!FpRead(p, obj + 0x140, 72) || !FpRead(inst, obj + 0x1f0, 16) || !FpRead(&res, obj + 0xc8, 8) || !res || !FpRead(set, res + 0x40, 48)) return false;
    g_fpLineAt = GetTickCount64();  // the depth copy runs from now on
    memcpy(g.a, p, 24); memcpy(g.b, p + 3, 24); memcpy(g.from, p + 6, 24);
    const uint8_t* fl = reinterpret_cast<const uint8_t*>(set) + 0x2c;
    static int s_logged = 0;
    if (s_logged < 6) { ++s_logged; Log("FPB gun line from the game: from %.2f %.2f %.2f through %.2f %.2f %.2f to %.2f %.2f %.2f, width %.4f, colour %.3f %.3f %.3f %.2f x %.2f, off target %.3f %.3f %.3f %.2f x %.2f, times %.2f %.2f %.2f %.2f, stencil %d (used %d)",
        p[6], p[7], p[8], p[0], p[1], p[2], p[3], p[4], p[5], set[10], set[0], set[1], set[2], set[3], set[8], set[4], set[5], set[6], set[7], set[9], inst[0], inst[1], inst[2], inst[3], fl[0], fl[1]); }
    for (double v : p) if (!std::isfinite(v)) return false;
    float f[3], q0[3], q1[3]; const float ax[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; FpFan t;
    for (int k = 0; k < 3; ++k) { f[k] = 0; q0[k] = float(g.a[k] - g.from[k]); q1[k] = float(g.b[k] - g.from[k]); }
    if (g_fpLineDepthN.load() < 3 || !FpFanInEye(f, q0, q1, ax[0], ax[1], ax[2], t)) return false;
    const auto colour = [](const float* c, float scale, const float* mul, float* o) {  // as shown on a screen
        float m = 0; for (int k = 0; k < 3; ++k) { o[k] = std::max(c[k] * (mul ? mul[k] : 1.0f), 0.0f); if (!(o[k] < 1e6f)) o[k] = 0; m = std::max(m, o[k]); }
        for (int k = 0; k < 3; ++k) o[k] = m > 1e-5f ? std::pow(o[k] / m, 1 / 2.2f) : 1.0f;
        o[3] = std::clamp(c[3] * (mul ? mul[3] : 1.0f) * m * scale, 0.0f, 0.95f); if (!(o[3] >= 0)) o[3] = 0;
    };
    colour(set, set[8], inst, g.onCol); colour(set + 4, set[9], nullptr, g.offCol);
    if (g.onCol[3] < 0.02f && g.offCol[3] < 0.02f) return false;
    g.stencil = fl[1] ? fl[0] : -1;
    g.half = set[10] > 0.002f && set[10] < 0.5f ? set[10] * 0.5f : 0.015f;
    g.at = GetTickCount64();
    AcquireSRWLockExclusive(&g_fpLineLock); g_fpGunLine = g; ReleaseSRWLockExclusive(&g_fpLineLock);
    return true;
}

// A colour of the game's settings as shown on a screen; o[3] = its strength, at most cap.
static void FpShown(const float* c, float scale, float cap, float* o) {
    float m = 0; for (int k = 0; k < 3; ++k) { o[k] = std::max(c[k], 0.0f); if (!(o[k] < 1e6f)) o[k] = 0; m = std::max(m, o[k]); }
    for (int k = 0; k < 3; ++k) o[k] = m > 1e-5f ? std::pow(o[k] / m, 1 / 2.2f) : 1.0f;
    o[3] = std::clamp(c[3] * m * scale, 0.0f, cap); if (!(o[3] >= 0)) o[3] = 0;
}
// The place in a list for one effect: its own, or the one unused for longest.
template <class T, size_t N> static T* FpSlot(T (&list)[N], void* fx) {
    T* s = &list[0];
    for (auto& x : list) { if (x.fx == fx) return &x; if (x.at < s->at) s = &x; }
    return s;
}

// The circles under timefall shelters, around battery chargers and the like (DSOdradekEffectInstance, effect = object + 0x60): place
// fx+0xe0 (doubles, world), full width now fx+0x244, strength fx+0x240, endless fx+0x25c, only part of it shown fx+0x25f / +0x260,
// settings fx+0x68. A scan's own sweep is the same kind of effect but not endless: that one stays with the game.
static bool FpRingTake(void* fxp) {
    if (!g_fpRings || g_rectsFor != 2 || !g_poseValid || !g_vr.load()) return false;
    uint8_t* fx = static_cast<uint8_t*>(fxp), *res = nullptr;
    uint8_t in[0x26c]; float set[0x150 / 4]; FpRingRec r;
    if (!FpRead(in, fx, sizeof in) || !FpRead(&res, fx + 0x68, 8) || !res || !FpRead(set, res, sizeof set)) return false;
    const auto S = [&](int o) { return set[o / 4]; };
    float radius, alpha; void* hasAlpha;
    memcpy(r.c, in + 0xe0, 24); memcpy(&radius, in + 0x244, 4); memcpy(&alpha, in + 0x240, 4); memcpy(&hasAlpha, in + 0x1a0, 8);
    radius *= 0.5f;  // the game's number is the full width: its corners are at half of it
    if (!hasAlpha) alpha = 1;
    const bool loop = in[0x25c] != 0, part = in[0x25f] || in[0x260];
    const uint8_t* sb = reinterpret_cast<const uint8_t*>(set);
    static void* s_seen[16] = {}; static int s_n = 0;
    bool seen = false; for (void* x : s_seen) seen |= x == res;
    if (!seen && s_n < 16) {
        s_seen[s_n++] = res;
        Log("FPB circle from the game: at %.2f %.2f %.2f, radius %.2f of width %.2f, strength %.2f, endless %d, part %d %d, cylinder %.2f x %.2f + %.2f, grid %.2f x %.3f, fade from %.2f, no depth test %d, add %d",
            r.c[0], r.c[1], r.c[2], radius, S(0x110), alpha, in[0x25c], in[0x25f], in[0x260], S(0x120), S(0x124), S(0x128), S(0x130), S(0x134), S(0x12c), sb[0x147], sb[0x148]);
        static const struct { const char* n; int c, s; } cs[] = {{"head", 0x90, 0xf8}, {"middle", 0xa0, 0xfc}, {"grid head", 0xb0, 0x100}, {"grid other", 0xc0, 0x104}, {"highlight", 0xd0, 0x108}, {"edge", 0xe0, 0x10c}};
        for (const auto& k : cs) Log("FPB   circle colour %s: %.3f %.3f %.3f %.3f x %.3f", k.n, S(k.c), S(k.c + 4), S(k.c + 8), S(k.c + 12), S(k.s));
    }
    for (double v : r.c) if (!std::isfinite(v)) return false;
    static void* s_fx[32] = {}; static int s_k = 0;
    bool known = false; for (void* x : s_fx) known |= x == fxp;
    if (!known && s_k < 32) { s_fx[s_k++] = fxp; Log("FPB circle %d: at %.2f %.2f %.2f, radius %.2f of width %.2f, strength %.2f, endless %d, part %d %d, shown %d, settings %p", s_k, r.c[0], r.c[1], r.c[2], radius, S(0x110), alpha, in[0x25c], in[0x25f], in[0x260], FpShownByGame(fxp) ? 1 : 0, (void*)res); }
    if (!FpShownByGame(fxp)) return false;
    if (part || !(radius > 0.15f) || !(radius < 60) || (!loop && S(0x110) > 15)) return false;
    if (!(alpha > 0.01f)) return false;
    g_fpLineAt = GetTickCount64();  // the depth copy runs from now on
    if (g_fpLineDepthN.load() < 3) return false;
    alpha = std::min(alpha, 1.0f);
    XrLines::Ring& g = r.g;
    g = {};
    g.up[2] = 1; g.r = radius; g.height = std::max({1.5f, radius * 0.5f, std::min(radius * 1.2f, 7.0f)});  // a circle on a slope: its edge lies metres over or under the centre (FP51)
    float head[4]; FpShown(set + 0x90 / 4, S(0xf8), 0.9f, head);
    FpShown(set + 0xe0 / 4, S(0x10c), 0.9f, g.edge);
    FpShown(set + 0xa0 / 4, S(0xfc), 0.12f, g.fill);
    FpShown(set + 0xb0 / 4, S(0x100), 0.3f, g.grid);
    if (g.edge[3] < 0.05f) memcpy(g.edge, head[3] >= 0.05f ? head : g.grid[3] >= 0.05f ? g.grid : g.fill, 16);
    if (g.edge[3] < 0.01f) return false;  // nothing to go by
    if (g.fill[3] < 0.01f) { memcpy(g.fill, head, 12); g.fill[3] = std::min(head[3], 0.12f); }
    g.edge[3] = std::max(g.edge[3], 0.6f) * alpha; g.fill[3] *= alpha; g.grid[3] *= alpha;
    g.unit = S(0x130) > 0.05f && S(0x130) < 20 ? S(0x130) : 0;
    r.fx = fxp; r.at = r.real = GetTickCount64(); if (!FpRead(&r.vt, fx, 8)) r.vt = nullptr;
    AcquireSRWLockExclusive(&g_fpLineLock); *FpSlot(g_fpRingRec, fxp) = r; ReleaseSRWLockExclusive(&g_fpLineLock);
    return true;
}

static void FpWithHand(double* p);  // fp_hands.inc
static bool FpByHand(const double* p);
// Laser beams (LaserBeamInstance, object = effect - 0x60): start +0xd0, end +0xe8, end of the part that shows +0x100 (doubles, world),
// the hit surface's direction +0x130, has a dot +0x140, settings +0xc0: BeamWidth +0x20, DotRadius +0x24, colour B G R A +0x50.
static void FpMenuLight(const double* from, const double to[4][3], float grown) {  // FP64
    static char me[4]; const ULONGLONG now = GetTickCount64(); g_fpLineAt = now; if (g_rectsFor != 2 || g_fpLineDepthN.load() < 3) return;
    AcquireSRWLockExclusive(&g_fpLineLock);
    for (int i = 0; i < 4; ++i) {
        FpBeamRec b; b.fx = &me[i]; b.at = b.real = now; for (int k = 0; k < 3; ++k) { b.a[k] = from[k]; b.b[k] = b.end[k] = to[i][k]; b.n[k] = 0; } b.half = 0.0018f; b.dotR = 0; b.dot = false;
        b.col[0] = 0.10f; b.col[1] = 0.62f; b.col[2] = 1.0f; b.col[3] = 0.55f * grown; *FpSlot(g_fpBeamRec, &me[i]) = b;
    }
    ReleaseSRWLockExclusive(&g_fpLineLock);
}
static bool FpBeamTake(void* fxp, ULONGLONG real = 0) {  // real: last seen by the game's own camera, 0 = now
    if (g_rectsFor != 2 || !g_poseValid || !g_vr.load() || !FpShownByGame(fxp)) return false;
    uint8_t* obj = static_cast<uint8_t*>(fxp) - 0x60, *res = nullptr;
    double p[9]; uint8_t in[0x14], set[0x54], c[4]; float w, dotR; FpBeamRec b;
    if (!FpRead(p, obj + 0xd0, 72) || !FpRead(in, obj + 0x130, sizeof in) || !FpRead(&res, obj + 0xc0, 8) || !res || !FpRead(set, res, sizeof set)) return false;
    if (!g_fpBeam && !FpByHand(p)) return false;  // FP57: the laser of a gun in the hand always goes with the hand, the game would start it where its own Sam holds the gun
    memcpy(b.raw, p + 3, 24); if (!FpRead(&b.vt, fxp, 8)) b.vt = nullptr;
    memcpy(&w, set + 0x20, 4); memcpy(&dotR, set + 0x24, 4); memcpy(c, set + 0x50, 4); memcpy(b.n, in, 12);
    ++c_fpBeam[2];
    static int s_logged = 0;
    if (s_logged < 8 && (p[0] != 0 || p[1] != 0)) { ++s_logged; Log("FPB laser from the game: %.2f %.2f %.2f to %.2f %.2f %.2f, shown to %.2f %.2f %.2f, width %.4f, dot %d radius %.4f facing %.2f %.2f %.2f, colour bytes %d %d %d %d",
        p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], w, in[0x10], dotR, b.n[0], b.n[1], b.n[2], c[0], c[1], c[2], c[3]); }
    double len = 0;
    for (double v : p) if (!std::isfinite(v)) return false;
    {   // the part that shows, as a share of the whole, stays the same
        double all = 0, part = 0; for (int k = 0; k < 3; ++k) { all += (p[k + 3] - p[k]) * (p[k + 3] - p[k]); part += (p[k + 6] - p[k]) * (p[k + 6] - p[k]); }
        const double s = all > 1e-6 ? std::min(std::sqrt(part / all), 1.0) : 1.0;
        FpWithHand(p); for (int k = 0; k < 3; ++k) p[k + 6] = p[k] + (p[k + 3] - p[k]) * s;
    }
    for (int k = 0; k < 3; ++k) len += (p[k + 3] - p[k]) * (p[k + 3] - p[k]);
    len = std::sqrt(len);
    if (!(len > 0.05) || !(len < 3000) || !c[3]) return false;
    g_fpLineAt = GetTickCount64();
    if (g_fpLineDepthN.load() < 3) return false;
    const float m = std::max({float(c[0]), float(c[1]), float(c[2]), 1.0f});
    for (int k = 0; k < 3; ++k) b.col[k] = c[2 - k] / m;
    b.col[3] = std::clamp(c[3] / 255.0f, 0.35f, 0.85f) * (g_fpBeamPct / 100.0f);
    memcpy(b.a, p, 24); memcpy(b.end, p + 3, 24); memcpy(b.b, p + 6, 24);
    float n2 = 0; for (float v : b.n) n2 += v * v;
    if (!(n2 > 0.8f && n2 < 1.2f)) for (int k = 0; k < 3; ++k) b.n[k] = float((p[k] - p[k + 3]) / len);
    b.half = w > 0.002f && w < 0.3f ? w * 0.5f : 0.004f;
    b.dot = in[0x10] != 0; b.dotR = dotR > 0.002f && dotR < 0.5f ? dotR : 0.02f;
    b.fx = fxp; b.at = GetTickCount64(); b.real = real ? real : b.at;
    AcquireSRWLockExclusive(&g_fpLineLock); *FpSlot(g_fpBeamRec, fxp) = b; ReleaseSRWLockExclusive(&g_fpLineLock); ++c_fpBeam[3];
    return true;
}

// The mod's own aiming line from the hand; what stands in its way hides the rest.
static void FpHandBeam(const double* from, const double* to) {
    static char s_me = 0;
    g_fpLineAt = GetTickCount64();
    if (g_rectsFor != 2 || g_fpLineDepthN.load() < 3) return;
    FpBeamRec b; double len = 0;
    for (int k = 0; k < 3; ++k) len += (to[k] - from[k]) * (to[k] - from[k]);
    len = std::sqrt(len);
    if (!(len > 1.0) || !(len < 100.0)) return;
    for (int k = 0; k < 3; ++k) { const double d = (to[k] - from[k]) / len; b.a[k] = from[k] + d * 0.12; b.b[k] = b.end[k] = from[k] + d * 40.0; b.n[k] = float(-d); }
    b.half = 0.002f; b.dotR = 0.02f; b.dot = false; b.col[0] = 0.55f; b.col[1] = 0.85f; b.col[2] = 1.0f; b.col[3] = 0.35f;
    b.fx = &s_me; b.at = GetTickCount64();
    AcquireSRWLockExclusive(&g_fpLineLock); *FpSlot(g_fpBeamRec, &s_me) = b; ReleaseSRWLockExclusive(&g_fpLineLock);
}
// The game leaves out effects its own camera does not see, and that camera is not where the player looks: route lines and circles then
// went away at certain angles (FP28). One that is still there, unchanged and switched on, is kept, for half a minute at most.
static std::atomic<uint32_t> c_fpKept{0};
static void FpLineHold(bool may) {
    const ULONGLONG now = GetTickCount64();
    bool any = false;
    AcquireSRWLockExclusive(&g_fpLineLock);
    for (auto& L : g_fpLines) {
        if (!L.fx || now - L.real < 60) continue;
        uint8_t* fx = static_cast<uint8_t*>(L.fx); void* vt = nullptr; float fade = 0; struct { int32_t n, cap; void* p; } a{};
        if (!may || !g_fpRoute || now - L.real > 30000 || L.n <= 0 || !L.vt || !FpRead(&vt, fx, 8) || vt != L.vt || !FpShownByGame(fx) || !FpRead(&a, fx - 0x60 + 0x470, 16) || a.n != L.n || a.p != L.from || !FpRead(&fade, fx + 0x6e8, 4)) { if (now - L.real > 30000 || vt != L.vt) L.fx = nullptr; continue; }
        if (std::isfinite(fade)) L.fade = std::clamp(fade, 0.0f, 1.0f);
        L.at = now; any = true;
    }
    for (auto& r : g_fpRingRec) {
        if (!r.fx || now - r.real < 60) continue;
        uint8_t* fx = static_cast<uint8_t*>(r.fx); void* vt = nullptr; double c[3];
        if (!may || !g_fpRings || now - r.real > 30000 || !r.vt || !FpRead(&vt, fx, 8) || vt != r.vt || !FpShownByGame(fx) || !FpRead(c, fx + 0xe0, 24) || memcmp(c, r.c, 24)) { if (now - r.real > 30000 || vt != r.vt) r.fx = nullptr; continue; }
        r.at = now; any = true;
    }
    std::pair<void*, ULONGLONG> again[16]; int nAgain = 0;
    for (auto& b : g_fpBeamRec) {
        if (!b.fx || !b.real || now - b.real < 60) continue;
        uint8_t* fx = static_cast<uint8_t*>(b.fx); void* vt = nullptr; double e[3], d = 0;
        if (!may || now - b.real > 30000 || !b.vt || !FpRead(&vt, fx, 8) || vt != b.vt || !FpShownByGame(fx) || !FpRead(e, fx - 0x60 + 0xe8, 24)) { b.fx = nullptr; b.at = 0; continue; }
        for (int k = 0; k < 3; ++k) d += (e[k] - b.raw[k]) * (e[k] - b.raw[k]);
        if (d < 0.05 * 0.05) again[nAgain++] = {b.fx, b.real}; else { b.fx = nullptr; b.at = 0; }
    }
    ReleaseSRWLockExclusive(&g_fpLineLock);
    for (int i = 0; i < nAgain; ++i) any = FpBeamTake(again[i].first, again[i].second) || any;
    if (any) { g_fpLineAt = now; ++c_fpKept; }
    static ULONGLONG said = 0; if (now - said > 20000) { said = now; if (const uint32_t n = c_fpKept.exchange(0)) Log("FPB lines kept in %u frames the game left them out", n); }
}
// The game is done with an effect.
static void FpLineGone(void* fx) {
    AcquireSRWLockExclusive(&g_fpLineLock);
    for (auto& L : g_fpLines) if (L.fx == fx) { L.fx = nullptr; L.at = 0; }
    for (auto& r : g_fpRingRec) if (r.fx == fx) { r.fx = nullptr; r.at = 0; }
    for (auto& b : g_fpBeamRec) if (b.fx == fx) { b.fx = nullptr; b.at = 0; }
    ReleaseSRWLockExclusive(&g_fpLineLock);
}
// The dashes for one finished frame, nearest first, with the cameras that frame was drawn with.
static void FpLineFill(XrLines& o, uint64_t serial) {
    o.n = 0; o.gun.on = o.sight.on = false; o.nRing = o.nBeam = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - g_fpLineAt.load() > 200) return;
    const FpLineCam& f = g_fpLineCam[serial & 15];
    if (f.c[0].serial != serial || f.c[1].serial != serial) { static uint64_t n = 0; if (++n == 1 || n % 1000 == 0) Log("FPB line: no camera for a frame (%llu)", (unsigned long long)n); return; }
    for (int e = 0; e < 2; ++e) { memcpy(o.cam[e].pos, f.c[e].pos, 24); memcpy(o.cam[e].R, f.c[e].R, 12); memcpy(o.cam[e].F, f.c[e].F, 12); memcpy(o.cam[e].U, f.c[e].U, 12); memcpy(o.cam[e].e, f.c[e].e, 24); }
    static std::vector<std::pair<float, XrLines::Seg>> pick;
    pick.clear();
    o.alpha = 0; o.half = 0.075f;
    AcquireSRWLockShared(&g_fpLineLock);
    for (const auto& L : g_fpLines) {
        if (!L.fx || now - L.at > 200) continue;
        o.alpha = std::max(o.alpha, 0.85f * L.fade); o.half = L.half;
        for (const auto& s : L.seg) {
            XrLines::Seg g;
            float za = 0, zb = 0, d2 = 0;
            for (int k = 0; k < 3; ++k) {
                g.a[k] = float(s.a[k] - o.cam[0].pos[k]); g.b[k] = float(s.b[k] - o.cam[0].pos[k]); g.col[k] = s.col[k];
                za += g.a[k] * o.cam[0].F[k]; zb += g.b[k] * o.cam[0].F[k]; d2 += g.a[k] * g.a[k];
            }
            if (za > 0.2f || zb > 0.2f) pick.push_back({d2, g});
        }
    }
    if (g_fpSightRec.at && now - g_fpSightRec.at <= 100 && g_fpLineDepthN.load() >= 3) {
        const FpSightRec& g = g_fpSightRec; auto& q = o.sight; q.on = true; q.red = g.red; memcpy(q.u, g.u, 12); memcpy(q.v, g.v, 12); memcpy(q.ahead, g.ahead, 12);
        for (int k = 0; k < 3; ++k) { q.c[k] = float(g.c[k] - o.cam[0].pos[k]); q.to[k] = float(g.to[k] - o.cam[0].pos[k]); }
    }
    if (g_fpGunLine.at && now - g_fpGunLine.at <= 100 && g_fpLineDepthN.load() >= 3) {
        const FpGunLine& g = g_fpGunLine;
        for (int k = 0; k < 3; ++k) { o.gun.from[k] = float(g.from[k] - o.cam[0].pos[k]); o.gun.a[k] = float(g.a[k] - o.cam[0].pos[k]); o.gun.b[k] = float(g.b[k] - o.cam[0].pos[k]); }
        memcpy(o.gun.onCol, g.onCol, 16); memcpy(o.gun.offCol, g.offCol, 16); o.gun.half = g.half; o.gun.stencil = g.stencil; o.gun.on = true;
    }
    if (g_fpLineDepthN.load() >= 3) {
        for (const auto& b : g_fpBeamRec) {
            if (!b.fx || now - b.at > 100 || o.nBeam >= XrLines::kBeams) continue;
            auto& q = o.beam[o.nBeam++];
            for (int k = 0; k < 3; ++k) { q.a[k] = float(b.a[k] - o.cam[0].pos[k]); q.b[k] = float(b.b[k] - o.cam[0].pos[k]); }
            q.half = b.half; memcpy(q.col, b.col, 16);
            if (!b.dot || o.nRing >= XrLines::kRings) continue;
            auto& d = o.ring[o.nRing++];
            d = {}; float far2 = 0;
            for (int k = 0; k < 3; ++k) { d.c[k] = float(b.end[k] - o.cam[0].pos[k]); d.up[k] = b.n[k]; far2 += d.c[k] * d.c[k]; }
            d.r = b.dotR; d.height = 0.12f + 0.02f * std::sqrt(far2); d.dot = true;
            memcpy(d.edge, b.col, 12); d.edge[3] = 0.95f;
        }
        for (const auto& r : g_fpRingRec) {
            if (!r.fx || now - r.at > 100 || o.nRing >= XrLines::kRings) continue;
            float d2 = 0, c[3]; for (int k = 0; k < 3; ++k) { c[k] = float(r.c[k] - o.cam[0].pos[k]); d2 += c[k] * c[k]; }
            if (d2 > 200.0f * 200.0f) continue;
            o.ring[o.nRing] = r.g; memcpy(o.ring[o.nRing++].c, c, 12);
        }
    }
    ReleaseSRWLockShared(&g_fpLineLock);
    const size_t n = std::min(pick.size(), size_t(XrLines::kMax));
    std::partial_sort(pick.begin(), pick.begin() + n, pick.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    for (size_t i = 0; i < n; ++i) o.it[i] = pick[i].second;
    o.useDepth = g_fpLineDepthN.load() >= 3;
    if (o.alpha > 0.01f) o.n = int(n);
}