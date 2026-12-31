// FP28: Sam's arms go to the player's hands, and what he holds goes with them. FpHandsTick (with the view) says where the hands are,
// FpArms moves the finished bones after the game's blend, FpHandModel moves models that hang on a joint of the arms (FP29: by the game's
// own record of what hangs where). In vehicles, menus and cutscenes, or with the VR controllers put down, the arms are the game's.
#include "fp_arm.h"
static std::atomic<int> g_fpGunKind{0};           // the weapon in the hand by the game's number, 0: none
struct FpHandsWant { bool on[2]; float off[2][3], fingers[2][3], thumb[2][3], aimW, aim[9]; double t; double eye[3]; float look[3]; double palm[2][3]; float point[2][3]; float barF[3], barU[3], bar0[9]; bool over[2], back[2]; float bar[9]; bool barOk, aimed; };  // world; off: the wrist from Sam's place
struct FpHandNow { double at[3]; float off[3], ax[9]; bool moved; float to[3], d[9]; double t; };  // the game's own hand: Sam's place, the wrist from it, its axes; where it went
static FpHandsWant g_fpHandsWant{};               // both under g_fpHeadLock
// The gun as it is seen: left-handed that is the mirror image of where it was put (g_fpRig is from before the mirror).
static bool FpMirrorNow(FpMirror* m) { if (g_fpLeft != 1) return false; AcquireSRWLockShared(&g_fpHeadLock); *m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock); return Now() - m->t < 0.25; }
static void FpMirP(const FpMirror& m, double* p) { double s = 0; for (int k = 0; k < 3; ++k) s += (p[k] - m.at[k]) * m.n[k]; for (int k = 0; k < 3; ++k) p[k] -= 2 * s * m.n[k]; }
// The wants for what is measured against Sam's own things (gun, magazine, pod): left-handed those are where the game has them, before the mirror, so the palms go there too.
static FpHandsWant FpHandsSam() {
    AcquireSRWLockShared(&g_fpHeadLock); FpHandsWant w = g_fpHandsWant; const FpMirror m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock);
    if (g_fpLeft == 1 && Now() - m.t < 0.25) for (auto& p : w.palm) { double s = 0; for (int k = 0; k < 3; ++k) s += (p[k] - m.at[k]) * m.n[k]; for (int k = 0; k < 3; ++k) p[k] -= 2 * s * m.n[k]; }
    return w;
}
static FpHandNow g_fpHands[2]{};
static FpArmSet g_fpArm[2];                       // 0 left, 1 right; under g_fpSkinLock
static bool g_fpArmsOk = false;
static std::vector<FpArmTwin> g_fpTwins;          // the left hand's finger bones and the right hand's
#include "fp_ladder.h"
static std::atomic<bool> g_fpGrip{false};         // the left hand holds something (FP58)
static float g_fpArmW[2] = {};
static std::atomic<bool> g_fpArmsGame{false};     // lab: Sam's arms as the game moves them, the hands still steer (his own reload)
// FP61: the weapon in the right hand. rot: its axes in those of the joint it hangs on, always the same; drawn: where it is in the picture. Under g_fpHeadLock.
static struct { float rot[9], rel[3]; int joint = -1; double t = 0; double p[3]; float a[9]; double at = 0; } g_fpRig;
static auto FpRigSeen() {
    AcquireSRWLockShared(&g_fpHeadLock); auto rig = g_fpRig; const FpMirror m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock);
    if (g_fpLeft == 1 && Now() - m.t < 0.25) { double s = 0; for (int k = 0; k < 3; ++k) s += (rig.p[k] - m.at[k]) * m.n[k]; for (int k = 0; k < 3; ++k) rig.p[k] -= 2 * s * m.n[k]; for (int r = 0; r < 3; ++r) FpMirV(m.n, rig.a + r * 3); }
    return rig;
}
static std::atomic<int> g_fpRounds{-1}, g_fpMagNow{-1};  // in the weapon; the state of its magazine, as XrSetMag
static std::atomic<bool> g_fpGunOut{false};       // it takes rounds
static std::atomic<uint32_t> c_fpGunN{0}, c_fpGunOff{0}, c_fpGunMax{0}, c_fpGunAge{0};  // how far the drawn barrel is from the hand's direction (hundredths of a degree), how old that was (0.1 ms)
static std::atomic<double> g_fpHeldAt[2]{};       // the last time something was seen in the hand
static constexpr int kFpJoints = 256;
// A joint of an arm: Sam's place, the game's joint from it, world to its axes; where it went and its axes there. hand: 0, 1 for the hand's own.
struct FpJointNow { double at[3]; float off[3], back[9], to[3], ax[9]; int hand; bool moved; double t; };
static FpJointNow g_fpJoints[kFpJoints]{};        // under g_fpHeadLock
static std::atomic<uint32_t> c_fpArms{0}, c_fpHeldMoves{0}, c_fpHeldLate{0}, c_fpAlong{0};

