// FP28: Sam's arms go to the player's hands, and what he holds goes with them. FpHandsTick (with the view) says where the hands are,
// FpArms moves the finished bones after the game's blend, FpHandModel moves models that hang on a joint of the arms (FP29: by the game's
// own record of what hangs where). In vehicles, menus and cutscenes, or with the VR controllers put down, the arms are the game's.
#include "fp_arm.h"
struct FpHandsWant { bool on[2]; float off[2][3], fingers[2][3], thumb[2][3], aimW, aim[9]; double t; double eye[3]; float look[3]; double palm[2][3]; float point[2][3]; bool over[2], back[2]; };  // world; off: the wrist from Sam's place
struct FpHandNow { double at[3]; float off[3], ax[9]; bool moved; float to[3], d[9]; double t; };  // the game's own hand: Sam's place, the wrist from it, its axes; where it went
static FpHandsWant g_fpHandsWant{};               // both under g_fpHeadLock
static FpHandNow g_fpHands[2]{};
static FpArmSet g_fpArm[2];                       // 0 left, 1 right; under g_fpSkinLock
static bool g_fpArmsOk = false;
static float g_fpArmW[2] = {};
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
        for (size_t i = 0; i < n; ++i) {
            const int p = *reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8); const std::string& t = name[i];
            const bool made = t.find("_PRO") != std::string::npos; bool helper = false;
            if (int(i) == a.upper) part[i] = 0; else if (int(i) == a.fore) part[i] = 1; else if (int(i) == a.hand) part[i] = 2;
            else if (made) {  // helper bones the game works out for the skin: by name
                if (t.compare(0, s.size(), s)) continue;
                if (t.find("_001_Arm") != std::string::npos) part[i] = 0;
                else if (t.find("_002_Arm") != std::string::npos || t.find("_002_Elbow") != std::string::npos || t.find("_003_Hand") != std::string::npos) { part[i] = 1; helper = true; }
            } else if (p >= 0 && p < int(i)) part[i] = part[p];
            if (part[i] < 0) continue;
            a.bones.push_back({int(i), part[i], helper});
            if (l.size() < 1400) l += " " + std::to_string(i) + ":" + t + (part[i] == 0 ? "(upper)" : part[i] == 1 ? "(fore)" : "(hand)");
        }
        Log("FPB %s arm, %zu bones:%s", h ? "right" : "left", a.bones.size(), l.c_str());
    }
    g_fpArmsOk = ok;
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
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock);
    float back[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) back[r * 3 + c] = rot[c * 3 + r];
    bool any = false;
    for (int h = 0; h < 2; ++h) {
        const FpArmSet& a = g_fpArm[h]; const float* hm = m + a.hand * 16;
        FpHandNow v{}; float ax[9];
        const float* gm = (turned ? game : m) + a.hand * 16;
        if (!Axes(gm, gm + 4, ax)) continue;
        for (int k = 0; k < 3; ++k) v.at[k] = at[k];
        Turn(gm + 12, rot, v.off); Mul(ax, rot, v.ax);
        if (turned) { v.moved = true; Turn(hm + 12, rot, v.to); memcpy(v.d, B, 36); }
        v.t = now;
        FpJointNow js[64]; const size_t nj = std::min(a.bones.size(), size_t(64));
        for (size_t i = 0; i < nj; ++i) {
            const float* b = (turned ? game : m) + a.bones[i].bone * 16; float t[9]; FpJointNow& q = js[i]; q = FpJointNow{};
            if (!Axes(b, b + 4, t)) continue;
            Mul(t, rot, t); for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) q.back[r * 3 + c] = t[c * 3 + r];
            for (int k = 0; k < 3; ++k) q.at[k] = at[k];
            Turn(b + 12, rot, q.off); q.hand = a.bones[i].part == 2 ? h : -1; q.t = now;
        }
        const bool want = g_fpOn && g_fpArms && now - w.t < 0.25 && w.on[h];
        g_fpArmW[h] = g_fpOn ? std::clamp(g_fpArmW[h] + (want ? dt : -dt) * 5.0f, 0.0f, 1.0f) : 0.0f;
        if (g_fpArmW[h] > 0) {
            if (!any) { any = true; kp.own.resize(nb * 16); each([&](size_t i, float* x) { memcpy(kp.own.data() + i * 16, x, 64); }); }
            FpArmGoal g; FpArmMove mv;
            Turn(w.off[h], back, g.wrist); Turn(w.fingers[h], back, g.fingers); Turn(w.thumb[h], back, g.thumb);
            const float s = g_fpArmW[h]; g.weight = s * s * (3 - 2 * s);
            if (h == 1 && w.aimW > 0) { g.aimW = w.aimW; float t[9]; MulT(B, w.aim, t); Mul(rot, t, t); Mul(t, back, g.aim); }
            if (FpArmSolve(m, a, g, &mv)) { v.moved = true; Turn(mv.to, rot, v.to); float t[9]; Mul(back, mv.d, t); Mul(t, rot, t); Mul(B, t, v.d); ++c_fpArms; }
        }
        for (size_t i = 0; i < nj && v.moved; ++i) {
            const float* b = m + a.bones[i].bone * 16; float t[9]; if (js[i].t == 0 || !Axes(b, b + 4, t)) continue;
            Mul(t, rot, js[i].ax); Turn(b + 12, rot, js[i].to); js[i].moved = true;
        }
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpHands[h] = v; for (size_t i = 0; i < nj; ++i) if (a.bones[i].bone < kFpJoints) g_fpJoints[a.bones[i].bone] = js[i]; ReleaseSRWLockExclusive(&g_fpHeadLock);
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
static void FpWithHand(double* p) {
    const FpHandNow v = FpHandGet(1);
    if (!v.moved || Now() - v.t > 0.25) return;
    float d[3], o[3]; for (int k = 0; k < 3; ++k) d[k] = float(p[k] - v.at[k] - v.off[k]);
    if (!(fparm::Dot(d, d) < 1.2f * 1.2f)) return;
    fparm::Turn(d, v.d, o);
    for (int k = 0; k < 3; ++k) p[k] = v.at[k] + v.to[k] + o[k];
}
// What a model hangs on. Every piece on Sam (gloves, cuffs, armour, hats, a gun in his hand) is an entity below his, placed by an
// AttachToHelperMover (entity +0xb0): +0x48 the entity it moves, +0xb8 the one it follows (+0x20), +0x108 the joint in that one's
// skeleton. Read live in FP28 (tools/live_watch.py): the numbers are those of Sam's 181 joints. Parts of a gun hang below the gun.
struct FpHang { int joint = -1; bool weapon = false, loose = false, on = false, far_ = false; };  // joint: Sam's, -1 not known; on: below Sam and close to him; far_: below him, but a thing he pulls
static uint8_t* FpExe() { static uint8_t* const b = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); return b; }
static FpHang FpHangOfEntity(uint8_t* e) {
    FpHang r; uint8_t* up = nullptr, *mover = nullptr, *vt = nullptr, *sam = RpGetSam();
    if (!sam || !e || e == sam) return r;
    for (int i = 0; i < 6; ++i) {
        if (!FpRead(&vt, e, 8) || !FpRead(&up, e + 0x70, 8)) return r;
        if (!up) { r.loose = FpRead(&mover, e + 0xb0, 8) && !mover; return r; }
        r.weapon = r.weapon || vt == FpExe() + 0x3d9c860;  // DSWeaponEntity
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
// The gun in the hand, where the game has it; under g_fpHeadLock.
static struct { double p[3]; int joint; double t; } g_fpHeldGun{};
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
        if (v.hand >= 0) { AcquireSRWLockExclusive(&g_fpHeadLock); memcpy(g_fpHeldGun.p, g.p, 24); g_fpHeldGun.joint = hang.joint; g_fpHeldGun.t = now; ReleaseSRWLockExclusive(&g_fpHeadLock); }
    }
    if (!v.moved) return false;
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
    FpHatPut(mr, to, true); FpRepPut(mr, moved, given, to); moved->mine = to; ++c_fpHeldMoves;
    AcquireSRWLockExclusive(&lock);
    if (e->mr == mr) {
        FpDrawnCheck(mr, *e, to, now);
        if (e->said == 0) { e->said = now; static std::atomic<int> says{0}; if (says++ < 80) Log("FPB hand piece %p on joint %d, %u parts of its own place, bones%s", mr, hang.joint, c_fpOwnPlace.load() - own, FpBonesOf(mr).c_str()); }
        else if (now - e->said > 20) { e->said = now; static std::atomic<int> says{0}; if (says++ < 300) Log("FPB hand piece %p (joint %d): looked at in %u of %u updates, left out %u times%s", mr, hang.joint, e->looks, e->n, e->missed, e->big ? ", big box" : ""); e->n = e->looks = e->missed = 0; }
    }
    ReleaseSRWLockExclusive(&lock);
    return true;
}