static void FpArmsFind(uint8_t* skel, size_t n) {  // under g_fpSkinLock
    g_fpArmsOk = false; for (auto& a : g_fpArm) a = FpArmSet{};
    uint8_t* joints = nullptr; std::vector<uint8_t> j(n * 0x10);
    if (!FpRead(&joints, skel + 0x28, 8) || !FpRead(j.data(), joints, j.size())) return;
    std::vector<std::string> name(n);
    for (size_t i = 0; i < n; ++i) {
        char t[48] = {}; uint8_t* a = *reinterpret_cast<uint8_t**>(j.data() + i * 0x10);
        for (int k = 0; a && k < 47 && FpRead(t + k, a + k, 1) && t[k] > 32 && t[k] < 127; ++k) {}
        t[47] = 0; for (char& ch : t) if (ch && !(ch > 32 && ch < 127)) ch = 0;
        name[i] = t;
    }
    g_fpHips = -1; for (size_t i = 0; i < n && g_fpHips < 0; ++i) if (name[i].find("_Hips") != std::string::npos) g_fpHips = int(i);
    {   // what goes with the legs and what with each part of the spine: by name, helper bones and cloth by what they hang on
        static const char* const kSpine[5] = {"_001_Hips", "_002_Spine", "_003_Spine", "_004_Spine", "_005_Spine"};
        bool all = true; for (int g = 0; g < 5; ++g) { g_fpSpine[g] = -1; for (size_t i = 0; i < n && g_fpSpine[g] < 0; ++i) if (name[i].find(kSpine[g]) != std::string::npos) g_fpSpine[g] = int(i); all = all && g_fpSpine[g] >= 0; }
        g_fpSeg.clear(); int count[5] = {}; std::string legs;
        if (all) {
            g_fpSeg.assign(n, 4);
            for (size_t i = 0; i < n; ++i) {
                const std::string& t = name[i]; const int p = *reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8); int g = -1;
                for (int k = 0; k < 5; ++k) if (g_fpSpine[k] == int(i)) g = k;
                if (g < 0) for (const char* w : {"Leg", "Foot", "Toe", "Heel", "Hips", "BeltWaist"}) if (t.find(w) != std::string::npos) g = 0;
                if (g < 0) for (const char* w : {"Arm", "Hand", "Shoulder", "Scapula", "Neck", "Head", "Elbow"}) if (t.find(w) != std::string::npos) g = 4;
                if (g < 0) g = i == 0 ? 0 : p > 0 && p < int(i) ? g_fpSeg[p] : t.find("_Spine") != std::string::npos ? 3 : p == 0 ? 0 : 4;
                g_fpSeg[i] = char(g); ++count[g]; if (g == 0 && legs.size() < 900) legs += " " + std::to_string(i) + ":" + t;
            }
        }
        if (n > 58) Log("FPB joint 58 (the pod off his chest): %s", name[58].c_str());
        Log("FPB waist: hips %d, spine %d %d %d %d, bones with each %d %d %d %d %d, below the waist:%s", g_fpHips, g_fpSpine[1], g_fpSpine[2], g_fpSpine[3], g_fpSpine[4], count[0], count[1], count[2], count[3], count[4], all ? legs.c_str() : " NAMES NOT FOUND, no twist");
    }
    bool ok = true;
    for (int h = 0; h < 2; ++h) {
        FpArmSet& a = g_fpArm[h];
        const std::string s = h ? "JNT_R_" : "JNT_L_";
        auto find = [&](const std::string& what) { for (size_t i = 0; i < n; ++i) if (name[i] == s + what) return int(i); return -1; };
        a.upper = find("B_001_Arm"); a.fore = find("B_002_Arm"); a.hand = find("B_003_Hand"); a.index = find("H_040_Index"); a.middle = find("H_030_Middle"); a.pinky = find("H_010_Pinky"); a.side = h ? 1.0f : -1.0f;
        if (a.upper < 0 || a.fore < 0 || a.hand < 0 || a.index < 0 || a.middle < 0 || a.pinky < 0) { ok = false; continue; }
        std::vector<int> part(n, -1); std::string l;
        // FP68: his clothes in the private room (the only ones with a joint for the handcuff) have a charm on the left bracelet, a joint without a parent that the game lets hang from its own hand (000 to 003 are the necklace)
        const bool room_ = h == 0 && std::any_of(name.begin(), name.end(), [](const std::string& t) { return t.find("_Handhcuf") != std::string::npos; });
        for (size_t i = 0; i < n; ++i) {
            const int p = *reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8); const std::string& t = name[i];
            const bool made = t.find("_PRO") != std::string::npos; bool helper = false;
            if (int(i) == a.upper) part[i] = 0; else if (int(i) == a.fore) part[i] = 1; else if (int(i) == a.hand) part[i] = 2;
            else if (made) {  // helper bones the game works out for the skin: by name
                if (t.compare(0, s.size(), s)) continue;
                if (t.find("_001_Arm") != std::string::npos) part[i] = 0;
                else if (t.find("_002_Arm") != std::string::npos || t.find("_002_Elbow") != std::string::npos || t.find("_003_Hand") != std::string::npos) { part[i] = 1; helper = true; }
            } else if (p >= 0 && p < int(i)) part[i] = part[p]; else if (room_ && p < 0 && t.find("_004_Cloth_PBD") != std::string::npos) part[i] = 2;
            if (part[i] < 0) continue;
            a.bones.push_back({int(i), part[i], helper});
            if (l.size() < 1400) l += " " + std::to_string(i) + ":" + t + (part[i] == 0 ? "(upper)" : part[i] == 1 ? "(fore)" : "(hand)");
        }
        Log("FPB %s arm, %zu bones:%s", h ? "right" : "left", a.bones.size(), l.c_str());
    }
    g_fpArmsOk = ok; g_fpTwins.clear();
    for (size_t i = 0; i < n; ++i) if (name[i].compare(0, 8, "JNT_L_H_") == 0) { const std::string t = "JNT_R_H_" + name[i].substr(8); for (size_t k = 0; k < n; ++k) if (name[k] == t) g_fpTwins.push_back({int(i), int(k)}); }
    if (!ok) Log("FPB Sam's arm bones were not found by name: his arms stay the game's");
}
// Under g_fpSkinLock, before anything else is done to the matrices.
// B: how the chest was turned before this (world), game: all bones as the game has them; turned: B is not nothing.
static void FpArms(uint8_t* bytes, size_t n, const double* at, const float* rot, int flip, const float* B, const float* game, bool turned) {
    using namespace fparm;
    static struct { uint8_t* mats = nullptr; std::vector<float> own, put; } kept[2];
    static double last = 0;
    if (!g_fpArmsOk || size_t(std::max(g_fpArm[0].bones.back().bone, g_fpArm[1].bones.back().bone)) >= n) return;
    float* m = reinterpret_cast<float*>(bytes);
    auto& kp = kept[flip & 1];
    const size_t nb = g_fpArm[0].bones.size() + g_fpArm[1].bones.size();
    auto each = [&](auto f) { size_t i = 0; for (const FpArmSet& a : g_fpArm) for (const FpArmBone& b : a.bones) f(i++, m + b.bone * 16); };
    if (kp.mats == bytes && kp.put.size() == nb * 16) {  // the game blended nothing new: go on from its own arms
        bool same = true; each([&](size_t i, float* x) { same = same && !memcmp(x, kp.put.data() + i * 16, 64); });
        if (same) each([&](size_t i, float* x) { memcpy(x, kp.own.data() + i * 16, 64); });
    }
    kp.mats = nullptr;
    const double now = Now();
    const float dt = float(std::clamp(now - last, 0.0, 0.1)); last = now;
    AcquireSRWLockShared(&g_fpHeadLock); FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    if (g_fpLeft == 1) {  // he is mirrored after this: so to the place that comes out at the player's hand
        for (int h = 0; h < 2; ++h) { FpMirV(rot, w.off[h]); FpMirV(rot, w.fingers[h]); FpMirV(rot, w.thumb[h]); }
        if (w.barOk) { FpMirV(rot, w.barF); FpMirV(rot, w.barU); Axes(w.barF, w.barU, w.bar); MulT(w.bar0, w.bar, w.aim); }
    }
    float back[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) back[r * 3 + c] = rot[c * 3 + r];
    bool any = false;
    struct { bool ok = false; float a0[9], p0[3], a1[9], p1[3]; } gun_;  // the weapon as the game has it and as it is drawn, from Sam's place
    static struct { bool have = false; float v[9]; } spots[256];         // where the game's left hand holds each weapon: wrist, fingers, thumb in the weapon's own axes
    static float grab = 0; bool onSpot = false;
    for (int h : {1, 0}) {
        const FpArmSet& a = g_fpArm[h]; const float* hm = m + a.hand * 16;
        FpHandNow v{}; float ax[9];
        const float* gm = (turned ? game : m) + a.hand * 16;
        if (!Axes(gm, gm + 4, ax)) continue;
        for (int k = 0; k < 3; ++k) v.at[k] = at[k];
        Turn(gm + 12, rot, v.off); Mul(ax, rot, v.ax);
        if (turned) { v.moved = true; Turn(hm + 12, rot, v.to); memcpy(v.d, B, 36); }
        v.t = now;
        static fpladder::Ladder ladder; static struct { bool on = false, take = false; float w = 0; fpladder::Pose p; } rung[2];  // FP63
        const bool climbs = g_fpAction.load() == 19;
        if (climbs) {  // where the game's own hand rests is a rung
            const float* q = turned ? game : m; fpladder::Pose p; float in_[3], ac[3], side[3] = {rot[0], rot[1], 0}; Norm(side);
            for (int k = 0; k < 3; ++k) { p.wrist[k] = at[k] + v.off[k]; in_[k] = q[a.middle * 16 + 12 + k] - q[a.hand * 16 + 12 + k]; ac[k] = q[a.index * 16 + 12 + k] - q[a.pinky * 16 + 12 + k]; }
            Turn(in_, rot, p.fingers); Turn(ac, rot, p.thumb); const bool had = ladder.ok; ladder.See(h, p, side, now);
            static int says = 0; if (ladder.ok && !had && says++ < 40) Log("FPB ladder: rungs known, its lean %.3f %.3f %.3f", ladder.up[0], ladder.up[1], ladder.up[2]);
        }
        FpJointNow js[64]; const size_t nj = std::min(a.bones.size(), size_t(64));
        for (size_t i = 0; i < nj; ++i) {
            const float* b = (turned ? game : m) + a.bones[i].bone * 16; float t[9]; FpJointNow& q = js[i]; q = FpJointNow{};
            if (!Axes(b, b + 4, t)) continue;
            Mul(t, rot, t); for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) q.back[r * 3 + c] = t[c * 3 + r];
            for (int k = 0; k < 3; ++k) q.at[k] = at[k];
            Turn(b + 12, rot, q.off); q.hand = a.bones[i].part == 2 ? h : -1; q.t = now;
        }
        const bool want = g_fpOn && g_fpArms && !g_fpArmsGame.load() && now - w.t < 0.25 && w.on[h];
        g_fpArmW[h] = g_fpOn ? std::clamp(g_fpArmW[h] + (want ? dt : -dt) * 5.0f, 0.0f, 1.0f) : 0.0f;
        if (g_fpArmW[h] > 0) {
            if (!any) { any = true; kp.own.resize(nb * 16); each([&](size_t i, float* x) { memcpy(kp.own.data() + i * 16, x, 64); }); }
            FpArmGoal g; FpArmMove mv;
            Turn(w.off[h], back, g.wrist); Turn(w.fingers[h], back, g.fingers); Turn(w.thumb[h], back, g.thumb);
            const float s = g_fpArmW[h]; g.weight = s * s * (3 - 2 * s);
            if (h == 0) {  // FP62: on the weapon the hand goes to the spot where the game's own hand holds it
                const int kind = g_fpGunKind.load() & 255; const bool on = gun_.ok && kind && kind != 0x29 && XrSteady() && !g_fpGrip.load(); static int kindWas = 0; if (kind != kindWas) { kindWas = kind; grab = 0; }
                if (gun_.ok && kind && w.aimed) {
                    static float seen[9] = {}; static double since = 0; float n[9], d[3], in_[3], ac[3], gap = 0; const float* q = turned ? game : m;
                    for (int k = 0; k < 3; ++k) { d[k] = v.off[k] - gun_.p0[k]; in_[k] = q[a.middle * 16 + 12 + k] - q[a.hand * 16 + 12 + k]; ac[k] = q[a.index * 16 + 12 + k] - q[a.pinky * 16 + 12 + k]; }
                    Turn(in_, rot, in_); Turn(ac, rot, ac); for (int k = 0; k < 3; ++k) { n[k] = Dot(d, gun_.a0 + k * 3); n[3 + k] = Dot(in_, gun_.a0 + k * 3); n[6 + k] = Dot(ac, gun_.a0 + k * 3); }
                    for (int k = 0; k < 9; ++k) gap = std::max(gap, std::fabs(n[k] - seen[k]) * (k < 3 ? 1.0f : 0.5f));
                    if (gap > 0.012f) { memcpy(seen, n, 36); since = now; }
                    else if (now - since > 0.35 && std::fabs(n[0]) < 0.25f && std::fabs(n[2]) < 0.30f && n[1] > -0.25f && n[1] < 0.75f) {
                        const bool had = spots[kind].have; memcpy(spots[kind].v, n, 36); spots[kind].have = true; static int says = 0;
                        if (!had && says++ < 60) Log("FPB left hand's spot on weapon %02x: {%.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff}", kind, n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8]);
                    }
                }
                grab = std::clamp(grab + (on && spots[kind].have ? dt : -dt) * 8.0f, 0.0f, 1.0f); onSpot = grab > 0.5f && w.aimed;
                if (grab > 0 && gun_.ok && spots[kind].have) {
                    float p[3], f[3], t[3], e = grab * grab * (3 - 2 * grab); Turn(spots[kind].v, gun_.a1, p); Turn(spots[kind].v + 3, gun_.a1, f); Turn(spots[kind].v + 6, gun_.a1, t); for (int k = 0; k < 3; ++k) p[k] += gun_.p1[k];
                    Turn(p, back, p); Turn(f, back, f); Turn(t, back, t); Norm(f); Norm(t); Norm(g.fingers); Norm(g.thumb);
                    for (int k = 0; k < 3; ++k) { g.wrist[k] += (p[k] - g.wrist[k]) * e; g.fingers[k] += (f[k] - g.fingers[k]) * e; g.thumb[k] += (t[k] - g.thumb[k]) * e; }
                }
            }
            {   // a hand that closes on a ladder goes to the nearest rung, the way Sam's own holds it, and stays there while he moves
                auto& u = rung[h]; const bool holds = climbs && (XrClimbHands() >> h & 1);
                if (holds && !u.on && want) { double hand[3]; for (int k = 0; k < 3; ++k) hand[k] = at[k] + w.off[h][k]; u.take = ladder.Take(h, hand, u.p); static int says = 0; if (says++ < 200) Log("FPB %s hand closes on the ladder: %s", h ? "right" : "left", u.take ? "on a rung" : "no rung near"); }
                u.on = holds && (u.on || want); float d[3], gap = 0; for (int k = 0; k < 3; ++k) { d[k] = float(u.p.wrist[k] - at[k]); gap += (d[k] - w.off[h][k]) * (d[k] - w.off[h][k]); }
                if (u.w > 0 && gap > 0.6f * 0.6f) u.take = false;  // pulled off
                u.w = std::clamp(u.w + (holds && u.take ? dt : -dt) * 9.0f, 0.0f, 1.0f);
                if (u.w > 0 && gap < 1) {
                    float p[3], f[3], t[3]; const float e = u.w * u.w * (3 - 2 * u.w); Turn(d, back, p); Turn(u.p.fingers, back, f); Turn(u.p.thumb, back, t); Norm(f); Norm(t); Norm(g.fingers); Norm(g.thumb);
                    for (int k = 0; k < 3; ++k) { g.wrist[k] += (p[k] - g.wrist[k]) * e; g.fingers[k] += (f[k] - g.fingers[k]) * e; g.thumb[k] += (t[k] - g.thumb[k]) * e; }
                }
            }
            if (h == 1 && w.aimW > 0) { g.aimW = w.aimW; float t[9], aim[9]; memcpy(aim, w.aim, 36);
                AcquireSRWLockShared(&g_fpHeadLock); const auto rig = g_fpRig; ReleaseSRWLockShared(&g_fpHeadLock);
                if (w.barOk && now - rig.t < 0.25) for (size_t i = 0; i < nj; ++i) if (a.bones[i].bone == rig.joint && js[i].t != 0) {  // from where the barrel is in this very frame, nothing eased: it cannot trail the hand
                    float jx[9], gun[9], b0[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) jx[r * 3 + c] = js[i].back[c * 3 + r];
                    Mul(rig.rot, jx, gun); if (Axes(gun + 3, gun + 6, b0)) MulT(b0, w.bar, aim);
                }
                MulT(B, aim, t); Mul(rot, t, t); Mul(t, back, g.aim); }
            if (FpArmSolve(m, a, g, &mv)) { v.moved = true; Turn(mv.to, rot, v.to); float t[9]; Mul(back, mv.d, t); Mul(t, rot, t); Mul(B, t, v.d); ++c_fpArms; }
        }
        for (size_t i = 0; i < nj && v.moved; ++i) {
            const float* b = m + a.bones[i].bone * 16; float t[9]; if (js[i].t == 0 || !Axes(b, b + 4, t)) continue;
            Mul(t, rot, js[i].ax); Turn(b + 12, rot, js[i].to); js[i].moved = true;
        }
        if (h == 1) {
            AcquireSRWLockShared(&g_fpHeadLock); const auto rig = g_fpRig; ReleaseSRWLockShared(&g_fpHeadLock);
            for (size_t i = 0; i < nj; ++i) if (now - rig.t < 0.25 && a.bones[i].bone == rig.joint && js[i].t != 0) {
                float jx[9], o[3]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) jx[r * 3 + c] = js[i].back[c * 3 + r];
                gun_.ok = true; Mul(rig.rot, jx, gun_.a0); Turn(rig.rel, jx, o); for (int k = 0; k < 3; ++k) gun_.p0[k] = js[i].off[k] + o[k];
                if (js[i].moved) { Mul(rig.rot, js[i].ax, gun_.a1); Turn(rig.rel, js[i].ax, o); for (int k = 0; k < 3; ++k) gun_.p1[k] = js[i].to[k] + o[k]; } else { memcpy(gun_.a1, gun_.a0, 36); memcpy(gun_.p1, gun_.p0, 12); }
            }
        }
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpHands[h] = v; for (size_t i = 0; i < nj; ++i) if (a.bones[i].bone < kFpJoints) g_fpJoints[a.bones[i].bone] = js[i]; ReleaseSRWLockExclusive(&g_fpHeadLock);
    }
    {   // the left hand closes round what it holds, like the right one round the weapon
        static float shut = 0; const bool hold = g_fpOn && g_fpArmW[0] > 0.5f && now - g_fpHeldAt[1].load() < 0.5 && (g_fpGrip.load() || (XrSteady() && !onSpot));
        shut = std::clamp(shut + (hold ? dt : -dt) * 7.0f, 0.0f, 1.0f);
        if (any && shut > 0) { const bool good = FpArmMirror(m, g_fpArm[0], g_fpArm[1], g_fpTwins, shut * shut * (3 - 2 * shut)); static int says = 0; static bool was = true; if (good != was || !says) { was = good; if (says++ < 5) Log("FPB left hand closed like the right one: %s, %zu bones", good ? "yes" : "NO, the hands are not mirror images", g_fpTwins.size()); } }
    }
    if (any) { kp.put.resize(nb * 16); each([&](size_t i, float* x) { memcpy(kp.put.data() + i * 16, x, 64); }); kp.mats = bytes; }
}
// The other joints: only while the body is turned. Not the arms (above) and not neck and head, whose hats go with the player's head.
static void FpBodyJoints(const uint8_t* bytes, size_t n, const double* at, const float* rot, const float* B, const float* from, const float* to, const float* game, bool turned) {
    using namespace fparm;
    static bool was = false;
    if (!turned && !was) return;
    was = turned;
    const float* m = reinterpret_cast<const float*>(bytes); std::vector<char> skip(kFpJoints, 0); const double now = Now();
    for (int i = kFpNeck1; i <= kFpHead + 3; ++i) skip[i] = 1;
    for (const FpMoveBone& b : g_fpMoveBones) if (b.bone < kFpJoints) skip[b.bone] = 1;
    if (g_fpArmsOk) for (const FpArmSet& a : g_fpArm) for (const FpArmBone& b : a.bones) if (b.bone < kFpJoints) skip[b.bone] = 1;
    AcquireSRWLockExclusive(&g_fpHeadLock);
    for (int i = 0; i < kFpJoints && i < int(n); ++i) {
        if (skip[i]) continue;
        FpJointNow q{}; const float* b = m + i * 16, *g = game + i * 16; float t[9], o[9];
        if (turned && (i >= int(g_fpSeg.size()) || g_fpSeg[i] != 0) && Axes(b, b + 4, t) && Axes(g, g + 4, o)) {  // hips and legs are the game's
            Mul(o, rot, o); for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) q.back[r * 3 + c] = o[c * 3 + r];
            memcpy(q.at, at, 24); Turn(g + 12, rot, q.off); Turn(b + 12, rot, q.to); Mul(t, rot, q.ax); q.hand = -1; q.moved = true; q.t = now;
        }
        g_fpJoints[i] = q;
    }
    g_fpTurnNow.on = turned; memcpy(g_fpTurnNow.at, at, 24); memcpy(g_fpTurnNow.b, B, 36); memcpy(g_fpTurnNow.from, from, 12); memcpy(g_fpTurnNow.to, to, 12); g_fpTurnNow.t = now;
    ReleaseSRWLockExclusive(&g_fpHeadLock);
}
static FpHandNow FpHandGet(int h) { AcquireSRWLockShared(&g_fpHeadLock); const FpHandNow v = g_fpHands[h]; ReleaseSRWLockShared(&g_fpHeadLock); return v; }
// A place that belongs to what the right hand holds (a laser's start) goes along with it.
static void FpWithHandOwn(double* p);
static void FpWithHand(double* p) {
    FpWithHandOwn(p); if (g_fpLeft != 1) return;
    AcquireSRWLockShared(&g_fpHeadLock); const FpMirror m = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock); if (Now() - m.t > 0.25) return;
    float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(p[k] - m.at[k]); FpMirV(m.n, d); for (int k = 0; k < 3; ++k) p[k] = m.at[k] + d[k];
}
static void FpWithHandOwn(double* p) {
    const FpHandNow v = FpHandGet(1);
    if (!v.moved || Now() - v.t > 0.25) return;
    float d[3], o[3]; for (int k = 0; k < 3; ++k) d[k] = float(p[k] - v.at[k] - v.off[k]);
    if (!(fparm::Dot(d, d) < 1.2f * 1.2f)) return;
    fparm::Turn(d, v.d, o);
    for (int k = 0; k < 3; ++k) p[k] = v.at[k] + v.to[k] + o[k];
}
// Does a place belong to what the right hand holds, and is that hand somewhere else than the game thinks?
static bool FpByHand(const double* p) {
    const FpHandNow v = FpHandGet(1);
    if (!v.moved || Now() - v.t > 0.25) return false;
    float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(p[k] - v.at[k] - v.off[k]);
    return fparm::Dot(d, d) < 1.2f * 1.2f;
}
// What a model hangs on. Every piece on Sam (gloves, cuffs, armour, hats, a gun in his hand) is an entity below his, placed by an
// AttachToHelperMover (entity +0xb0): +0x48 the entity it moves, +0xb8 the one it follows (+0x20), +0x108 the joint in that one's
// skeleton. Read live in FP28 (tools/live_watch.py): the numbers are those of Sam's 181 joints. Parts of a gun hang below the gun.
struct FpHang { int joint = -1, odr = 0; bool weapon = false, gun = false, loose = false, on = false, far_ = false; };  // joint: Sam's, -1 not known; on: below Sam and close to him; far_: below him, but a thing he pulls
static uint8_t* FpExe() { static uint8_t* const b = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); return b; }
static void FpCockTick(uint8_t* rec); static void FpMagModel(uint8_t* mr, const FpPlace& at); static void FpMagWhere(uint8_t* mr, FpPlace& to); static void FpMagTick(uint8_t* sam, uint8_t* hold, uint8_t* rec);  // fp_mag.inc
// The scanner: two entities of its own in Sam's weapon holder [Sam+0x54c8], the arm (+0x4c88, 0x20 into it) on Sam and the head (+0x4ca0) on the arm.
static std::atomic<uint8_t*> g_fpOdrArm{nullptr}, g_fpOdrBody{nullptr};
struct FpOdrNow { double t = 0; float from[3], to[3], b = 0; FpOdr o; };  // under g_fpHeadLock; from, to: its head, off Sam's place; b: the chest's turn
static FpOdrNow g_fpOdrNow;
static FpHang FpHangOfEntity(uint8_t* e) {
    FpHang r; uint8_t* up = nullptr, *mover = nullptr, *vt = nullptr, *sam = RpGetSam();
    if (!sam || !e || e == sam) return r;
    { uint8_t* const arm = g_fpOdrArm.load(), *const body = g_fpOdrBody.load(), *q = e; for (int i = 0; arm && i < 4 && q && q != sam; ++i) { if (q == body) { r.odr = 2; break; } if (q == arm) { r.odr = 1; break; } if (!FpRead(&q, q + 0x70, 8)) break; } }
    { int s = 0; if (FpRead(&vt, e, 8) && vt == FpExe() + 0x3df0420 && FpRead(&s, e + 0x3c0, 4) && s == 3) return r; }  // a magazine that fell is nobody's
    for (int i = 0; i < 6; ++i) {
        if (!FpRead(&vt, e, 8) || !FpRead(&up, e + 0x70, 8)) return r;
        if (!up) { r.loose = FpRead(&mover, e + 0xb0, 8) && !mover; return r; }
        r.weapon = r.weapon || vt == FpExe() + 0x3d9c860;  // DSWeaponEntity
        if (i == 0) r.gun = r.weapon;  // the weapon itself, not a part below it
        if (up == sam) break;
        e = up;
    }
    if (up == sam) {
        double a[3], b[3]; const bool ok = FpRead(a, e + 0xc8, 24) && FpRead(b, sam + 0xc8, 24);
        r.on = ok && (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) < 1.1 * 1.1; r.far_ = ok && !r.on;
    }
    uint8_t* of = nullptr, *to = nullptr; int j = -1;
    if (up == sam && FpRead(&mover, e + 0xb0, 8) && !mover) { r.loose = true; return r; }
    if (up != sam || !mover || !FpRead(&of, mover + 0x48, 8) || of != e || !FpRead(&to, mover + 0xb8, 8) || to != sam + 0x20 || !FpRead(&j, mover + 0x108, 4)) return r;
    if (j >= 0 && j < kFpJoints) r.joint = j;
    return r;
}
static FpHang FpHangOf(uint8_t* mr) {
    uint8_t* model = nullptr, *e = nullptr;
    return FpRead(&model, mr + 0x20, 8) && model && FpRead(&e, model + 0x48, 8) ? FpHangOfEntity(e) : FpHang{};
}
// A model without a joint of Sam's in the game's records: does it belong to him? Below him, or it keeps its place on him while he walks (cargo is not
// always an entity below his).
static bool FpAlong(uint8_t* mr, const FpHang& hang) {
    struct Rec { uint8_t* mr = nullptr; double t = 0, from[3]; FpHeld h; bool said = false; };
    static Rec recs[96]; static SRWLOCK lock = SRWLOCK_INIT; static std::atomic<int> says{0};
    if (*reinterpret_cast<uint8_t**>(mr + 0x28) == g_fpRep.load() || hang.far_) return false;
    if (hang.on) return true;
    double sam[3]; bool shown; const FpHeadNow h = FpHeadGet(); const double now = Now();
    if (now - h.t > 0.25 || !FpSamPos(sam, &shown)) return false;
    const FpPlace g = FpHatPlace(mr, FpHatOf(mr, false)); float p[3], b[3]; double q = 0;
    for (int k = 0; k < 3; ++k) { p[k] = float(g.p[k] - sam[k]); if (k < 2) q += p[k] * p[k]; }
    if (!(q < 1.1 * 1.1) || std::fabs(p[2]) > 3) return false;
    const float ax[9] = {std::sin(h.yaw), -std::cos(h.yaw), 0, std::cos(h.yaw), std::sin(h.yaw), 0, 0, 0, 1};
    AcquireSRWLockExclusive(&lock);
    Rec* e = nullptr, *room = &recs[0];
    for (Rec& r : recs) { if (r.mr == mr) { e = &r; break; } if (r.t < room->t) room = &r; }
    if (!e || now - e->t > 0.5) { if (!e) e = room; *e = Rec{}; e->mr = mr; memcpy(e->from, sam, 24); }
    e->t = now;
    for (int k = 0; k < 3; ++k) b[k] = float(sam[k] - e->from[k]);
    const bool held = e->h.Step(p, g.a, ax, b, ax); const bool fresh = held && !e->said; if (held) e->said = true;
    ReleaseSRWLockExclusive(&lock);
    if (fresh && says++ < 60) Log("FPB carried by Sam: %p, %.2f m from him, bones%s", mr, std::sqrt(q), FpBonesOf(mr).c_str());
    return held;
}
static bool FpAlongPut(uint8_t* mr, FpHat* moved) {
    FpTurnNow t; if (!FpTurnGet(t)) return false;
    if (!moved && !(moved = FpHatOf(mr, true))) return false;
    const FpPlace given = FpHatPlace(mr, moved), to = FpTurnPlace(t, given);
    if (given.p[2] - t.at[2] < 0.55) return false;  // with the legs
    FpHatPut(mr, to, true); FpRepPut(mr, moved, given, to); moved->mine = to; ++c_fpAlong;
    return true;
}
static bool FpOdrGet(FpOdrNow& n) { AcquireSRWLockShared(&g_fpHeadLock); n = g_fpOdrNow; ReleaseSRWLockShared(&g_fpHeadLock); return g_fpOn && Now() - n.t < 0.25; }
// kind 1 the arm, 2 the head and what hangs on it. The head points where the game points it while it works.
static bool FpOdrPlace(int kind, const FpPlace& g, FpPlace& o) {
    FpOdrNow n; double s[3]; bool shown; if (!FpOdrGet(n) || !FpSamPos(s, &shown)) return false;
    const auto yaw = [](const float* a, float by, float* r) { const float c = std::cos(by), q = std::sin(by), m[9] = {c, q, 0, -q, c, 0, 0, 0, 1}; FpMul3(a, m, r); };
    float v[3], w[3]; for (int k = 0; k < 3; ++k) v[k] = float(g.p[k] - s[k]);
    if (kind == 1) {
        FpTurnNow t; o = g; if (FpTurnGet(t)) o = FpTurnPlace(t, g);
        for (int k = 0; k < 3; ++k) v[k] = float(o.p[k] - s[k]);
        n.o.Place(v, w); float a[9]; yaw(o.a, n.o.Turned(), a); memcpy(o.a, a, 36);
    } else {
        const float by = n.b * (1 - n.o.act), c = std::cos(by), q = std::sin(by); yaw(g.a, by, o.a);
        for (int k = 0; k < 3; ++k) v[k] -= n.from[k];
        w[0] = n.to[0] + c * v[0] - q * v[1]; w[1] = n.to[1] + q * v[0] + c * v[1]; w[2] = n.to[2] + v[2];
    }
    for (int k = 0; k < 3; ++k) o.p[k] = s[k] + w[k];
    return true;
}
static bool FpOdrModel(uint8_t* mr, int kind) {
    FpHat* moved = FpHatOf(mr, false); if (!moved && !(moved = FpHatOf(mr, true))) return false;
    const FpPlace given = FpHatPlace(mr, moved); FpPlace to;
    if (!FpOdrPlace(kind, given, to)) return false;
    FpHatPut(mr, to, true); FpRepPut(mr, moved, given, to); moved->mine = to; return true;
}
// Once a frame, with the player's eyes off Sam's place.
static void FpOdrTick(const float* eye, float gaze, float side, float dt) {
    static FpOdr o; FpOdrNow n; uint8_t* sam = RpGetSam(), *hold = nullptr, *arm = nullptr, *body = nullptr; double s[3], a[3], b[3];
    if (!sam || !FpRead(&hold, sam + 0x54c8, 8) || !hold || !FpRead(&arm, hold + 0x4c88, 8) || !FpRead(&body, hold + 0x4ca0, 8) || !arm || !body) { g_fpOdrArm = nullptr; g_fpOdrBody = nullptr; g_fpOdrAct = 0; return; }
    arm -= 0x20; body -= 0x20; g_fpOdrArm = arm; g_fpOdrBody = body;
    if (!FpRead(s, sam + 0xc8, 24) || !FpRead(a, arm + 0xc8, 24) || !FpRead(b, body + 0xc8, 24)) return;
    float ar[3], bo[3]; double q = 0; for (int k = 0; k < 3; ++k) { ar[k] = float(a[k] - s[k]); n.from[k] = bo[k] = float(b[k] - s[k]); q += bo[k] * bo[k]; }
    if (!(q < 9.0)) return;
    FpTurnNow t; if (FpTurnGet(t)) { float v[3]; for (int k = 0; k < 3; ++k) v[k] = n.from[k] - t.from[k]; for (int c = 0; c < 3; ++c) bo[c] = t.to[c] + v[0] * t.b[c] + v[1] * t.b[3 + c] + v[2] * t.b[6 + c]; n.b = std::atan2(t.b[1], t.b[0]); }
    const bool was = o.works; o.Step(bo, ar, eye, gaze, side, g_fpOdrView != 0, g_fpOdrDeg / 57.2958f, dt); o.Place(bo, n.to); n.o = o; n.t = Now(); g_fpOdrAct = o.act;
    AcquireSRWLockExclusive(&g_fpHeadLock); g_fpOdrNow = n; ReleaseSRWLockExclusive(&g_fpHeadLock);
    static int says = 0; if (was != o.works && says++ < 100) Log("FPB scanner %s; chest turned %.0f degrees, brought round %.0f", o.works ? "works" : "folded", n.b * 57.2958f, o.turn * 57.2958f);
}
// Which objects of the game an entity's drawing side holds (their types), for the log: what the message table at rep +0x208 points to.
static std::string FpRepParts(uint8_t* rep) {
    std::string l; std::vector<uint8_t*> seen; uint8_t* p[8] = {}; char t[32];
    if (!FpRead(p, rep + 0x208, sizeof p)) return l;
    for (uint8_t* a : p) {
        uint8_t* q[48] = {}; if (!a || reinterpret_cast<uintptr_t>(a) < 0x10000 || !FpRead(q, a, sizeof q)) continue;
        for (uint8_t* o : q) {
            uint8_t* vt = nullptr; if (reinterpret_cast<uintptr_t>(o) < 0x10000 || (reinterpret_cast<uintptr_t>(o) & 7) || !FpRead(&vt, o, 8)) continue;
            if (vt < FpExe() + 0x3b3a000 || vt >= FpExe() + 0x4560000 || std::find(seen.begin(), seen.end(), vt) != seen.end() || seen.size() > 12) continue;
            seen.push_back(vt); sprintf_s(t, " %llx", (unsigned long long)(vt - FpExe())); l += t;
        }
    }
    return l;
}
// Right after the game set an entity's shown place for the frame and before anything that draws for it reads that place (call at exe+0x237567d). Only
// entities without a model: models are moved by themselves, with their owner's place.
static std::atomic<uint32_t> c_fpRepMoves{0};
static void FpRepPlace(uint8_t* rep) {
    if (!g_fpOn || !rep || rep == g_fpRep.load()) return;
    FpPlace r; memcpy(&r, rep + 0xa0, 60);
    const FpHeadNow h = FpHeadGet(); double q = 0; for (int k = 0; k < 3; ++k) q += (r.p[k] - h.at[k]) * (r.p[k] - h.at[k]);
    if (!(q < 4.0) || (*reinterpret_cast<uint32_t*>(rep + 0x1a4) & 8)) return;  // far away, or its place is not made new
    uint8_t* e = *reinterpret_cast<uint8_t**>(rep + 0x80), *model = nullptr;
    if (!e || !FpRead(&model, e + 0xb8, 8) || model) return;
    const FpHang hang = FpHangOfEntity(e);
    if (hang.odr) { FpPlace o; if (FpOdrPlace(hang.odr, r, o)) { memcpy(rep + 0xa0, &o, 60); ++c_fpRepMoves; return; } }
    if (hang.joint < 0) { FpTurnNow t; if (hang.on && FpTurnGet(t) && r.p[2] - t.at[2] >= 0.55) { const FpPlace o = FpTurnPlace(t, r); memcpy(rep + 0xa0, &o, 60); ++c_fpRepMoves; } return; }
    AcquireSRWLockShared(&g_fpHeadLock); const FpJointNow v = g_fpJoints[hang.joint]; ReleaseSRWLockShared(&g_fpHeadLock);
    if (!v.moved || Now() - v.t > 0.25) return;
    float d[9], w[3], o[3]; fparm::Mul(v.back, v.ax, d);
    for (int k = 0; k < 3; ++k) w[k] = float(r.p[k] - v.at[k] - v.off[k]);
    if (!(fparm::Dot(w, w) < 1.5f * 1.5f)) return;
    fparm::Turn(w, d, o); fparm::Mul(r.a, d, r.a);
    for (int k = 0; k < 3; ++k) r.p[k] = v.at[k] + v.to[k] + o[k];
    memcpy(rep + 0xa0, &r, 60); ++c_fpRepMoves;
    static std::atomic<uint8_t*> said[32]; static std::atomic<int> says{0}; bool known = false; for (auto& s : said) known = known || s.load() == rep;
    if (!known && says.load() < 60) {
        const int i = says++; said[i & 31] = rep; uint8_t* vt = nullptr, *up = nullptr, *uvt = nullptr; FpRead(&vt, e, 8); FpRead(&up, e + 0x70, 8); if (up) FpRead(&uvt, up, 8);
        Log("FPB hand thing without a model: entity type %llx below %llx, joint %d%s, %.0f cm from the joint, drawn by%s", (unsigned long long)(vt - FpExe()), (unsigned long long)(uvt ? uvt - FpExe() : 0), hang.joint, hang.weapon ? ", of a weapon" : "", std::sqrt(fparm::Dot(w, w)) * 100, FpRepParts(rep).c_str());
    }
}
// The rounds in the weapon in Sam's hand, read the way the game's own "may it reload" does (exe+0x27915e0, 0x29144f0): his weapon holder [Sam+0x54c8], in it
// the slot in use (+0x1c78, 0x70 apart, the weapon's record at +0xd0), in that the magazine in use (+0x2f8, 0x40 apart): rounds u16 behind +0x50, how many it
// takes at +0x58 behind +0x28. A type of 0 or 0x5d is no weapon. Spare rounds by kind: holder +0x1c7c, 20 bytes apart, kind at +0x21.
static std::atomic<double> g_fpLouAsk{0};  // the game offers "Soothe Lou" (fp_grab.inc)
static void FpPodTick();
static void FpAmmoTick(uint8_t* sam) {
    FpPodTick();
    uint8_t *hold = nullptr, *rec = nullptr, *cfg = nullptr, *left = nullptr, slot = 0xff, type = 0, mag = 0xff, kind = 0; uint16_t n = 0; int full = 0, spare = -1;
    const bool ok = sam && Now() - g_fpHeldAt[1].load() < 0.5 && FpRead(&hold, sam + 0x54c8, 8) && hold && FpRead(&slot, hold + 0x1c78, 1) && slot < 63 && FpRead(&rec, hold + 0xd0 + slot * 0x70, 8) && rec
        && FpRead(&type, rec + 0x12, 1) && type && type != 0x5d && FpRead(&mag, rec + 0x2f8, 1) && mag < 8 && FpRead(&cfg, rec + mag * 0x40 + 0x28, 8) && cfg && FpRead(&left, rec + mag * 0x40 + 0x50, 8) && left
        && FpRead(&full, cfg + 0x58, 4) && full > 0 && full <= 9999 && FpRead(&n, left, 2) && n <= 9999;
    if (ok && FpRead(&kind, rec + mag * 0x40 + 0x21, 1) && !FpRead(&spare, hold + 0x1c7c + kind * 20, 4)) spare = -1;
    {   // FP68: the strand is no weapon entity: nothing of it is seen in the hand, only the slot in use says so
        uint8_t *h_ = nullptr, *r_ = nullptr, s_ = 0xff, t_ = 0; const bool in_ = sam && FpRead(&h_, sam + 0x54c8, 8) && h_ && FpRead(&s_, h_ + 0x1c78, 1) && s_ < 63 && FpRead(&r_, h_ + 0xd0 + s_ * 0x70, 8) && r_ && FpRead(&t_, r_ + 0x12, 1);
        if (in_ && t_ == 0x29) { rec = r_; type = t_; }
        static int was_ = -1, says_ = 0; const int now_ = in_ ? s_ << 8 | t_ : -1; if (now_ != was_ && says_++ < 200) { was_ = now_; Log("FPB slot in use: %d, type %02x", in_ ? s_ : -1, t_); }
    }
    { static double k_ = 0; if (rec && type && type != 0x5d) { g_fpGunKind = type; k_ = Now(); } else if (Now() - k_ > 0.5) g_fpGunKind = 0; }
    XrSetStrand((g_fpGunKind.load() & 255) == 0x29); { const int k = g_fpGunKind.load() & 255; XrSetPlant(k == 0x31 || k == 0x34); XrSetSpray(k == 0x0c); } g_fpGunOut = ok; g_fpRounds = ok ? n : -1; XrSetAmmo(ok ? (g_fpMagNow.load() == 1 ? 0 : n) : -1, ok ? full : 0); FpMagTick(sam, hold, ok ? rec : nullptr); FpCockTick(ok ? rec : nullptr);
    static int was = -2, says = 0; static uint8_t* recWas = nullptr; const int now = ok ? n : -1;
    if ((now != was || (ok && rec != recWas)) && says++ < 300) { if (ok) Log("FPB ammo: %d of %d in the weapon (type %02x, slot %d, magazine %d), spare %d", n, full, type, slot, mag, spare); else Log("FPB ammo: no weapon with rounds in the hand"); }
    static int kindWas = -1, kinds = 0; if (g_fpGunKind != kindWas && kinds++ < 200) { kindWas = g_fpGunKind; Log("FPB in the hand: type %02x%s", kindWas, ok ? "" : ", counts no rounds"); }
    was = now; recWas = ok ? rec : nullptr;
}
// The gun in the hand, where the game has it; under g_fpHeadLock.
static struct { double p[3]; int joint; double t; double gp[3]; float a[9]; double at; } g_fpHeldGun{};  // gp, a, at: the weapon itself, a + 3 along its barrel, a + 6 up (read live 12-29)
// The weapon in the right hand as the game holds it. False: none.
static bool FpGunNow(double* p, float* a) {
    AcquireSRWLockShared(&g_fpHeadLock); const auto g = g_fpHeldGun; const int hand = g.joint >= 0 && g.joint < kFpJoints ? g_fpJoints[g.joint].hand : -1; ReleaseSRWLockShared(&g_fpHeadLock);
    if (g.at == 0 || Now() - g.at > 0.25 || hand != 1) return false;
    memcpy(p, g.gp, 24); memcpy(a, g.a, 36); return true;
}
// Something by the gun that nothing in the game's records ties to it (what is loaded, a cable): it belongs to the hand when it keeps its place in
// the hand's own axes while the hand moves. Only things without any mover of their own, only near a gun that is held. -1: no.
static int FpLoose(uint8_t* mr, const FpHang& hang) {
    using namespace fparm;
    struct Rec { uint8_t* mr = nullptr; double t = 0; FpHeld h; bool said = false; };
    static Rec recs[48]; static SRWLOCK lock = SRWLOCK_INIT; static std::atomic<int> says{0};
    const double now = Now();
    AcquireSRWLockShared(&g_fpHeadLock); const auto gun = g_fpHeldGun; const FpJointNow v = gun.joint >= 0 && gun.joint < kFpJoints ? g_fpJoints[gun.joint] : FpJointNow{}; ReleaseSRWLockShared(&g_fpHeadLock);
    if (gun.t == 0 || now - gun.t > 0.25 || now - v.t > 0.25) return -1;
    const FpPlace given = FpHatPlace(mr, FpHatOf(mr, false));
    double q = 0; for (int k = 0; k < 3; ++k) q += (given.p[k] - gun.p[k]) * (given.p[k] - gun.p[k]);
    if (!(q < 0.7 * 0.7)) return -1;
    float axes[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) axes[r * 3 + c] = v.back[c * 3 + r];
    double sam[3]; bool shown; const bool haveSam = FpSamPos(sam, &shown);
    float d[2][3]; for (int s = 0; s < 2; ++s) for (int k = 0; k < 3; ++k) d[s][k] = float(given.p[k] - (s && haveSam ? sam[k] : v.at[k]) - v.off[k]);
    AcquireSRWLockExclusive(&lock);
    Rec* e = nullptr, *room = &recs[0];
    for (Rec& r : recs) { if (r.mr == mr) { e = &r; break; } if (r.t < room->t) room = &r; }
    if (!e) { *room = Rec{}; room->mr = mr; e = room; }
    if (now - e->t > 0.5) e->h = FpHeld{};
    e->t = now;
    int pick = 0;
    if (e->h.ok) { float g[2] = {}; for (int s = 0; s < 2; ++s) for (int k = 0; k < 3; ++k) { const float x = Dot(d[s], axes + k * 3) - e->h.rel[k]; g[s] += x * x; } pick = g[1] < g[0]; }
    const bool was = e->h.held, held = hang.loose && e->h.Step(d[pick], given.a, axes, v.off, axes), fresh = !e->said; e->said = true;
    ReleaseSRWLockExclusive(&lock);
    if ((fresh || held != was) && says++ < 120) {
        std::string l; uint8_t* o = nullptr, *vt = nullptr, *mover = nullptr, *mvt = nullptr; char t[96];
        if (FpRead(&o, mr + 0x20, 8) && o) FpRead(&o, o + 0x48, 8);
        for (int i = 0; i < 5 && o; ++i) {
            vt = mover = mvt = nullptr; FpRead(&vt, o, 8); FpRead(&mover, o + 0xb0, 8); if (mover) FpRead(&mvt, mover, 8);
            sprintf_s(t, " %s%llx/%llx", o == RpGetSam() ? "SAM " : "", (unsigned long long)(vt ? vt - FpExe() : 0), (unsigned long long)(mvt ? mvt - FpExe() : 0)); l += t;
            if (o == RpGetSam() || !FpRead(&o, o + 0x70, 8)) break;
        }
        Log("FPB by the gun: %p, %.0f cm from it, %s, entities (type/mover)%s, bones%s", mr, std::sqrt(q) * 100, held ? "goes with the hand now" : was ? "let go" : hang.loose ? "tied to nothing" : "tied to something else", l.c_str(), FpBonesOf(mr).c_str());
    }
    return held ? gun.joint : -1;
}
// After the game's placing of any model. True: it hangs on one of Sam's arms and was moved with that joint.
struct FpHeldRec {
    uint8_t* mr = nullptr; double seen = 0; int joint = -1, odd = 0; bool have = false; float rel[3], rot[9];
    double inAt = 0, bigAt = 0, partAt = 0, said = 0; int state = 0; bool big = false, back = false; uint32_t n = 0, looks = 0, missed = 0;  // was it drawn
};
// Did the game draw a piece the player looks at? The model rep's owner notes the frame it was last seen in (+0x30 any view, +0x34 the main one; the
// game's own code compares it with the frame number at [exe+0x4f6d430]+0x5b8908 like this). For the log.
static void FpDrawnCheck(uint8_t* mr, FpHeldRec& e, const FpPlace& at, double now) {  // under the lock of the records
    static std::atomic<int> says{0};
    uint8_t* rep = nullptr, *dev = nullptr; int seen[2] = {}, frame = 0;
    if (!FpRead(&rep, mr + 0x28, 8) || !rep || !FpRead(seen, rep + 0x30, 8) || !FpRead(&dev, FpExe() + 0x4f6d430, 8) || !dev || !FpRead(&frame, dev + 0x5b8908, 4)) return;
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(at.p[k] - w.eye[k]);
    const bool look = fparm::Norm(d) && fparm::Dot(d, w.look) > 0.80f;  // within 37 degrees of the middle
    ++e.n;
    if (!look) e.inAt = 0; else if (e.inAt == 0) e.inAt = now;
    if (look && now - e.inAt > 0.15) {
        const bool gone = frame - seen[1] > 3; ++e.looks; if (gone) ++e.missed;
        int state = gone ? 1 : 0;
        if (now - e.partAt > 0.1) {
            e.partAt = now; int n = 0, drawn = 0, shown = 0; uint8_t** list = nullptr, *ptr[64];
            if (FpRead(&n, mr + 0x60, 4) && FpRead(&list, mr + 0x68, 8) && n > 0 && n <= 64 && FpRead(ptr, list, size_t(n) * 8))
                for (int i = 0; i < n; ++i) { uint8_t b[2]; if (FpRead(b, reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ptr[i]) & ~uintptr_t(3)) + 0x10c, 2)) { drawn += b[0] != 0; shown += b[1] != 0; } }
            state |= (drawn == 0 ? 2 : 0) | (shown == 0 ? 4 : 0);
            if (state != e.state && says++ < 300) Log("FPB hand piece %p (joint %d): %s%s%s, %d frames since the main view had it, %d since any view, parts %d, drawn %d, shown %d%s", mr, e.joint, state & 1 ? "LEFT OUT of the picture" : "in the picture", state & 2 ? ", ALL PARTS OFF" : "", state & 4 ? ", HIDDEN BY THE GAME" : "", frame - seen[1], frame - seen[0], n, drawn, shown, e.big ? ", big box" : "");
            e.state = state;
        }
    }
}
// FP85: a package taken where the hand touched it. What it was like when the hand closed: the package's place and those of the hand's joints as drawn; while it is
// held it is drawn like that against the hand, not in Sam's own grip.

struct FpTouchShot { uint32_t id = 0; double t = -9; FpPlace pack{}; int n = 0; struct J { int bone; double p[3]; float ax[9]; } j[32]; };
struct FpTouchHold { uint32_t id = 0; uint8_t* rec = nullptr; double t = 0; bool on = false, tested = false; FpPlace seen{}; double seenAt = -9; FpTouchShot s; };
static SRWLOCK g_fpTouchLock = SRWLOCK_INIT; static FpTouchShot g_fpTouchShot[2]; static FpTouchHold g_fpTouch[2];
// FP85: how far the hand was from the package's own box (what is seen of it: +0x10 its model file, there +0xb0 the low corner and +0xc0 the high one, in the package's axes); 0 = inside, 9 = no box
static float FpTouchGap(const FpTouchShot& s, const uint8_t* vis, float size[3], float to[3]) {  // to: from the nearest part of the hand to the box, world
    uint8_t* shape = nullptr; float b[8]; if (!FpRead(&shape, vis + 0x10, 8) || !shape || !FpRead(b, shape + 0xb0, 32)) return 9;
    for (int k = 0; k < 3; ++k) { size[k] = b[4 + k] - b[k]; if (!(size[k] > 0.02f && size[k] < 3.0f) || !(std::fabs(b[k]) < 3)) return 9; }
    float best = 9;
    for (int i = 0; i < s.n; ++i) {
        float q = 0, d[3]; for (int r = 0; r < 3; ++r) { float x = 0; for (int k = 0; k < 3; ++k) x += float(s.j[i].p[k] - s.pack.p[k]) * s.pack.a[r * 3 + k]; d[r] = x < b[r] ? b[r] - x : x > b[4 + r] ? b[4 + r] - x : 0; q += d[r] * d[r]; }
        if (std::sqrt(q) < best) { best = std::sqrt(q); fparm::Turn(d, s.pack.a, to); }
    }
    return best;
}
static void FpTouchSnap(int h, uint32_t id, const uint8_t* rec) {  // game thread: the package this hand would take now
    FpTouchShot s; s.id = id; s.t = Now(); memcpy(&s.pack, rec + 0x38, 60);
    AcquireSRWLockShared(&g_fpHeadLock);
    for (int i = 0; i < kFpJoints && s.n < 32; ++i) { const FpJointNow& v = g_fpJoints[i]; if (v.hand != h || !v.moved || s.t - v.t > 0.25) continue; auto& j = s.j[s.n++]; j.bone = i; for (int k = 0; k < 3; ++k) j.p[k] = v.at[k] + v.to[k]; memcpy(j.ax, v.ax, 36); }
    const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    { double best = 9; int at = 0; for (int i = 0; i < s.n; ++i) { double q = 0; for (int k = 0; k < 3; ++k) q += (s.j[i].p[k] - w.palm[h][k]) * (s.j[i].p[k] - w.palm[h][k]); if (q < best) { best = q; at = i; } } if (at) std::swap(s.j[0], s.j[at]); }
    AcquireSRWLockExclusive(&g_fpTouchLock); g_fpTouchShot[h] = s; ReleaseSRWLockExclusive(&g_fpTouchLock);
}
static bool FpHandModel(uint8_t* mr, FpHang hang) {

    using namespace fparm;
    static FpHeldRec recs[256]; static SRWLOCK lock = SRWLOCK_INIT;
    if (!g_fpOn) return false;
    if (hang.joint < 0 && (!g_fpArms || (hang.joint = FpLoose(mr, hang)) < 0)) return false;
    const double now = Now();
    AcquireSRWLockShared(&g_fpHeadLock); const FpJointNow v = g_fpJoints[hang.joint]; const double want = g_fpHandsWant.t; ReleaseSRWLockShared(&g_fpHeadLock);
    if (now - v.t > 0.25) return false;  // not in an arm
    if (hang.weapon) {
        if (v.hand >= 0) g_fpHeldAt[v.hand] = now;
        static std::atomic<uint8_t*> said{nullptr}; static std::atomic<int> says{0};
        if (said.exchange(mr) != mr && says++ < 60) Log("FPB weapon part %p is on Sam's joint %d, bones%s", mr, hang.joint, FpBonesOf(mr).c_str());
        const FpPlace g = FpHatPlace(mr, FpHatOf(mr, false));
        if (v.hand >= 0) { AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpHeldGun.p, g.p, 24); g_fpHeldGun.joint = hang.joint; g_fpHeldGun.t = now; if (hang.gun) { memcpy(g_fpHeldGun.gp, g.p, 24); memcpy(g_fpHeldGun.a, g.a, 36); g_fpHeldGun.at = now; } ReleaseSRWLockExclusive(&g_fpHeadLock); }
    }
    if (!v.moved) { FpMagModel(mr, FpHatPlace(mr, FpHatOf(mr, false))); return false; }
    FpHat* moved = FpHatOf(mr, false);
    if (!moved && !(moved = FpHatOf(mr, true))) return false;
    const FpPlace given = FpHatPlace(mr, moved);
    // Its place in the joint's own axes, which stays the same: the bones and this model may be a frame apart while he runs, so
    // small differences are taken in slowly and only a lasting one is believed.
    double sam[3]; bool shown; const bool haveSam = FpSamPos(sam, &shown);
    float a[2][3], rel[3], rot[9]; Mul(given.a, v.back, rot);
    for (int q = 0; q < 2; ++q) { float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(given.p[k] - (q && haveSam ? sam[k] : v.at[k]) - v.off[k]); Turn(d, v.back, a[q]); }
    memcpy(rel, a[0], 12);
    AcquireSRWLockExclusive(&lock);
    FpHeldRec* e = nullptr, *room = &recs[0];
    for (FpHeldRec& r : recs) { if (r.mr == mr) { e = &r; break; } if (r.seen < room->seen) room = &r; }
    if (!e) { *room = FpHeldRec{}; room->mr = mr; e = room; }
    if (now - e->seen > 0.5 || e->joint != hang.joint) { e->have = false; e->joint = hang.joint; }
    e->seen = now;
    if (e->have) {
        const auto gap = [&](const float* p) { float s = 0; for (int k = 0; k < 3; ++k) s += (p[k] - e->rel[k]) * (p[k] - e->rel[k]); return s; };
        if (gap(a[1]) < gap(a[0])) memcpy(rel, a[1], 12);
        float turn = 0; for (int k = 0; k < 9; ++k) turn += (rot[k] - e->rot[k]) * (rot[k] - e->rot[k]);
        const float g = gap(rel);
        if (g < 0.005f * 0.005f && turn < 0.002f) { for (int k = 0; k < 3; ++k) e->rel[k] += (rel[k] - e->rel[k]) * 0.3f; float t[9]; memcpy(t, e->rot, 36); Mix(t, rot, 0.3f, e->rot); e->odd = 0; }
        else if (++e->odd >= 3) { memcpy(e->rel, rel, 12); memcpy(e->rot, rot, 36); }
    } else { memcpy(e->rel, rel, 12); memcpy(e->rot, rot, 36); e->have = true; e->odd = 0; }
    memcpy(rel, e->rel, 12); memcpy(rot, e->rot, 36);
    ReleaseSRWLockExclusive(&lock);
    const uint32_t own = c_fpOwnPlace.load();
    if (v.t < want) ++c_fpHeldLate;
    FpPlace to; float o[3]; Mul(rot, v.ax, to.a); Turn(rel, v.ax, o);
    for (int k = 0; k < 3; ++k) to.p[k] = v.at[k] + v.to[k] + o[k];
    if (hang.gun && v.hand == 1) {
        AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpRig.rot, rot, 36); memcpy(g_fpRig.rel, rel, 12); g_fpRig.joint = hang.joint; g_fpRig.t = now; memcpy(g_fpRig.p, to.p, 24); memcpy(g_fpRig.a, to.a, 36); g_fpRig.at = now;
        const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockExclusive(&g_fpHeadLock);
        float seen_[3]; memcpy(seen_, to.a + 3, 12); if (g_fpLeft == 1) { AcquireSRWLockShared(&g_fpHeadLock); const FpMirror m_ = g_fpMirror; ReleaseSRWLockShared(&g_fpHeadLock); FpMirV(m_.n, seen_);
            static double at_ = 0; static int n_ = 0; if (now - at_ > 1.5 && n_++ < 300) { at_ = now; const auto yaw = [](const float* v_) { return std::atan2(v_[1], v_[0]) * 57.2958f; }; const float* A = given.a; float cr[3] = {A[1] * A[5] - A[2] * A[4], A[2] * A[3] - A[0] * A[5], A[0] * A[4] - A[1] * A[3]};
                float jx[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) jx[r * 3 + c] = v.back[c * 3 + r];
                Log("FPB lefty gun: given %.0f (hand %.0f), put %.0f, seen %.0f, your hand %.0f, his side %.0f; joint own %.0f now %.0f, aim %.2f, model %p", yaw(A + 3), Dot(cr, A + 6) * 100, yaw(to.a + 3), yaw(seen_), yaw(w.bar), yaw(m_.n), yaw(jx), yaw(v.ax), w.aimW, mr); } }
        if (w.barOk && w.aimW > 0.99f) { const uint32_t off = uint32_t(std::acos(std::clamp(Dot(seen_, w.bar), -1.0f, 1.0f)) * 5729.58f); ++c_fpGunN; c_fpGunOff += off; if (off > c_fpGunMax) c_fpGunMax = off; c_fpGunAge += uint32_t(std::clamp(now - w.t, 0.0, 1.0) * 10000); }
    }
    FpMagWhere(mr, to); FpHatPut(mr, to, true); FpRepPut(mr, moved, given, to); moved->mine = to; ++c_fpHeldMoves; FpMagModel(mr, to);
    AcquireSRWLockExclusive(&lock);
    if (e->mr == mr) {
        FpDrawnCheck(mr, *e, to, now);
        if (e->said == 0) { e->said = now; static std::atomic<int> says{0}; if (says++ < 80) Log("FPB hand piece %p on joint %d, %u parts of its own place, bones%s", mr, hang.joint, c_fpOwnPlace.load() - own, FpBonesOf(mr).c_str()); }
        else if (now - e->said > 20) { e->said = now; static std::atomic<int> says{0}; if (says++ < 300) Log("FPB hand piece %p (joint %d): looked at in %u of %u updates, left out %u times%s", mr, hang.joint, e->looks, e->n, e->missed, e->big ? ", big box" : ""); e->n = e->looks = e->missed = 0; }
    }
    ReleaseSRWLockExclusive(&lock);
    return true;
}
// FP68: the BB's pod in the player's hands. While he soothes it the game hangs pod, fittings and baby on Sam's joint 58 instead of the chest's 5 (log 12-30). All of them
// go along by the same way, so that the pod is where the hands that hold it are; let go of, it floats back to where the game has it.
static constexpr int kFpPodJoint = 58;
static struct { double pod[3], baby[3]; double podAt = 0, babyAt = 0; float off[3] = {}; } g_fpPod;  // under g_fpHeadLock; pod, baby: where the game has them
static bool FpPodModel(uint8_t* mr, const FpHang& hang) {
    if (!g_fpOn || hang.joint != kFpPodJoint || g_fpAction.load() != 5) return false;
    FpHat* moved = FpHatOf(mr, false); if (!moved && !(moved = FpHatOf(mr, true))) return false;
    const FpPlace given = FpHatPlace(mr, moved); FpPlace to = given; uint8_t *model = nullptr, *e = nullptr, *up = nullptr, *mover = nullptr, *vt = nullptr; const double now = Now();
    if (FpRead(&model, mr + 0x20, 8) && model && FpRead(&e, model + 0x48, 8) && e && FpRead(&up, e + 0x70, 8) && up == RpGetSam() && FpRead(&mover, e + 0xb0, 8) && mover) FpRead(&vt, mover, 8);
    AcquireSRWLockExclusive(&g_fpHeadLock);
    if (vt == FpExe() + 0x3d0b140) { memcpy(g_fpPod.pod, given.p, 24); g_fpPod.podAt = now; } else if (vt == FpExe() + 0x3ded730) { memcpy(g_fpPod.baby, given.p, 24); g_fpPod.babyAt = now; }
    for (int k = 0; k < 3; ++k) to.p[k] += g_fpPod.off[k];
    ReleaseSRWLockExclusive(&g_fpHeadLock);
    FpHatPut(mr, to, true); FpRepPut(mr, moved, given, to); moved->mine = to; return true;
}
static void FpPodTick() {  // game thread, once a frame
    static float rel[2][3], w_ = 0; static int was = 0, says = 0; static double last = 0; const double now = Now(); const float dt = float(std::clamp(now - last, 0.0, 0.1)); last = now;
    AcquireSRWLockShared(&g_fpHeadLock); const auto p = g_fpPod; ReleaseSRWLockShared(&g_fpHeadLock); const FpHandsWant h = FpHandsSam();
    const bool out = g_fpAction.load() == 5 && now - p.podAt < 0.4 && now - p.babyAt < 0.4, hands = now - h.t < 0.25;
    if (!out) { was = 0; w_ = 0; XrSetPod(false, now - g_fpLouAsk.load() < 0.3, 0); if (p.off[0] || p.off[1] || p.off[2]) { AcquireSRWLockExclusive(&g_fpHeadLock); memset(g_fpPod.off, 0, 12); ReleaseSRWLockExclusive(&g_fpHeadLock); } return; }
    double c[3]; for (int k = 0; k < 3; ++k) c[k] = (p.pod[k] + p.baby[k]) * 0.5;  // its middle
    int near_ = 0; float gap[2] = {9, 9};
    for (int s = 0; s < 2; ++s) if (hands && h.on[s]) { float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(c[k] + p.off[k] - h.palm[s][k]); gap[s] = std::sqrt(fparm::Dot(d, d)); if (gap[s] < 0.27f) near_ |= 1 << s; }
    XrSetPod(true, false, near_);
    const int held = hands ? XrPodHeld() & (h.on[0] ? 3 : 2) & (h.on[1] ? 3 : 1) : 0; float off[3] = {}; int n = 0;
    for (int s = 0; s < 2; ++s) if (held >> s & 1) {
        if (!(was >> s & 1)) {  // taken at its side: the fist comes to rest on the glass, not in it
            for (int k = 0; k < 3; ++k) rel[s][k] = float(c[k] + p.off[k] - h.palm[s][k]);
            const float q = std::sqrt(rel[s][0] * rel[s][0] + rel[s][1] * rel[s][1]); if (q > 0.01f) { rel[s][0] *= 0.115f / q; rel[s][1] *= 0.115f / q; } rel[s][2] = std::clamp(rel[s][2], -0.08f, 0.08f); w_ = 0;
            if (says++ < 200) Log("FPB pod: the %s hand has it, %.0f cm from its middle", s ? "right" : "left", gap[s] * 100);
        }
        for (int k = 0; k < 3; ++k) off[k] += float(h.palm[s][k] + rel[s][k] - c[k]); ++n;
    }
    float to[3]; if (n) { w_ = std::min(w_ + dt * 6.0f, 1.0f); for (int k = 0; k < 3; ++k) to[k] = off[k] / n; const float q = std::sqrt(fparm::Dot(to, to)); if (q > 0.7f) for (float& x : to) x *= 0.7f / q; for (int k = 0; k < 3; ++k) to[k] = p.off[k] + (to[k] - p.off[k]) * w_; }
    else { const float e = std::exp(-dt / 0.25f); for (int k = 0; k < 3; ++k) to[k] = p.off[k] * e; }
    AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpPod.off, to, 12); ReleaseSRWLockExclusive(&g_fpHeadLock);
    static double told = 0; if (now - told > 0.5 && says++ < 200) { told = now; Log("FPB pod: %s%s, hands %.0f %.0f cm from its middle, moved %.0f %.0f %.0f cm from the game's place, that one %.2f high", held & 1 ? "left " : "", held & 2 ? "right" : held ? "" : "floats", gap[0] * 100, gap[1] * 100, to[0] * 100, to[1] * 100, to[2] * 100, c[2] - FpHeadGet().at[2]); }
    was = held;
}
