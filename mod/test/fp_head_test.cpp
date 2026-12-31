#include <array>
// fp.inc's head code on memory laid out like the game's, filled from the recorded data of Sam's model.
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <unordered_map>
struct { int view = 1, hudMode = 0, hudSize = 160, hudDist = 180, hudX = 0, hudY = -10; } g_set;
struct XrEyePose { float qx, qy, qz, qw, px, py, pz, a, b, c, d; };
struct V3 { float x, y, z; };
static V3 QRot(const XrEyePose& q, V3 v) { const V3 u{q.qx, q.qy, q.qz}; const V3 t{2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z), 2 * (u.x * v.y - u.y * v.x)}; return {v.x + q.qw * t.x + u.y * t.z - u.z * t.y, v.y + q.qw * t.y + u.z * t.x - u.x * t.z, v.z + q.qw * t.z + u.x * t.y - u.y * t.x}; }
static XrEyePose g_pose[2]; static bool g_poseValid = true;
static int s_hud = 0; static float s_hudX = 0, s_hudY = 0; static void XrSetHud(int m, float, float x, float y, float, bool = false, float = 0, float = 0) { s_hud = m; s_hudX = x; s_hudY = y; } static void ApplyPanels() { s_hud = 0; }
struct Sig { uint8_t* at; }; static Sig g_sigs[6]; enum { S_FPVIS, S_FPNOTIFY, S_FPWAKE, S_FPPART, S_FPSETXF, S_FPMESH };
static uint8_t* g_pCap60 = nullptr; static volatile bool g_heldMenuOn = false; static bool g_heldLook = false; static volatile LONG g_pivotOn = 0;
static uint8_t* g_base = nullptr; static std::wstring g_dir; static double g_clock = 100;
static double Now() { return g_clock; }
static int IniInt(const wchar_t*, const wchar_t*, int d) { return d; }
static void IniPut(const wchar_t*, const wchar_t*, int) {}
static void Log(const char* f, ...) { va_list a; va_start(a, f); printf("   log: "); vprintf(f, a); printf("\n"); va_end(a); }
static int g_fpGun = 1, g_fpRings = 1, g_fpBeam = 1;
static int g_fpRoute = 1;  // fp_lines.inc
static std::atomic<uint32_t> c_fpBeam[4];
#include "../src/wrist.h"
#include <cstdlib>
#include "../src/vrpad.h"
static void XrSetDs2(bool) {} static void XrSetMoves(bool) {} static bool XrSteady() { return false; } static void XrSetSam(int, const uint32_t*, double) {} static bool XrLook() { return false; } static bool XrHeldFacing(float*, float*, float*) { return false; } static bool XrBarHeld(int) { return false; } static void XrSetBars(bool, bool, bool) {} static void XrSetTouch(int) {} static void XrSetSeat(bool, bool) {} static void XrSetRoom(int) {} static bool XrMenuPanel(float (*)[3], float*, float*) { return false; } static void XrSetMenuCuff(int) {} static void FpMenuLight(const double*, const double (*)[3], float) {} static uint32_t XrFunc() { return 0; } static void XrSetAmmo(int, int) {} static bool XrClimb(int*, bool*) { return false; } static int XrClimbHands() { return 0; } static void XrSetPod(bool, bool, int) {} static int XrPodHeld() { return 0; } void XrSetPlant(bool) {} void XrSetSpray(bool) {} bool XrStill() { return false; } static void XrSetStrand(bool) {} static void XrSetStrapOnly(bool) {} static void XrSetBody(float, float, bool) {} static int XrStrapHeld() { return 0; }
static bool s_grip = false; static bool XrPad(VrPad* o) { o->gripOnly = s_grip; return s_grip; }
static bool s_hand = false; static XrEyePose s_handPose{0, 0, 0, 1, 0, 0, 0}; static void FpLineHold(bool) {} static int g_fpBeamPct = 45;
static volatile int g_psoBothSides = 0; static bool XrPeek(XrEyePose*) { return false; }  // no headset here: the wish is used as it is
static std::atomic<int64_t> g_xrHandAhead{0}; static bool XrHand(int, XrEyePose* o, bool = false, bool = false) { *o = s_handPose; return s_hand; }
static bool XrHandReal(int h, XrEyePose* o, bool a = false, bool b = false) { return XrHand(h, o, a, b); } static void XrSetLefty(bool) {}
static double s_beam[6]; static int s_beams = 0; static void FpHandBeam(const double* a, const double* b) { memcpy(s_beam, a, 24); memcpy(s_beam + 3, b, 24); ++s_beams; }
#include "../src/fp.inc"
static void FpGrabTick(uint8_t*) {} static void FpGrownTick(uint8_t*) {} static void FpGearTick(uint8_t*) {} static bool FpGearPlace(FpHat*, int, const FpHeadMove&, FpPlace&) { return false; } static void FpMagModel(uint8_t*, const FpPlace&) {} static void FpMagWhere(uint8_t*, FpPlace&) {} static void FpMagTick(uint8_t*, uint8_t*, uint8_t*) {} static void FpCockTick(uint8_t*) {}
static uint8_t* g_samP; static uint8_t* RpGetSam() { return g_samP; }
static int bad = 0;
static void Check(bool ok, const char* w, double v = 0) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", w, v); if (!ok) ++bad; }
static std::vector<uint8_t> File(const std::string& p) { std::vector<uint8_t> d; FILE* f = nullptr; if (!fopen_s(&f, p.c_str(), "rb")) { uint8_t b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n); fclose(f); } return d; }
template <class T> static void Put(std::vector<uint8_t>& v, size_t o, T x) { memcpy(v.data() + o, &x, sizeof x); }
static int Z(int v) { return v == g_fpHeadMask ? 0 : v; }  // hidden: 0, or with the shadow kept the mask itself
int main(int argc, char** arg) {
    g_fpHeadMask = argc > 3 ? std::atoi(arg[3]) : 0;  // run once with 0 (not drawn at all) and once with 252 (only the shadow)
    const std::string dir = arg[1]; g_fpWith = 0;  // the turned body has its own part at the end
    std::vector<uint8_t> smr = File(dir + "\\" + arg[2]), bones = File(dir + "\\d0_m00_bones.bin");
    if (smr.size() != 0x300 || bones.size() != 181 * 0x30) { printf("no data\n"); return 1; }
    smr.resize(0x400);
    std::vector<uint8_t> mats(181 * 64), skel(0x100), joints(181 * 0x10), rep(0x400), ent(0x400);
    for (int i = 0; i < 181; ++i) { float* m = reinterpret_cast<float*>(mats.data() + i * 64); m[0] = m[5] = m[10] = m[15] = 1; m[14] = 0.01f * i; Put<int16_t>(joints, i * 0x10 + 8, int16_t(i == 0 ? -1 : 0)); }
    Put<int16_t>(joints, 29 * 16 + 8, 5); Put<int16_t>(joints, 30 * 16 + 8, 29); Put<int16_t>(joints, 31 * 16 + 8, 30); Put<int16_t>(joints, 90 * 16 + 8, 31); Put<int16_t>(joints, 91 * 16 + 8, 90);
    auto M = [&](int i) { return reinterpret_cast<float*>(mats.data() + i * 64); };
    auto game = [&](float hx, float hy, float hz) { for (int i : {29, 30, 31, 90, 91}) { float* m = M(i); memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; m[12] = hx; m[13] = hy; m[14] = hz - (i == 30 ? 0.08f : i == 29 ? 0.14f : 0); } };
    game(0.095f, 0.055f, 1.435f);
    Put(skel, 0x28, joints.data());
    const int flip = *reinterpret_cast<int*>(smr.data() + 0x260) & 1; const size_t r = 0x180 + flip * 0x70;
    Put(smr, r + 0x20, skel.data()); Put(smr, r + 0x30, bones.data()); Put(smr, r + 0x38, bones.data() + bones.size()); Put(smr, r + 0x40, mats.data()); Put(smr, r + 0x48, mats.data() + mats.size());
    Put(smr, 0x28, rep.data()); Put(ent, 0x60, rep.data()); g_samP = ent.data();
    double sam[3]; memcpy(sam, smr.data() + 0x88, 24); memcpy(rep.data() + 0xa0, sam, 24); memcpy(ent.data() + 0xc8, sam, 24);
    Put(smr, 0x60, 0);
    static int notified = 0, woken = 0, gameVis = 0;
    g_sigs[S_FPNOTIFY].at = reinterpret_cast<uint8_t*>(+[](uint8_t*, uint32_t w) { if (w == 2) ++notified; }); g_sigs[S_FPWAKE].at = reinterpret_cast<uint8_t*>(+[](uint8_t*) { ++woken; });
    static int offs = 0; g_sigs[S_FPPART].at = reinterpret_cast<uint8_t*>(+[](uint8_t* p, bool on) { p[0x10c] = on ? p[0x1a8] : 0; offs += p[0x10c] == g_fpHeadMask; });
    g_sigs[S_FPSETXF].at = reinterpret_cast<uint8_t*>(+[](uint8_t* e, const void* w) { memcpy(e + 0xc8, w, 60); });
    g_sigs[S_FPVIS].at = reinterpret_cast<uint8_t*>(+[](uint8_t* mr) { ++gameVis; uint64_t* l = *reinterpret_cast<uint64_t**>(mr + 0x68); for (int i = 0; i < *reinterpret_cast<int*>(mr + 0x60); ++i) reinterpret_cast<uint8_t*>(l[i] & ~3ull)[0x10d] = 255; });
    FpGameTick(); Check(g_fpRep.load() == rep.data(), "Sam found");
    const auto matsBefore = mats; FpSkin(smr.data());
    FpHeadNow h = FpHeadGet(); Check(g_fpSkelOk && g_fpHeadBones.size() == 3, "head and its 2 bones found", double(g_fpHeadBones.size()));
    Check(std::fabs(h.off[0] + 0.11) < 0.006 && std::fabs(h.off[1]) < 0.006 && std::fabs(h.off[2] - 1.435) < 0.002, "head where the face pieces were seen in the game: -0.11 0.00 1.44", h.off[0]);
    Check(mats == matsBefore, "third person: bones untouched");
    // a game camera 4 m behind; enter first person
    float R[3] = {0, -1, 0}, F[3] = {1, 0, 0}, U[3] = {0, 0, 1}; double cam[3] = {sam[0] - 4, sam[1], sam[2] + 2};
    auto frame = [&](int n) { for (int i = 0; i < n; ++i) { g_clock += 0.02; FpSkin(smr.data()); FpViewTick(cam, R, F, U); } };
    frame(25); Check(g_fpOn, "view in Sam's head");
    Check(std::fabs(g_fpEye[2] - sam[2] - 1.535) < 0.003, "eyes 10 cm over the joint", g_fpEye[2] - sam[2]);
    Check(mats == matsBefore, "bones are no longer changed");
    game(0.02f, 0.30f, 0.95f); frame(100); Check(std::fabs(g_fpEye[2] - sam[2] - 1.05) < 0.02, "crouching lowers the eyes", g_fpEye[2] - sam[2]);
    g_fpBob = 0; double lo = 9, hi = -9; for (int i = 0; i < 300; ++i) { game(0.09f, 0.05f, 1.40f + 0.04f * std::sin(i * 0.02f * 2 * 3.14159f * 2)); frame(1); if (i > 150) { lo = std::min(lo, g_fpEye[2] - sam[2]); hi = std::max(hi, g_fpEye[2] - sam[2]); } }
    Check(hi - lo < 0.03, "Little: 8 cm of step bobbing becomes", hi - lo);
    g_fpBob = 1; double off = 0; for (int i = 0; i < 300; ++i) { const float hx = 0.09f + 0.15f * std::sin(i * 0.02f * 6.28f); game(hx, 0.05f, 1.40f); frame(1); const FpHeadNow n = FpHeadGet(); if (i > 100) { const double x = sam[0] + n.off[0] + 0.1 - g_fpEye[0], y = sam[1] + n.off[1] - g_fpEye[1]; off = std::max(off, std::sqrt(x * x + y * y)); } }
    Check(off < 0.065, "Most: 30 cm sway once a second, view never further from his head than", off);
    // the player's own head: turned right, looking down, and leaning
    auto pose = [&](float yaw, float pitch, float x) { XrEyePose q{}; const float a = -yaw / 2, b = pitch / 2; q.qw = std::cos(a) * std::cos(b); q.qx = std::cos(a) * std::sin(b); q.qy = std::sin(a) * std::cos(b); q.qz = -std::sin(a) * std::sin(b); q.px = x; g_pose[0] = g_pose[1] = q; };
    g_fpPadAt = GetTickCount64(); pose(0.5f, -0.3f, 0); frame(1); Check(std::fabs(FpWrap(g_fpT.gazeYaw - g_fpT.viewYaw) + 0.5f) < 0.01, "head 29 degrees right: looks right", g_fpT.gazeYaw - g_fpT.viewYaw);
    Check(g_fpPadCorr.load() > 0.2f && g_fpPadOffset.load() < -0.4f, "  game camera sent right, left stick turned with it", g_fpPadCorr.load());
    g_fpPadBits = 1; frame(5); Check(g_fpPadPitch.load() < -0.2f && s_hud == 1, "aiming: game camera sent down, dot in front of the eyes", g_fpPadPitch.load()); g_fpPadBits = 0; frame(1); Check(s_hud == 0, "  HUD back afterwards");
    pose(0, 0, 0); g_fpNeck.have = false; frame(1); pose(0, 0, 0.1f); frame(1); Check(std::fabs(0.1f - g_fpNeck.ox - 0.1f) < 0.005, "10 cm lean arrives", 0.1f - g_fpNeck.ox);
    pose(0, 0, 0.9f); frame(1); Check(std::fabs(0.9f - g_fpNeck.ox) < 0.221, "a big move does not leave the body", 0.9f - g_fpNeck.ox); pose(0, 0, 0); frame(1);
    // a face piece on the joint, a cargo box 60 cm away
    auto model = [&](double x, double y, double z, std::vector<uint8_t>& part) { std::vector<uint8_t> m(0x400); part.assign(0x1b0 * 2, 0); const double at[3] = {h.at[0] + x, h.at[1] + y, h.at[2] + z}; memcpy(m.data() + 0x88, at, 24); Put(m, 0x28, part.data()); Put(m, 0x40, 2); Put(m, 0x48, part.data());
        for (int i = 0; i < 2; ++i) { memcpy(part.data() + i * 0x1b0 + 0x60, at, 24); for (int k : {0, 4, 8}) Put(part, i * 0x1b0 + 0x78 + k * 4, 1.0f); } return m; };
    game(0.095f, 0.055f, 1.435f); frame(1); h = FpHeadGet();
    struct Mod { std::vector<uint8_t> mr = std::vector<uint8_t>(0x400), part = std::vector<uint8_t>(0x1b0 * 3), own = std::vector<uint8_t>(0x400); std::vector<uint64_t> list; std::vector<uint8_t> mesh[3]; };
    auto fill = [&](Mod& m, uint8_t* owner) { m.list.clear(); for (int i = 0; i < 3; ++i) { uint8_t* p = m.part.data() + i * 0x1b0; p[0x10c] = 1; p[0x1a8] = 1; p[0x10d] = 255; m.mesh[i].assign(0x100, 0); Put(m.part, i * 0x1b0 + 0xe0, m.mesh[i].data()); m.list.push_back(reinterpret_cast<uint64_t>(p) | (i & 3)); } Put(m.mr, 0x60, 3); Put(m.mr, 0x68, m.list.data()); Put(m.mr, 0x28, owner); };
    auto at = [&](Mod& m, double x, double z) { const double a[3] = {h.at[0] + x, h.at[1], h.at[2] + z}; memcpy(m.mr.data() + 0x88, a, 24); };
    auto vis = [](Mod& m, int i) { return Z(m.part[i * 0x1b0 + 0x10d]); };
    frame(1); h = FpHeadGet(); Mod face, box; fill(face, face.own.data()); fill(box, box.own.data()); at(face, 0.004, 0); at(box, -0.3, -0.5);
    FpModel(face.mr.data()); FpModel(box.mr.data());
    Check(vis(face, 0) == 0 && vis(face, 1) == 0 && vis(face, 2) == 0 && notified == 1 && woken == 1, "face piece switched off, game told once", notified); Check(vis(box, 0) == 255, "cargo box untouched");
    auto drawn = [](Mod& m, int i) { return Z(m.part[i * 0x1b0 + 0x10c]); };
    Check(!drawn(face, 0) && !drawn(face, 1) && !drawn(face, 2) && offs == 3, "  and really not drawn", offs); g_clock += 0.3; FpSkin(smr.data()); FpModel(face.mr.data()); Check(notified == 1 && offs == 3, "off: quiet");
    face.part[0x10c] = 1; FpModel(face.mr.data()); Check(!drawn(face, 0), "the game turns one on again: off at once");
    at(face, 0.25, 0); FpModel(face.mr.data()); Check(vis(face, 0) == 0, "a frame apart at a run: stays off"); at(face, 3, 0); FpModel(face.mr.data()); Check(vis(face, 0) == 255 && gameVis == 1 && drawn(face, 0) == 1 && drawn(face, 2) == 1, "taken off and put down: drawn again");
    at(face, 0, 0); FpModel(face.mr.data()); g_fpOn = false; FpModel(face.mr.data()); Check(vis(face, 0) == 255 && drawn(face, 1) == 1, "back in third person: drawn again"); g_fpOn = true;
    Put(box.mr, 0x68, uint64_t(0x20100000420)); at(box, 0, 0); FpModel(box.mr.data()); Check(true, "bad address survives");
    // Sam's own body: jacket, hair, eyes, a head-to-chest skin, a badge fixed to the chest, glasses fixed to the head
    g_base = reinterpret_cast<uint8_t*>(uintptr_t(0x10000000)); Put(skel, 0x20, 181);
    static std::vector<std::string> nm(181); for (int i = 0; i < 181; ++i) { nm[i] = i == 31 ? "Head_JNT" : "bone" + std::to_string(i); Put(joints, i * 16, nm[i].c_str()); }
    struct Skin { std::vector<uint8_t> m = std::vector<uint8_t>(0x120), bind = std::vector<uint8_t>(0x60), box = std::vector<uint8_t>(0x60); std::vector<uint16_t> j; std::vector<float> b; };
    auto skin = [&](Skin& k, std::vector<uint16_t> list, std::vector<int> used, bool boxes) { k.j = list; Put(k.m, 0, g_base + 0x3c112b8); Put(k.m, 0x98, k.bind.data()); Put(k.bind, 0x20, int(k.j.size())); Put(k.bind, 0x28, k.j.data());
        if (boxes) { for (uint16_t q : k.j) { const bool u = std::find(used.begin(), used.end(), int(q)) != used.end(); const float f[8] = {u ? -.1f : 3e38f, u ? -.1f : 3e38f, u ? -.1f : 3e38f, 0, u ? .1f : -3e38f, u ? .1f : -3e38f, u ? .1f : -3e38f, 0}; k.b.insert(k.b.end(), f, f + 8); } Put(k.m, 0xa0, k.box.data()); Put(k.box, 0x20, int(k.j.size())); Put(k.box, 0x28, k.b.data()); } };
    Skin sk[4]; skin(sk[0], {1, 2, 5, 7, 29}, {}, false); skin(sk[1], {31, 90, 91}, {}, false); skin(sk[2], {5, 30, 31, 90}, {31, 90}, true); skin(sk[3], {5, 29, 30, 31}, {5, 31}, true);
    struct Lod { std::vector<uint8_t> m = std::vector<uint8_t>(0x120); std::vector<uint64_t> l; }; Lod lod; Put(lod.m, 0, g_base + 0x3bbc630); lod.l = {reinterpret_cast<uint64_t>(sk[1].m.data()), 0, reinterpret_cast<uint64_t>(sk[1].m.data()), 0}; Put(lod.m, 0x88, 2); Put(lod.m, 0x90, lod.l.data());
    std::vector<uint8_t> rigid(0x120); Put(rigid, 0, g_base + 0x1234560);
    Mod body[2]; fill(body[0], rep.data()); fill(body[1], rep.data());
    auto set = [&](int part, uint8_t* mesh, int bone) { Mod& m = body[part / 3]; Put(m.part, (part % 3) * 0x1b0 + 0xe0, mesh); Put(m.part, (part % 3) * 0x1b0 + 0x10, bone); };
    set(0, sk[0].m.data(), -1); set(1, lod.m.data(), -1); set(2, sk[2].m.data(), -1); set(3, sk[3].m.data(), -1); set(4, rigid.data(), 5); set(5, rigid.data(), 31);
    std::vector<uint64_t> six = body[0].list; six.insert(six.end(), body[1].list.begin(), body[1].list.end()); Put(smr, 0x60, 6); Put(smr, 0x68, six.data());
    frame(1); std::string got; for (int i = 0; i < 6; ++i) got += drawn(body[i / 3], i % 3) ? '1' : '0';
    Check(got == "100110", "jacket, long skin and chest badge stay; hair, eyes and glasses go"); printf("   got %s\n", got.c_str());
    // the same hair as a model of its own at his feet, on its own skeleton
    std::vector<uint8_t> sk2(0x100), jo2(12 * 16); static std::vector<std::string> nm2(12); for (int i = 0; i < 12; ++i) { nm2[i] = i == 7 ? "Head_JNT" : "h" + std::to_string(i); Put(jo2, i * 16, nm2[i].c_str()); Put<int16_t>(jo2, i * 16 + 8, int16_t(i - 1)); } Put(sk2, 0x20, 12); Put(sk2, 0x28, jo2.data());
    Skin hair, cape; skin(hair, {7, 8, 11}, {}, false); skin(cape, {2, 3}, {}, false); Mod own; fill(own, own.own.data()); Put(own.mr, 0x1a0, sk2.data()); Put(own.mr, 0, *reinterpret_cast<uint64_t*>(smr.data()));
    for (int i = 0; i < 3; ++i) Put(own.part, i * 0x1b0 + 0x10, -1); Put(own.part, 0xe0, hair.m.data()); Put(own.part, 0x1b0 + 0xe0, cape.m.data()); Put(own.part, 0x360 + 0xe0, cape.m.data()); memcpy(own.mr.data() + 0x88, sam, 24);
    FpModel(own.mr.data()); Check(!drawn(own, 0) && drawn(own, 1) && drawn(own, 2), "hair model at his feet: hair goes, the rest stays");
    g_fpOn = false; FpSkin(smr.data()); FpModel(own.mr.data()); got.clear(); for (int i = 0; i < 6; ++i) got += drawn(body[i / 3], i % 3) ? '1' : '0'; Check(got == "111111" && drawn(own, 0), "  third person: everything drawn again");
    {   // the oxygen mask: visor (glass on the neck bones), its hood ring (solid, same bones), a lamp's glass on the chest, a mask half glass
        static std::vector<std::string> nm3{"Root", "JNT_C_B_005_Spine", "JNT_C_B_006_Neck", "JNT_C_B_007_Neck_0_PRO", "JNT_R_B_006_Hoodneck_0_PRO", "Head_JNT"}; std::vector<uint8_t> sk3(0x100), jo3(6 * 16);
        for (int i = 0; i < 6; ++i) { Put(jo3, i * 16, nm3[i].c_str()); Put<int16_t>(jo3, i * 16 + 8, int16_t(i - 1)); } Put(sk3, 0x20, 6); Put(sk3, 0x28, jo3.data());
        struct Paint { std::vector<uint8_t> sg = std::vector<uint8_t>(0x40), fx = std::vector<uint8_t>(0x40), set = std::vector<uint8_t>(0x60), st = std::vector<uint8_t>(3 * 0xb0); };
        static Paint glass, solid; int which = 0; for (Paint* q : {&glass, &solid}) { const int kinds[2][3] = {{18, 22, 25}, {3, 4, 25}}; for (int k = 0; k < 3; ++k) Put(q->st, k * 0xb0 + 0x38, kinds[which][k]); Put(q->set, 0, 3); Put(q->set, 8, q->st.data()); Put(q->fx, 0x28, 1); Put(q->fx, 0x30, q->set.data()); Put(q->sg, 0x20, q->fx.data()); ++which; }
        static Skin ms[5]; static uint64_t gl[5][2]; static std::vector<uint8_t> pt[5];
        auto judge = [&](int i, std::vector<uint16_t> bones, Paint* a, Paint* b) { skin(ms[i], bones, {}, false); gl[i][0] = reinterpret_cast<uint64_t>(a->sg.data()); gl[i][1] = reinterpret_cast<uint64_t>(b->sg.data()); Put(ms[i].m, 0xf8, 2); Put(ms[i].m, 0x100, &gl[i][0]); pt[i].assign(0x1b0, 0); Put(pt[i], 0x10, -1); Put(pt[i], 0xe0, ms[i].m.data()); return FpIsHeadPart(pt[i].data(), sk3.data()); };
        const int hideWas = g_fpHide; g_fpHide = 2;
        Check(judge(0, {2, 3}, &glass, &glass), "the mask's visor goes"); Check(!judge(1, {2, 3}, &solid, &solid), "  its solid ring stays"); Check(!judge(2, {1, 3}, &glass, &glass), "  glass that also hangs on the chest stays");
        { static Lod lm; Put(lm.m, 0, g_base + 0x3bbc630); lm.l = {reinterpret_cast<uint64_t>(ms[0].m.data()), 0, reinterpret_cast<uint64_t>(ms[0].m.data()), 0, 0, 0, 0x20100000420ull, 0}; Put(lm.m, 0x88, 4); Put(lm.m, 0x90, lm.l.data()); static std::vector<uint8_t> lp(0x1b0); Put(lp, 0x10, -1); Put(lp, 0xe0, lm.m.data()); Check(FpIsHeadPart(lp.data(), sk3.data()), "  the visor in detail levels, one empty, one leading nowhere"); }
        Check(FpIsHeadPart(pt[0].data(), sk3.data()), "  Mask visor Off: gone"); g_fpVisor = 1; Check(!FpIsHeadPart(pt[0].data(), sk3.data()), "  Mask visor On: it stays"); g_fpHide = 1; Check(FpIsHeadPart(pt[0].data(), sk3.data()), "  On, but Hide Sam's head on All: gone"); g_fpHide = 2; g_fpVisor = 0; Check(FpIsHeadPart(pt[0].data(), sk3.data()), "  Off again: gone");
        {   // switched while he wears it: really off, on with its own value, off
            static Mod worn; fill(worn, rep.data()); Put(worn.mr, 0x1a0, sk3.data()); Put(worn.mr, 0, *reinterpret_cast<uint64_t*>(smr.data())); Put(worn.part, 0xe0, ms[0].m.data()); Put(worn.part, 0x1b0 + 0xe0, ms[1].m.data()); Put(worn.part, 0x360 + 0xe0, ms[1].m.data()); for (int i = 0; i < 3; ++i) Put(worn.part, i * 0x1b0 + 0x10, -1);
            const bool onWas = g_fpOn, okWas = g_fpSkelOk; g_fpOn = g_fpSkelOk = true; const int eyes = g_fpHeadMask ? 3 : 255; auto go = [&] { for (int i = 0; i < 2; ++i) { FpBodyParts(worn.mr.data(), rep.data()); g_clock += 0.3; } return (drawn(worn, 0) & eyes) != 0; };
            Check(!go() && drawn(worn, 1) == 1, "  worn, Off: the visor is not drawn, the rest is"); g_fpVisor = 1; Check(go() && drawn(worn, 0) == 1, "  switched On: drawn with its own value"); g_fpVisor = 0; Check(!go(), "  switched Off: gone again"); g_fpVisor = 1; g_fpOn = false; Check(go(), "  third person: drawn"); g_fpOn = true; g_fpVisor = 0; go(); g_fpOn = false; go(); g_fpOn = onWas; g_fpSkelOk = okWas; }
        { static Paint late; Check(!judge(0, {2, 3}, &late, &late), "  materials not loaded yet: not yet"); late = glass; Put(late.fx, 0x30, late.set.data()); Put(late.set, 8, late.st.data()); Put(late.sg, 0x20, late.fx.data()); Check(FpIsHeadPart(pt[0].data(), sk3.data()), "  and gone once they are there"); }
        Check(!judge(3, {3, 4}, &glass, &glass), "  glass on the hood stays"); Check(!judge(4, {2, 3}, &glass, &solid), "  half glass, half solid stays"); g_fpHide = hideWas;
    }
    // the face rig on Sam himself, a cover model of his suit, a cap on the head, a face of its own, hair, and a stranger's face
    {
        g_sigs[S_FPMESH].at = reinterpret_cast<uint8_t*>(+[](uint8_t* i, int v) { int* p = reinterpret_cast<int*>(i + 0xc); const int old = p[0]; p[0] = v; if (old == p[1]) p[1] = v; });
        struct Comp { std::vector<uint8_t> o = std::vector<uint8_t>(0x1000), model = std::vector<uint8_t>(0x200), slots = std::vector<uint8_t>(3 * 0xc0), inst[3], own = std::vector<uint8_t>(0x400); uint64_t list[1]; };
        auto make = [&](Comp& c, uint8_t* owner, const double* at) {
            for (int i = 0; i < 3; ++i) { c.inst[i].assign(0x58, 0); Put(c.inst[i], 0xc, 255); Put(c.inst[i], 0x10, 255); Put(c.slots, i * 0xc0 + 0xa0, c.inst[i].data()); }
            Put(c.model, 0x128, 3); Put(c.model, 0x130, c.slots.data()); c.list[0] = reinterpret_cast<uint64_t>(c.model.data()); Put(c.o, 0x30, 1); Put(c.o, 0x38, &c.list[0]); Put(c.o, 0x28, owner); if (at) memcpy(c.own.data() + 0xa0, at, 24); };
        auto drawnAll = [&](Comp& c) { int k = 0; for (auto& i : c.inst) k += Z(*reinterpret_cast<int*>(i.data() + 0x10)) != 0; return k; };
        g_fpOn = true; g_clock += 0.02; FpSkin(smr.data()); const FpHeadNow hn = FpHeadGet(); double far_[3] = {hn.at[0] + 2, hn.at[1], hn.at[2]};
        static Comp rig, suit, cap, face, hair2, other; make(rig, rep.data(), nullptr); make(suit, rep.data(), nullptr); make(cap, cap.own.data(), hn.at); make(face, face.own.data(), hn.at); Put(face.o, 0x58, face.inst[0].data()); make(hair2, rep.data(), nullptr); Put(hair2.o, 0xc88, 2); make(other, other.own.data(), far_);
        auto all = [&] { FpFaceTick(rig.o.data(), kFpRig); FpFaceTick(suit.o.data(), kFpCover); FpFaceTick(cap.o.data(), kFpCoverAnim); FpFaceTick(face.o.data(), kFpFace); FpFaceTick(hair2.o.data(), kFpHair); FpFaceTick(other.o.data(), kFpRig); };
        all(); Check(drawnAll(rig) == 0 && drawnAll(cap) == 0 && drawnAll(face) == 2 && *reinterpret_cast<int*>(hair2.o.data() + 0xc88) == 0, "face rig, cap, face mesh and hair off");
        Check(drawnAll(suit) == 3 && drawnAll(other) == 3, "  his suit and a stranger's face stay");
        static std::vector<uint8_t> fresh(0x58); Put(fresh, 0xc, 200); Put(fresh, 0x10, 200); Put(rig.slots, 0xc0 + 0xa0, fresh.data()); all(); Check(Z(*reinterpret_cast<int*>(fresh.data() + 0x10)) == 0, "  a rebuilt mesh goes off too");
        double run[3] = {hn.at[0] + 0.15, hn.at[1], hn.at[2]}; memcpy(cap.own.data() + 0xa0, run, 24); Put(cap.inst[0], 0xc, 255); Put(cap.inst[0], 0x10, 255); all(); Check(drawnAll(cap) == 0, "  a frame apart at a run: stays off");
        g_fpOn = false; all(); Check(drawnAll(rig) == 2 + 0 && *reinterpret_cast<int*>(fresh.data() + 0x10) == 200 && drawnAll(cap) == 3 && drawnAll(face) == 3, "  third person: all drawn again with their own values");
        Put(rig.o, 0x38, uint64_t(0x1234)); g_fpOn = true; all(); Check(true, "  a bad list address survives"); g_fpOn = false; all();
        // covers on Sam as the game describes them: hair by region, side hair by bones, cloth hood by bones, suit
        struct Res { std::vector<uint8_t> r = std::vector<uint8_t>(0x120), x = std::vector<uint8_t>(0x80); }; static Res rs[4]; static Skin sm[4]; static std::vector<uint8_t> comp(0x80), entry(0x20); static uint64_t arr[4]; static Comp cov; static std::vector<uint8_t> inst4(0x58);
        skin(sm[0], {3}, {}, false); skin(sm[1], {31, 90}, {}, false); skin(sm[2], {30, 31, 91}, {}, false); skin(sm[3], {5, 7, 31}, {}, false);
        const int kinds[4] = {2, 1, 2, 1}, regions[4] = {1, 0, 2, 0}; cov.slots.resize(4 * 0xc0); make(cov, rep.data(), nullptr); Put(cov.model, 0x128, 4); Put(inst4, 0xc, 255); Put(inst4, 0x10, 255); Put(cov.slots, 3 * 0xc0 + 0xa0, inst4.data()); Put(cov.model, 0x130, cov.slots.data());
        for (int i = 0; i < 4; ++i) { Put(rs[i].r, 0x28, sm[i].m.data()); Put(rs[i].r, 0xd0, rs[i].x.data()); Put(rs[i].r, 0xd8, kinds[i]); Put(rs[i].x, 0x40, regions[i]); arr[i] = reinterpret_cast<uint64_t>(rs[i].r.data()); }
        Put(entry, 0, 4); Put(entry, 8, &arr[0]); Put(comp, 0x50, 1); Put(comp, 0x58, entry.data()); Put(cov.o, 0x20, comp.data());
        auto see = [&] { std::string s; for (auto& i : cov.inst) s += Z(*reinterpret_cast<int*>(i.data() + 0x10)) ? '1' : '0'; return s + (Z(*reinterpret_cast<int*>(inst4.data() + 0x10)) ? '1' : '0'); };
        g_fpOn = true; g_fpHide = 1; FpFaceTick(cov.o.data(), kFpCover); Check(see() == "0001", "All: hair, side hair and hood go, the suit stays"); printf("   got %s\n", see().c_str());
        g_fpHide = 2; FpFaceTick(cov.o.data(), kFpCover); Check(see() == "0011", "Not hat, hood: the hood is back, the hair stays off"); printf("   got %s\n", see().c_str());
        g_fpHide = 1; FpFaceTick(cov.o.data(), kFpCover); Check(see() == "0001", "  and off again");
        g_fpHide = 0; FpFaceTick(cov.o.data(), kFpCover); Check(see() == "1111", "Off: everything back"); g_fpHide = 1;
        // Sam's long hair as logged: anchored to the head, hanging on spine, shoulders, neck and head; and his collar, anchored to the neck
        static Res lr[2]; static Skin ls; static uint64_t la[2][3]; static std::vector<uint8_t> lc[2], le[2]; static Comp lo[2]; skin(ls, {5, 6, 29, 30, 31}, {}, false);
        for (int i = 0; i < 2; ++i) { make(lo[i], rep.data(), nullptr); Put(lo[i].model, 0x128, 1); Put(lo[i].model, 0x160, i ? 29 : 31); Put(lr[i].r, 0x28, ls.m.data()); Put(lr[i].r, 0xd8, 1); la[i][0] = reinterpret_cast<uint64_t>(lr[i].r.data()); lc[i].assign(0x80, 0); le[i].assign(0x20, 0); Put(le[i], 0, 1); Put(le[i], 8, &la[i][0]); Put(lc[i], 0x50, 1); Put(lc[i], 0x58, le[i].data()); Put(lo[i].o, 0x20, lc[i].data()); }
        auto first = [&](int i) { return Z(*reinterpret_cast<int*>(lo[i].inst[0].data() + 0x10)); };
        g_fpOn = true; for (int mode : {1, 2}) { g_fpHide = mode; for (auto& c : lo) FpFaceTick(c.o.data(), kFpCover); Check(first(0) == 0 && first(1) == 255, mode == 1 ? "long hair goes, the collar stays" : "  the same with hat and hood shown"); }
        g_fpHide = 1; g_fpOn = false; for (auto& c : lo) FpFaceTick(c.o.data(), kFpCover); Check(first(0) == 255, "  third person: hair back");
        // a hat and glasses on the head joint
        static std::vector<std::string> hn1{"Root", "JNT_Hat_01"}, hn2{"Root", "JNT_Glasses"}; std::vector<uint8_t> hs[2], hj[2]; static Mod hat, gl; Mod* two[2] = {&hat, &gl};
        for (int k = 0; k < 2; ++k) { auto& nn = k ? hn2 : hn1; hs[k].assign(0x100, 0); hj[k].assign(32, 0); for (int i = 0; i < 2; ++i) { Put(hj[k], i * 16, nn[i].c_str()); Put<int16_t>(hj[k], i * 16 + 8, int16_t(i - 1)); } Put(hs[k], 0x20, 2); Put(hs[k], 0x28, hj[k].data()); fill(*two[k], two[k]->own.data()); Put(two[k]->mr, 0x1a0, hs[k].data()); Put(two[k]->mr, 0, *reinterpret_cast<uint64_t*>(smr.data())); }
        g_fpOn = true; g_clock += 0.02; FpSkin(smr.data()); const FpHeadNow h3 = FpHeadGet(); for (Mod* m : two) memcpy(m->mr.data() + 0x88, h3.at, 24);
        auto both = [&] { FpModel(hat.mr.data()); FpModel(gl.mr.data()); return std::string(drawn(hat, 0) ? "1" : "0") + (drawn(gl, 0) ? "1" : "0"); };
        g_fpHide = 1; Check(both() == "00", "All: hat and glasses go"); g_fpHide = 2; g_fpGlasses = 0; Check(both() == "10", "Not hat, hood: the hat is back, glasses set to Off stay off"); g_fpGlasses = 1; Check(both() == "11", "  glasses set to On: back too");
        {   // told by the shape: the Ludens pair, a cap (measured boxes)
            static std::vector<uint8_t> lm[3], lb[3]; static std::vector<float> lv[3]; static Mod lud; fill(lud, lud.own.data());
            auto shape = [&](std::initializer_list<std::array<float, 6>> bx) { int i = 0; for (const auto& a : bx) { lm[i].assign(0x120, 0); lb[i].assign(0x60, 0); lv[i] = {3e38f, 3e38f, 3e38f, 0, -3e38f, -3e38f, -3e38f, 0, a[0], a[1], a[2], 0, a[3], a[4], a[5], 0}; Put(lm[i], 0, g_base + 0x3c112b8); Put(lm[i], 0xa0, lb[i].data()); Put(lb[i], 0x20, 2); Put(lb[i], 0x28, lv[i].data()); Put(lud.part, i * 0x1b0 + 0xe0, lm[i].data()); ++i; } Put(lud.mr, 0x60, i); return FpGlassShape(lud.mr.data()); };
            Check(shape({{-.0863f, -.04f, .0054f, .0863f, .1331f, .0761f}, {-.0572f, .0983f, .0291f, .0572f, .1159f, .0608f}}), "the Ludens pair is told by its shape"); Check(!FpIsLens(lud.part.data()) && FpIsLens(lud.part.data() + 0x1b0), "  its lenses are the second part");
            { memcpy(lud.mr.data() + 0x88, h3.at, 24); std::vector<uint8_t> none(0x100), jn(32); static std::string rn = "Root", hp = "JNT_Hips"; Put(jn, 0, rn.c_str()); Put(jn, 16, hp.c_str()); Put(none, 0x20, 2); Put(none, 0x28, jn.data()); Put(lud.mr, 0x1a0, none.data()); Put(lud.mr, 0, *reinterpret_cast<uint64_t*>(smr.data()));
              auto two = [&] { for (int i = 0; i < 3; ++i) { FpModel(lud.mr.data()); g_clock += 0.001; } return std::string(drawn(lud, 0) ? "1" : "0") + (drawn(lud, 1) ? "1" : "0"); };
              g_fpHide = 2; g_fpGlasses = 1; Check(two() == "11", "  On: frame and lenses"); g_fpGlasses = 2; Check(two() == "10", "  Clear lenses: the frame only"); g_fpGlasses = 0; Check(two() == "00", "  Off: neither"); g_fpGlasses = 2; Check(two() == "10", "  Clear lenses after Off: the frame is back"); g_fpGlasses = 1; Check(two() == "11", "  On again: all back"); g_fpOn = false; two(); g_fpOn = true; }
            Check(!shape({{-.0922f, -.1072f, -.0367f, .0961f, .1840f, .1122f}}), "  a cap is not"); Check(!shape({{-.0291f, -.156f, -.0281f, .0285f, -.0846f, .0359f}}), "  a hair tie is not");
        } g_fpHide = 1; Check(both() == "00", "  and off again");
        g_fpOn = false; both(); all(); FpFaceTick(cov.o.data(), kFpCover);
        memcpy(rep.data() + 0xa0, sam, 24);
    }
    {   // hat and hood with the player's own head
        g_fpOn = true; g_fpHide = 2; g_fpBob = 2; game(0.095f, 0.055f, 1.435f); pose(0, 0, 0); frame(3); game(0.095f, 0.055f, 1.435f);
        const auto rest = mats; float rot[9]; memcpy(rot, smr.data() + 0xa0, 36); double place[3]; memcpy(place, smr.data() + 0x88, 24);
        auto W = [&](const float* v, float* o) { for (int k = 0; k < 3; ++k) o[k] = v[0] * rot[k] + v[1] * rot[3 + k] + v[2] * rot[6 + k]; };
        auto worst = [&](const float* m, const float* want) { float e = 0; for (int r = 0; r < 3; ++r) { float o[3]; W(m + r * 4, o); for (int k = 0; k < 3; ++k) e = std::max(e, std::fabs(o[k] - want[r * 3 + k])); } return e; };
        auto axes = [&](float* o) { const V3 f = QRot(g_pose[0], {0, 0, -1}), u = QRot(g_pose[0], {0, 1, 0}); for (int k = 0; k < 3; ++k) { o[6 + k] = g_fpAx[k] * f.x + g_fpAx[6 + k] * f.y - g_fpAx[3 + k] * f.z; o[3 + k] = g_fpAx[k] * u.x + g_fpAx[6 + k] * u.y - g_fpAx[3 + k] * u.z; } o[0] = o[4] * o[8] - o[5] * o[7]; o[1] = o[5] * o[6] - o[3] * o[8]; o[2] = o[3] * o[7] - o[4] * o[6]; };
        float want[9];
        for (int back : {0, 7}) for (int turn = 0; turn < 3; ++turn) {
            g_fpHoodBack = back; const float hb = back / 100.0f, hu = hb / 2;  // FP70: the hood sits further back and half of that higher
            pose(turn == 0 ? 0.0f : 0.5f, turn == 2 ? -0.6f : 0.0f, 0); for (int i = 0; i < 40; ++i) { game(0.095f, 0.055f, 1.435f); frame(1); }  // the game blends anew each frame
            game(0.095f, 0.055f, 1.435f); FpSkin(smr.data()); axes(want);
            Check(worst(M(31), want) < 2e-3, turn == 0 ? "hood: looking ahead, the head bone is left, up, forward" : turn == 1 ? "  29 degrees right" : "  and 34 down", worst(M(31), want));
            Check(std::fabs(FpHeadGet().off[2] - 1.435) < 0.003, "  Sam's own head is still what the view follows", FpHeadGet().off[2]);
            float o[3]; W(M(31) + 12, o); double e = 0; for (int k = 0; k < 3; ++k) { const double lean = -g_fpAx[k] * g_fpNeck.ox - g_fpAx[6 + k] * g_fpNeck.oy + g_fpAx[3 + k] * g_fpNeck.oz, x = place[k] + o[k] + want[6 + k] * (0.10 + hb) + want[3 + k] * (0.10 - hu) - g_fpEye[k] - lean; e += x * x; } Check(std::sqrt(e) < 0.004, back ? "  joint 17 cm behind and 6.5 cm under the eyes" : "  joint 10 cm under and behind the eyes", std::sqrt(e));
        }
        const auto turned = mats; FpSkin(smr.data()); float dif = 0; for (size_t i = 0; i < mats.size() / 4; ++i) dif = std::max(dif, std::fabs(reinterpret_cast<const float*>(mats.data())[i] - reinterpret_cast<const float*>(turned.data())[i]));
        Check(dif < 1e-5 && std::fabs(FpHeadGet().off[2] - 1.435) < 0.003, "no new bones from the game: not turned twice", dif);
        bool others = true; for (int i = 0; i < 181; ++i) if (i != 29 && i != 30 && i != 31 && i != 90 && i != 91) others = others && !memcmp(M(i), rest.data() + i * 64, 64); Check(others, "all other bones untouched");
        {   // the neck: its joints keep their distances to each other, and turn less the lower they are
            auto ang = [&](int i) { const float* m = M(i), *q = reinterpret_cast<const float*>(rest.data() + i * 64); float t = 0; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) t += m[r * 4 + c] * q[r * 4 + c]; return std::acos(std::clamp((t - 1) / 2, -1.0f, 1.0f)) * 57.3f; };
            g_fpNeckPct = 90; pose(0.5f, 0, 0); game(0.095f, 0.055f, 1.435f); memcpy(M(29), rest.data() + 29 * 64, 64); frame(1); game(0.095f, 0.055f, 1.435f); memcpy(M(29), rest.data() + 29 * 64, 64); FpSkin(smr.data());
            const float h_ = ang(31), u_ = ang(30), l_ = ang(29); printf("   head %.1f, upper neck %.1f, lower neck %.1f degrees\n", h_, u_, l_);
            Check(std::fabs(u_ - std::min(h_ * 0.9f, 80.2f)) < 0.5f && std::fabs(l_ - std::min(h_ * 0.54f, 80.2f)) < 0.5f, "neck bends along: 90 and 54 percent", u_);
            bool fin = true; for (int i : {29, 30, 31}) for (int k = 0; k < 16; ++k) fin = fin && std::isfinite(M(i)[k]); Check(fin, "  all numbers fine");
            // same direction as the head's turn: the upper neck's turn, done again by the rest, gives the head's
            float dot = 0; { const float* m = M(30), *q = reinterpret_cast<const float*>(rest.data() + 30 * 64), *mh = M(31), *qh = reinterpret_cast<const float*>(rest.data() + 31 * 64); float d1[9], d2[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) { d1[r * 3 + c] = d2[r * 3 + c] = 0; for (int k = 0; k < 3; ++k) { d1[r * 3 + c] += q[k * 4 + r] * m[k * 4 + c]; d2[r * 3 + c] += qh[k * 4 + r] * mh[k * 4 + c]; } } for (int k = 0; k < 9; ++k) dot += d1[k] * d2[k]; } const float between = std::acos(std::clamp((dot - 1) / 2, -1.0f, 1.0f)) * 57.3f; Check(std::fabs(between - (h_ - u_)) < 0.6f, "  the same way as the head", between - (h_ - u_));
            pose(0.5f, -0.6f, 0); game(0.095f, 0.055f, 1.435f); memcpy(M(29), rest.data() + 29 * 64, 64); frame(1); game(0.095f, 0.055f, 1.435f); memcpy(M(29), rest.data() + 29 * 64, 64); FpSkin(smr.data()); axes(want);
        }
        // a hat on the joint with one part 10 cm above it and one that stands on its own
        static std::vector<std::string> hn1{"Root", "JNT_Hat_01"}; static std::vector<uint8_t> hs(0x100), hj(32); static Mod hat; for (int i = 0; i < 2; ++i) { Put(hj, i * 16, hn1[i].c_str()); Put<int16_t>(hj, i * 16 + 8, int16_t(i - 1)); } Put(hs, 0x20, 2); Put(hs, 0x28, hj.data());
        fill(hat, hat.own.data()); Put(hat.mr, 0x1a0, hs.data()); Put(hat.mr, 0, *reinterpret_cast<uint64_t*>(smr.data())); std::vector<uint8_t> parts(2 * 0x1b0); Put(hat.mr, 0x40, 2); Put(hat.mr, 0x48, parts.data());
        const FpHeadNow hn = FpHeadGet(); FpPlace gp{}; memcpy(gp.p, hn.at, 24); { const float own[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; for (int r = 0; r < 3; ++r) W(own + r * 3, gp.a + r * 3); }  // as Sam's own head in this test
        auto given = [&] { memcpy(hat.mr.data() + 0x88, &gp, 60); FpPlace pp = gp; for (int k = 0; k < 3; ++k) pp.p[k] += gp.a[6 + k] * 0.1; for (int i = 0; i < 2; ++i) memcpy(parts.data() + i * 0x1b0 + 0x60, &pp, 60); parts[0x1b0 + 0x10e] = 1; };
        given(); const auto partsWas = parts; FpModel(hat.mr.data()); FpPlace now_, pn; memcpy(&now_, hat.mr.data() + 0x88, 60); memcpy(&pn, parts.data() + 0x60, 60);
        float he = 0; for (int i = 0; i < 9; ++i) he = std::max(he, std::fabs(now_.a[i] - want[i])); Check(he < 2e-3, "hat turned with the head", he);
        float o31[3]; W(M(31) + 12, o31); double hp = 0, pq = 0; for (int k = 0; k < 3; ++k) { hp += std::fabs(now_.p[k] - place[k] - o31[k]); pq += std::fabs(pn.p[k] - now_.p[k] - now_.a[6 + k] * 0.1); } Check(hp < 0.003, "  on the turned joint", hp); Check(pq < 1e-4, "  its part 10 cm along with it", pq);
        Check(!memcmp(parts.data() + 0x1b0, partsWas.data() + 0x1b0, 0x1b0), "  a part that stands on its own is left"); Check(drawn(hat, 0) == 1, "  still drawn");
        FpModel(hat.mr.data()); FpPlace again; memcpy(&again, hat.mr.data() + 0x88, 60); Check(!memcmp(&again, &now_, 60), "  not updated by the game: not turned twice");
        pose(0, 0, 0); game(0.095f, 0.055f, 1.435f); frame(1); game(0.095f, 0.055f, 1.435f); FpSkin(smr.data()); axes(want); FpModel(hat.mr.data()); memcpy(&again, hat.mr.data() + 0x88, 60); he = 0; for (int i = 0; i < 9; ++i) he = std::max(he, std::fabs(again.a[i] - want[i])); Check(he < 2e-3, "  and still follows from there", he);
        g_fpOn = false; FpModel(hat.mr.data()); Check(!memcmp(hat.mr.data() + 0x88, &gp, 60) && g_fpHatN.load() == 0, "third person: the game's place is back"); game(0.095f, 0.055f, 1.435f); const auto plain = mats; memcpy(mats.data() + 29 * 64, rest.data() + 29 * 64, 64); const auto plain2 = mats; FpSkin(smr.data()); Check(mats == plain2 && plain.size(), "  and the bones are left alone");
        {   // the same address, another thing: hair where the hat was, then a hat again
            static const std::string hair = "JNT_Hair_01"; g_fpOn = true; Check(FpPieceIsHat(hat.mr.data()), "a hat");
            Put(hj, 16, hair.c_str()); Check(!FpPieceIsHat(hat.mr.data()), "  hair at the same address is no hat"); Put(hj, 16, hn1[1].c_str()); Check(FpPieceIsHat(hat.mr.data()), "  a hat there again is one");
        }
        Put(hat.mr, 0x48, uint64_t(0x1234)); g_fpOn = true; given(); pose(0.5f, 0, 0); frame(1); FpModel(hat.mr.data()); Check(true, "  a bad parts list survives"); g_fpHat = 0; FpModel(hat.mr.data()); Check(!memcmp(hat.mr.data() + 0x88, &gp, 60), "HatFollows=0: the game's place"); g_fpHat = 1;
        g_fpOn = false; FpModel(hat.mr.data()); g_fpHide = 1; pose(0, 0, 0);
    }
    {   // a cutscene, a menu and third person: Sam's own head at once, and yours again afterwards
        static uint8_t cut = 0; g_pCap60 = &cut; g_fpOn = true; g_fpHide = 2; pose(0.5f, -0.3f, 0);
        auto touched = [&] { game(0.095f, 0.055f, 1.435f); const auto before = mats; g_clock += 0.02; FpSkin(smr.data()); return mats != before; };
        auto tick = [&] { game(0.095f, 0.055f, 1.435f); frame(1); };
        for (int i = 0; i < 40; ++i) tick(); Check(g_fpOn && touched(), "playing: his head is yours");
        cut = 1; tick(); Check(!g_fpOn && !touched(), "cutscene: his own head from the first frame"); cut = 0; for (int i = 0; i < 40; ++i) tick(); Check(g_fpOn && touched(), "  yours again after it");
        g_heldMenuOn = true; tick(); Check(!g_fpOn && !touched(), "menu: his own head"); g_heldMenuOn = false; for (int i = 0; i < 40; ++i) tick(); Check(g_fpOn && touched(), "  yours again");
        g_set.view = 0; tick(); Check(!g_fpOn && !touched(), "third person: his own head"); g_set.view = 1; g_pCap60 = nullptr; g_fpOn = false; g_fpHide = 1; pose(0, 0, 0); game(0.095f, 0.055f, 1.435f);
    }
    {   // the hood's inside
        struct Fake { std::vector<uint8_t> mesh, box, sg, fx, set, tech; std::vector<uint16_t> idx; std::vector<float> b; uint8_t* list[1]; };
        auto make = [&](Fake& f, std::vector<int> bones) {
            f.mesh.assign(0x120, 0); f.box.assign(0x60, 0); f.sg.assign(0x40, 0); f.fx.assign(0x60, 0); f.set.assign(0x60, 0); f.tech.assign(0xb0 * 4, 0);
            auto p8 = [](std::vector<uint8_t>& v, size_t at, const void* x) { memcpy(v.data() + at, &x, 8); }; auto p4 = [](std::vector<uint8_t>& v, size_t at, int x) { memcpy(v.data() + at, &x, 4); };
            f.idx.assign(120, 0xffff); f.b.clear(); for (size_t i = 0; i < bones.size(); ++i) { f.idx[bones[i]] = uint16_t(i); for (float x : {-0.1f, -0.1f, -0.1f, 0.f, 0.1f, 0.1f, 0.1f, 0.f}) f.b.push_back(x); }
            p8(f.mesh, 0, g_base + 0x3c11e80); p8(f.mesh, 0xa0, f.box.data()); p4(f.mesh, 0xf8, 1); f.list[0] = f.sg.data(); p8(f.mesh, 0x100, f.list);
            p4(f.box, 0x20, int(bones.size())); p8(f.box, 0x28, f.b.data()); p4(f.box, 0x30, 120); p8(f.box, 0x38, f.idx.data()); f.box[0x40] = 1;
            p8(f.sg, 0x20, f.fx.data()); p4(f.fx, 0x28, 1); p8(f.fx, 0x30, f.set.data()); p4(f.set, 0, 4); p8(f.set, 8, f.tech.data());
            const int kinds[4] = {2, 4, 22, 25}; for (int k = 0; k < 4; ++k) { const uint16_t st = 0xffff & ~0x1000; memcpy(f.tech.data() + k * 0xb0, &st, 2); p4(f.tech, k * 0xb0 + 0x38, kinds[k]); }
        };
        auto st = [](Fake& f, int k) { uint16_t v; memcpy(&v, f.tech.data() + k * 0xb0, 2); return int(v); };
        g_fpInside = 1; Fake hood, face, body, coat; std::vector<int> many; for (int i = 5; i < 60; ++i) many.push_back(i);
        make(hood, {28, 29, 30, 31, 32, 60, 88}); make(face, {29, 30, 31}); make(body, many); make(coat, {5, 6, 28, 29, 60});
        for (Fake* f : {&hood, &face, &body, &coat}) FpHoodInside(f->mesh.data(), 1);
        Check(st(hood, 0) == 0xe7ff && st(hood, 1) == 0xe7ff && st(hood, 2) == 0xe7ff, "hood: both sides, other settings kept");
        Check(st(hood, 3) == 0xefff, "  its shadow as it was");
        Check(st(face, 1) == 0xefff && st(body, 1) == 0xefff && st(coat, 1) == 0xefff, "face, whole body and coat as they were");
        const FpSides sd = FpSidesOf(hood.mesh.data()); Check(sd.one == 0 && sd.both == 3, "  and the log says so");
        Fake off; make(off, {28, 29, 30, 31, 60}); g_fpInside = 0; FpHoodInside(off.mesh.data(), 1); g_fpInside = 1; Check(st(off, 1) == 0xefff, "HoodInside=0: nothing changed");
        FpHoodInside(nullptr, 1); std::vector<uint8_t> junk(0x120, 0); const void* v = g_base + 0x3c11e80; memcpy(junk.data(), &v, 8); FpHoodInside(junk.data(), 1); Check(true, "empty meshes are survived");
    }
    // turning on the spot
    float ax0[9]; double p0[3]; const float I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(ent.data() + 0xe0, I, 36); memcpy(p0, ent.data() + 0xc8, 24); g_fpTurnBy = 0.1f; FpGameTick(); memcpy(ax0, ent.data() + 0xe0, 36);
    Check(std::fabs(std::atan2(ax0[4], ax0[3]) - (kFpPi / 2 + 0.1f)) < 1e-5 && !memcmp(p0, ent.data() + 0xc8, 24) && ax0[8] == 1, "Sam turned 0.1 the way of the yaw, same place", std::atan2(ax0[4], ax0[3])); memcpy(ax0, ent.data() + 0xe0, 36); FpGameTick(); Check(!memcmp(ax0, ent.data() + 0xe0, 36), "  once only");
    {   // on a bike: first person stays on, the view turns with it, the pad is left alone; on anything else the game's camera
        memcpy(ent.data() + 0xe0, I, 36); g_fpTurnBy = 0.0f; g_pCap60 = nullptr; g_heldMenuOn = false; g_set.view = 1; pose(0, 0, 0);
        auto play = [&](int n) { for (int i = 0; i < n; ++i) { game(0.095f, 0.055f, 1.435f); FpGameTick(); frame(1); } };
        std::vector<uint8_t> bike(0x200, 0), brep(0x200, 0); auto put = [](std::vector<uint8_t>& v, size_t at, const void* x) { memcpy(v.data() + at, &x, 8); };
        auto face = [&](float a) { const float m[9] = {std::sin(a), -std::cos(a), 0, std::cos(a), std::sin(a), 0, 0, 0, 1}; memcpy(brep.data() + 0xb8, m, 36); };
        put(bike, 0, g_base + 0x3e25db8); put(bike, 0x60, brep.data()); face(1.0f);
        play(40); Check(g_fpOn, "on foot: first person");
        put(ent, 0x70, bike.data()); play(2); Check(g_fpOn && g_fpRideT.on && g_fpViewAt.load() == 0, "on a bike: still first person, sticks left alone");
        play(150); const float v0 = g_fpT.viewYaw; for (int i = 0; i < 20; ++i) { face(1.0f + 0.02f * (i + 1)); play(1); } Check(std::fabs(FpWrap(g_fpT.viewYaw - v0) - 0.4f) < 0.01f, "  the view turned with it", FpWrap(g_fpT.viewYaw - v0));
        { const float a = 1.4f, q = 0.4f, m[9] = {std::sin(a), -std::cos(a), 0, std::cos(a) * std::cos(q), std::sin(a) * std::cos(q), std::sin(q), -std::cos(a) * std::sin(q), -std::sin(a) * std::sin(q), std::cos(q)}; memcpy(brep.data() + 0xb8, m, 36); play(60);
          const float want = std::sin(0.4f) * std::cos(FpWrap(g_fpT.viewYaw - a)); Check(g_fpTilt.on && std::fabs(want) > 0.3f && std::fabs(g_fpAx[5] - want) < 0.01f && g_fpAx[8] < 0.95f, "  uphill: the view tilts up ahead, down behind", g_fpAx[5] - want); bool fin = true; for (double v : g_fpEye) fin = fin && std::isfinite(v); Check(fin, "  eyes in a real place"); face(1.4f); play(60); Check(std::fabs(g_fpAx[5]) < 0.01f, "  level ground: level", g_fpAx[5]); }
        g_fpVehicles = 0; play(30); Check(!g_fpOn, "  Vehicles = third person: the game's camera"); g_fpVehicles = 1; play(40); Check(g_fpOn, "  and back");
        put(bike, 0, g_base + 0x1234); play(30); Check(g_fpOn, "on something else: first person too"); put(ent, 0x70, nullptr); play(40); Check(g_fpOn && !g_fpRideT.on && g_fpViewAt.load() != 0, "on foot again: first person, sticks as before");
    }
    {   // aiming with the right hand
        auto play = [&](int n, bool aim) { for (int i = 0; i < n; ++i) { g_fpPadBits = aim ? 1u : 0u; g_fpPadAt = GetTickCount64(); game(0.095f, 0.055f, 1.435f); FpGameTick(); frame(1); } };
        play(40, false); s_hand = true; const float a = -0.5f, q = 0.3f;  // 0.5 to the right, 0.3 up
        const V3 want{std::sin(0.5f) * std::cos(q), std::sin(q), -std::cos(0.5f) * std::cos(q)};
        { const float cy = std::cos(a / 2), sy = std::sin(a / 2), cx = std::cos(q / 2), sx = std::sin(q / 2); s_handPose = {cy * sx, sy * cx, -sy * sx, cy * cx, 0.2f, -0.3f, -0.3f}; }
        const V3 f = QRot(s_handPose, {0, 0, -1}); Check(std::fabs(f.x - want.x) + std::fabs(f.y - want.y) + std::fabs(f.z - want.z) < 1e-3, "the test hand points as meant");
        s_beams = 0; play(1, false); Check(s_beams == 0, "not aiming: no line from the hand"); play(5, true);
        const double dx = s_beam[3] - s_beam[0], dy = s_beam[4] - s_beam[1], dz = s_beam[5] - s_beam[2]; const float yaw = std::atan2(dy, dx);
        Check(s_beams == 5 && std::fabs(FpWrap(yaw - (g_fpT.viewYaw - 0.5f))) < 0.01f && std::fabs(dz / 15 - std::sin(q)) < 0.01f, "aiming: the line goes where the hand points", FpWrap(yaw - g_fpT.viewYaw));
        Check(std::fabs(FpWrap(g_fpT.aimAt - (g_fpT.viewYaw - 0.5f))) < 0.01f && std::fabs(FpWrap(g_fpT.gazeYaw - g_fpT.viewYaw)) < 0.05f, "  the game's camera goes there, the view stays with the head");
        Check(s_hud == 1 && s_hudX > 0.7f && s_hudY > 0.3f, "  the game's dot is up and to the right", s_hudX);
        const double off = std::sqrt((s_beam[0] - g_fpEye[0]) * (s_beam[0] - g_fpEye[0]) + (s_beam[1] - g_fpEye[1]) * (s_beam[1] - g_fpEye[1])); Check(off > 0.2 && off < 0.7 && s_beam[2] < g_fpEye[2] - 0.2, "  it starts at the hand, not at the eyes", off);
        s_grip = true; s_beams = 0; play(3, true); Check(s_beams == 0 && s_hud == 0, "holding on with the grip is not aiming"); s_grip = false; play(3, true);
        s_hand = false; s_beams = 0; play(3, true); Check(s_beams == 0 && s_hudX == 0 && g_fpT.aimAt == g_fpT.gazeYaw, "controller put down: the head aims, dot in the middle"); play(3, false);
        s_hand = true; g_fpHandAim = 0; s_beams = 0; play(3, true); Check(s_beams == 0 && g_fpT.aimAt == g_fpT.gazeYaw, "Aim with = head: the head aims"); g_fpHandAim = 1; s_hand = false; play(3, false); Check(s_hud == 0, "  and the HUD is back in its place");
    }
    {   // Sam's arms and a gun in his hand
        static const char* const nm[] = {"JNT_%c_B_001_Arm", "JNT_%c_B_002_Arm", "JNT_%c_B_003_Hand", "JNT_%c_H_040_Index", "JNT_%c_H_030_Middle", "JNT_%c_H_010_Pinky", "JNT_%c_B_002_Arm_1_PRO"};
        static const float bp[7][3] = {{0.20f, 0.0f, 1.25f}, {0.26f, 0.0f, 1.0f}, {0.24f, 0.2f, 0.86f}, {0.21f, 0.27f, 0.84f}, {0.24f, 0.28f, 0.82f}, {0.27f, 0.27f, 0.80f}, {0.245f, 0.14f, 0.90f}};
        static char names[2][7][32]; const int first[2] = {110, 120}; float wob = 0;
        for (int h = 0; h < 2; ++h) for (int i = 0; i < 7; ++i) { sprintf_s(names[h][i], nm[i], h ? 'R' : 'L'); Put(joints, (first[h] + i) * 16, static_cast<const char*>(names[h][i])); Put<int16_t>(joints, (first[h] + i) * 16 + 8, int16_t(i == 0 ? 5 : i < 3 ? first[h] + i - 1 : i < 6 ? first[h] + 2 : 5)); }
        auto arms = [&] { for (int h = 0; h < 2; ++h) for (int i = 0; i < 7; ++i) { float* m = M(first[h] + i); memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; m[12] = h ? bp[i][0] : -bp[i][0]; m[13] = bp[i][1] + (i > 1 ? wob : 0); m[14] = bp[i][2] + (i > 1 ? wob : 0); } };
        float rot[9]; memcpy(rot, smr.data() + 0xa0, 36); double place[3]; memcpy(place, smr.data() + 0x88, 24);
        FpPlace gp{};
        // the game's records: gun entity on Sam's right hand, a sight below the gun, armour on the upper arm, a hat, a case nobody attached
        struct Thing { std::vector<uint8_t> mr = std::vector<uint8_t>(0x400, 0), rep = mr, model = mr, ent = mr, mover = mr; FpPlace given{}; };
        static Thing gunT, sight, armour, crate, round, stone, shell; auto& gun = gunT.mr; static std::vector<uint8_t> parts(0x1b0, 0); double lie[3] = {}; FpPlace pp{};
        auto tie = [&](Thing& t, uint8_t* up, uint8_t* follows, int joint) { Put(t.mr, 0x28, t.rep.data()); Put(t.mr, 0x20, t.model.data()); Put(t.model, 0x48, t.ent.data()); Put(t.ent, 0x70, up); Put(t.ent, 0xb0, t.mover.data()); Put(t.mover, 0x48, t.ent.data()); Put(t.mover, 0xb8, follows + 0x20); Put(t.mover, 0x108, joint); };
        tie(gunT, g_samP, g_samP, 122); tie(sight, gunT.ent.data(), gunT.ent.data(), 1); tie(armour, g_samP, g_samP, 120); tie(crate, nullptr, g_samP, 122); Put(gunT.ent, 0, FpExe() + 0x3d9c860);
        tie(round, g_samP, g_samP, 122); tie(stone, nullptr, g_samP, 122); Put<uint8_t*>(round.ent, 0xb0, nullptr); Put<uint8_t*>(stone.ent, 0xb0, nullptr); Put(gun, 0x40, 1); Put(gun, 0x48, parts.data()); parts[0x10e] = 1; tie(shell, gunT.ent.data(), gunT.ent.data(), 1); Put<uint8_t*>(shell.ent, 0xb0, nullptr); Put(shell.rep, 0x80, shell.ent.data());
        auto put = [&](Thing& t, const double* w, float dx, float dy, float dz) { memcpy(t.given.a, rot, 36); for (int k = 0; k < 3; ++k) t.given.p[k] = w[k] + dx * rot[k] + dy * rot[3 + k] + dz * rot[6 + k]; memcpy(t.mr.data() + 0x88, &t.given, 60); memcpy(t.rep.data() + 0xa0, &t.given, 60); FpModel(t.mr.data()); };
        auto world = [&](const float* m, double* o) { for (int k = 0; k < 3; ++k) o[k] = place[k] + m[12] * rot[k] + m[13] * rot[3 + k] + m[14] * rot[6 + k]; };
        auto play = [&](int n) { for (int i = 0; i < n; ++i) { g_fpPadAt = GetTickCount64(); game(0.095f, 0.055f, 1.435f); wob = 0.03f * std::sin(i * 0.3f); arms(); double w[3]; world(M(122), w); FpGameTick(); frame(1);
            memcpy(gp.a, rot, 36); for (int k = 0; k < 3; ++k) gp.p[k] = w[k] + 0.08 * rot[3 + k]; memcpy(gun.data() + 0x88, &gp, 60); pp = gp; for (int k = 0; k < 3; ++k) pp.p[k] += 0.2 * rot[3 + k]; memcpy(parts.data() + 0x60, &pp, 60); memcpy(gunT.rep.data() + 0xa0, &pp, 60); FpModel(gun.data()); memcpy(shell.rep.data() + 0xa0, &pp, 60); FpRepPlace(shell.rep.data()); if (lie[0] == 0) memcpy(lie, gp.p, 24); double u[3]; world(M(120), u); { float s0[16]; memcpy(s0, M(120), 64); const float g0[3] = {0.20f, 0, 1.25f}; float q0[16] = {}; memcpy(q0 + 12, g0, 12); world(q0, u); } double hw_[3]; { float q0[16] = {}; q0[12] = 0.24f; q0[13] = 0.2f + wob; q0[14] = 0.86f + wob; world(q0, hw_); } put(sight, hw_, 0, 0.12f, 0.04f); put(armour, u, 0.05f, 0, 0); put(crate, hw_, 0.1f, 0, 0); put(round, hw_, 0, 0.3f, 0.02f); put(stone, lie, 0.1f, 0, 0); } };
        static const char* const spine[] = {"JNT_C_B_001_Hips", "JNT_C_B_002_Spine", "JNT_C_B_003_Spine", "JNT_C_B_004_Spine", "JNT_C_B_005_Spine"}; for (int i = 0; i < 5; ++i) { Put(joints, (i + 1) * 16, spine[i]); Put<int16_t>(joints, (i + 1) * 16 + 8, int16_t(i)); float* m = M(i + 1); memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; m[13] = -0.02f; m[14] = i ? 0.85f + 0.07f * i : 0.85f; } static const char leg[] = "JNT_L_B_102_Foot"; Put(joints, 60 * 16, static_cast<const char*>(leg)); { float* m = M(60); m[12] = -0.1f; m[14] = 0.1f; }
        g_fpSkel = nullptr; s_hand = false; g_fpPadBits = 0; g_fpArms = 1; play(40); Check(g_fpArmsOk && g_fpOn, "arm bones found by name");
        arms(); const auto own = mats; double w0[3]; { double w[3]; world(M(122), w); memcpy(w0, w, 24); } Check(FpHangOf(gun.data()).joint == 122 && FpHangOf(gun.data()).weapon && FpHangOf(sight.mr.data()).joint == 122 && FpHangOf(sight.mr.data()).weapon && FpHangOf(armour.mr.data()).joint == 120 && !FpHangOf(armour.mr.data()).weapon && FpHangOf(crate.mr.data()).joint == -1 && g_clock - g_fpHeldAt[1].load() < 0.1, "gun, sight and armour: the joint they hang on is read, a loose crate has none");
        FpPlace q; memcpy(&q, gun.data() + 0x88, 60); Check(!memcmp(&q, &gp, 60), "  controllers away: arm and gun stay the game's");
        s_handPose = {0, 0, 0, 1, 0.1f, -0.35f, -0.35f}; s_hand = true; play(60); double r1[3]; world(M(122), r1);
        const FpHandsWant hw = g_fpHandsWant; double e = 0; for (int k = 0; k < 3; ++k) e += (r1[k] - place[k] - hw.off[1][k]) * (r1[k] - place[k] - hw.off[1][k]); Check(std::sqrt(e) < 0.01, "controllers up: Sam's wrist is where the hand is", std::sqrt(e));
        memcpy(&q, gun.data() + 0x88, 60); double g = 0, mv = 0; for (int k = 0; k < 3; ++k) { g += (q.p[k] - r1[k]) * (q.p[k] - r1[k]); mv += (q.p[k] - gp.p[k]) * (q.p[k] - gp.p[k]); } Check(std::fabs(std::sqrt(g) - 0.08) < 0.005 && std::sqrt(mv) > 0.1, "  the gun is still 8 cm from the wrist and moved with it", std::sqrt(g));
        FpPlace sq, aq, cq; memcpy(&sq, sight.mr.data() + 0x88, 60); memcpy(&aq, armour.mr.data() + 0x88, 60); memcpy(&cq, crate.mr.data() + 0x88, 60);
        double r2[3]; world(M(120), r2); double sg = 0, ag = 0; for (int k = 0; k < 3; ++k) { sg += (sq.p[k] - q.p[k]) * (sq.p[k] - q.p[k]); ag += (aq.p[k] - r2[k]) * (aq.p[k] - r2[k]); }
        Check(std::fabs(std::sqrt(sg) - std::sqrt(0.04 * 0.04 * 2)) < 0.003, "  the sight keeps its place on the gun", std::sqrt(sg)); Check(std::fabs(std::sqrt(ag) - 0.05) < 0.003 && memcmp(&aq, &armour.given, 60), "  the armour turns with the upper arm", std::sqrt(ag)); Check(!memcmp(&cq, &crate.given, 60), "  the crate next to the hand stays where it is");
        { FpPlace pq, rq, tq; memcpy(&pq, parts.data() + 0x60, 60); memcpy(&rq, round.mr.data() + 0x88, 60); memcpy(&tq, stone.mr.data() + 0x88, 60); double a = 0, b = 0, c = 0;
          for (int k = 0; k < 3; ++k) { a += (pq.p[k] - q.p[k]) * (pq.p[k] - q.p[k]); b += (rq.p[k] - r1[k]) * (rq.p[k] - r1[k]); c += (rq.p[k] - round.given.p[k]) * (rq.p[k] - round.given.p[k]); }
          Check(std::fabs(std::sqrt(a) - 0.2) < 0.002, "  what is loaded in the gun (a part with its own place) is still 20 cm along it", std::sqrt(a));
          FpPlace r0, s0, r9; memcpy(&r0, gunT.rep.data() + 0xa0, 60); memcpy(&s0, shell.rep.data() + 0xa0, 60); double e0 = 0, e1 = 0; for (int k = 0; k < 3; ++k) { e0 += (r0.p[k] - pq.p[k]) * (r0.p[k] - pq.p[k]); e1 += (s0.p[k] - pq.p[k]) * (s0.p[k] - pq.p[k]); }
          Check(e0 < 1e-8, "  the gun's owner is where the gun is, for the visibility box", std::sqrt(e0)); FpModel(gun.data()); memcpy(&r9, gunT.rep.data() + 0xa0, 60); double e9 = 0; for (int k = 0; k < 3; ++k) e9 += (r9.p[k] - r0.p[k]) * (r9.p[k] - r0.p[k]); Check(e9 < 1e-5, "  and stays there in a second pass", std::sqrt(e9));
          Check(e1 < 0.01 * 0.01, "  what is loaded and has no model goes along too", std::sqrt(e1));
          Check(std::fabs(std::sqrt(b) - std::sqrt(0.09 + 0.0004)) < 0.01 && std::sqrt(c) > 0.1, "  a loose thing that moves with the hand goes along", std::sqrt(b)); Check(!memcmp(&tq, &stone.given, 60), "  one that lies still beside it does not"); }
        const auto once = mats; FpSkin(smr.data()); float same = 0; for (int i = 0; i < 16; ++i) same = std::max(same, std::fabs(reinterpret_cast<const float*>(mats.data() + 122 * 64)[i] - reinterpret_cast<const float*>(once.data() + 122 * 64)[i])); Check(same < 2e-3, "  a second pass without a new blend does not move it twice", same);
        {   // the same with the drawn body turned to where the player looks
            g_fpWith = 1; play(80); const float by = FpTwistBy(FpHeadGet().yaw); Check(std::fabs(by) > 0.5f, "body turned as well, by", by);
            const FpHandsWant hw2 = g_fpHandsWant; double w1[3], e2 = 0; world(M(122), w1); for (int k = 0; k < 3; ++k) e2 += (w1[k] - place[k] - hw2.off[1][k]) * (w1[k] - place[k] - hw2.off[1][k]); Check(std::sqrt(e2) < 0.01, "  the wrist is still where the hand is", std::sqrt(e2));
            FpPlace g2, s2, a2, c2, r2_; memcpy(&g2, gun.data() + 0x88, 60); memcpy(&s2, sight.mr.data() + 0x88, 60); memcpy(&a2, armour.mr.data() + 0x88, 60); memcpy(&c2, crate.mr.data() + 0x88, 60); memcpy(&r2_, gunT.rep.data() + 0xa0, 60);
            double up[3]; world(M(120), up); double x = 0, y = 0, z = 0; for (int k = 0; k < 3; ++k) { x += (g2.p[k] - w1[k]) * (g2.p[k] - w1[k]); y += (s2.p[k] - g2.p[k]) * (s2.p[k] - g2.p[k]); z += (a2.p[k] - up[k]) * (a2.p[k] - up[k]); }
            Check(std::fabs(std::sqrt(x) - 0.08) < 0.005, "  the gun 8 cm from it", std::sqrt(x)); Check(std::fabs(std::sqrt(y) - std::sqrt(0.0032)) < 0.003, "  the sight on the gun", std::sqrt(y)); Check(std::fabs(std::sqrt(z) - 0.05) < 0.003, "  the armour on the upper arm", std::sqrt(z)); Check(!memcmp(&c2, &crate.given, 60), "  the crate still where it is");
            const float* hm = M(122); float ha[9], gl[3], mid[3]; for (int r = 0; r < 3; ++r) fparm::Turn(hm + r * 4, rot, ha + r * 3); for (int k = 0; k < 3; ++k) gl[k] = float(g2.p[k] - w1[k]); fparm::Turn(hm + 4, rot, mid); fparm::Norm(gl); fparm::Norm(mid); Check(fparm::Dot(gl, mid) > 0.99f, "  and turned with the hand", fparm::Dot(gl, mid));
            const FpHandNow hg = FpHandGet(1); double o0[3], wq[3]; world(own.data() ? reinterpret_cast<const float*>(own.data() + 122 * 64) : hm, o0); for (int k = 0; k < 3; ++k) wq[k] = hg.at[k] + hg.off[k]; double pp_[3]; memcpy(pp_, wq, 24); FpWithHand(pp_); double f1 = 0; for (int k = 0; k < 3; ++k) f1 += (pp_[k] - w1[k]) * (pp_[k] - w1[k]); Check(std::sqrt(f1) < 0.005, "  a laser's start goes to the real hand", std::sqrt(f1));
            g_fpWith = 0; play(40);
        }
        s_hand = false; play(40); arms(); const auto fresh = mats; FpSkin(smr.data()); float back_ = 0; for (int i = 0; i < 16; ++i) back_ = std::max(back_, std::fabs(reinterpret_cast<const float*>(mats.data() + 122 * 64)[i] - reinterpret_cast<const float*>(fresh.data() + 122 * 64)[i])); Check(back_ == 0, "controllers put down: the game's arm"); memcpy(&q, gun.data() + 0x88, 60); Check(!memcmp(&q, &gp, 60), "  and the gun in the game's hand");
        s_hand = true; play(40); g_fpArms = 0; play(30); memcpy(&q, gun.data() + 0x88, 60); Check(!memcmp(&q, &gp, 60), "Sam's arms = the game's: gun back"); g_fpArms = 1; s_hand = false;
    }
    {   // the drawn body stays under the player when the game turns Sam round to walk backwards
        struct Thing { std::vector<uint8_t> mr = std::vector<uint8_t>(0x400, 0), rep = mr, model = mr, ent = mr, mover = mr; FpPlace given{}; };
        static Thing pack, bag, box, cart, rock, boot; double place[3]; memcpy(place, smr.data() + 0x88, 24); float rot0[9]; memcpy(rot0, smr.data() + 0xa0, 36);
        const float bone5[3] = {0.0f, -0.05f, 1.2f};
        auto tie = [&](Thing& t, uint8_t* up, int joint, double away) { Put(t.mr, 0x28, t.rep.data()); Put(t.mr, 0x20, t.model.data()); Put(t.model, 0x48, t.ent.data()); Put(t.ent, 0x70, up); Put(t.ent, 0xb0, t.mover.data()); Put(t.mover, 0x48, t.ent.data()); if (joint >= 0) { Put(t.mover, 0xb8, g_samP + 0x20); Put(t.mover, 0x108, joint); } const double e[3] = {place[0] + away, place[1], place[2]}; memcpy(t.ent.data() + 0xc8, e, 24); };
        tie(pack, g_samP, 5, 0.3); tie(boot, g_samP, 60, 0.1); tie(bag, g_samP, -1, 0.3); tie(box, nullptr, -1, 0.3); tie(cart, g_samP, -1, 2.0); tie(rock, nullptr, -1, 0.3);
        double sam_[3]; memcpy(sam_, place, 24); float game_ = 0; double rockAt[3] = {place[0] + 0.5, place[1] + 0.5, place[2]};
        auto face = [&](float a) { game_ = a; const float m[9] = {std::sin(a), -std::cos(a), 0, std::cos(a), std::sin(a), 0, 0, 0, 1}; memcpy(smr.data() + 0xa0, m, 36); };
        auto play = [&](int n, double step) { for (int i = 0; i < n; ++i) {
            sam_[0] += step; memcpy(smr.data() + 0x88, sam_, 24); memcpy(rep.data() + 0xa0, sam_, 24); memcpy(ent.data() + 0xc8, sam_, 24); cam[0] = sam_[0] - 4;
            for (Thing* t : {&pack, &bag, &box}) { const double e[3] = {sam_[0] + 0.3, sam_[1], sam_[2]}; memcpy(t->ent.data() + 0xc8, e, 24); } { const double e[3] = {sam_[0] + 2, sam_[1], sam_[2]}; memcpy(cart.ent.data() + 0xc8, e, 24); }
            g_fpPadAt = GetTickCount64(); g_fpPadL = step != 0 ? 1.0f : 0.0f; game(0.095f, 0.055f, 1.435f); for (int b = 1; b < 6; ++b) { float* m = M(b); memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; memcpy(m + 12, bone5, 12); m[14] = 0.78f + 0.07f * b; } { float* m = M(60); memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; m[12] = -0.1f; m[14] = 0.1f; } FpGameTick(); frame(1);
            float r[9]; memcpy(r, smr.data() + 0xa0, 36);
            for (Thing* t : {&pack, &bag, &box, &cart, &rock, &boot}) { memcpy(t->given.a, r, 36); const float back = t == &cart ? -2.0f : -0.4f; for (int k = 0; k < 3; ++k) t->given.p[k] = t == &rock ? rockAt[k] : sam_[k] + back * r[3 + k] + 1.1 * r[6 + k]; memcpy(t->mr.data() + 0x88, &t->given, 60); memcpy(t->rep.data() + 0xa0, &t->given, 60); FpModel(t->mr.data()); }
        } };
        auto ahead = [&](Thing& t) { FpPlace q; memcpy(&q, t.mr.data() + 0x88, 60); return float((q.p[0] - sam_[0]) * std::cos(g_fpT.viewYaw) + (q.p[1] - sam_[1]) * std::sin(g_fpT.viewYaw)); };
        g_fpWith = 1; g_fpArms = 1; s_hand = false; pose(0, 0, 0); g_fpPadBits = 0; g_fpOn = false; g_fpSince = 0; face(0); play(60, 0.02); const float view = g_fpT.viewYaw;
        Check(g_fpOn && std::fabs(FpTwistBy(game_)) < 0.02f, "walking ahead: the body is the game's", FpTwistBy(game_)); 
        auto dirOf = [&](int bone) { const float* m = M(bone); float r[9]; memcpy(r, smr.data() + 0xa0, 36); float f[3]; fparm::Turn(m + 4, r, f); return std::atan2(f[1], f[0]); }; auto chest = [&] { return dirOf(5); };
        g_fpPadDir = 1.57f; face(1.57f); play(90, 0.02); Check(std::fabs(FpWrap(g_fpT.viewYaw - view)) < 0.01f && std::fabs(FpWrap(chest() - view) - 0.35f) < 0.03f, "sideways: the chest stays with the view, the view stays", FpWrap(chest() - view));
        Check(std::fabs(FpWrap(dirOf(60) - game_)) < 1e-3f && std::fabs(FpWrap(dirOf(1) - game_)) < 1e-3f, "  hips and feet are the game's"); const float s3 = std::fabs(FpWrap(dirOf(3) - game_)), s2 = std::fabs(FpWrap(dirOf(2) - game_)), s5 = std::fabs(FpWrap(chest() - game_)); Check(s2 > 0.3f && s3 > s2 + 0.2f && s5 > s3 + 0.2f, "  the spine shares the twist", s3);
        { float gap = 0; for (int b = 2; b < 6; ++b) { const float* p = M(b) + 12, *o = M(b - 1) + 12; gap = std::max(gap, std::fabs(std::sqrt((p[0] - o[0]) * (p[0] - o[0]) + (p[1] - o[1]) * (p[1] - o[1]) + (p[2] - o[2]) * (p[2] - o[2])) - 0.07f)); } Check(gap < 1e-4f, "  its joints keep their distances", gap); }
        g_fpPadDir = kFpPi; face(3.0f); play(200, -0.02); const float round_ = FpWrap(g_fpT.viewYaw - view); Check(std::fabs(round_) > 2.7f && std::fabs(FpWrap(game_ - g_fpT.gazeYaw)) < 0.1f, "backwards: the view came round to his front", round_);
        Check(std::fabs(FpWrap(g_fpPadOffset.load() - (g_fpT.offset - round_))) < 0.05f, "  the stick keeps his course", g_fpPadOffset.load()); Check(std::fabs(FpWrap(chest() - g_fpT.viewYaw)) < 0.65f, "  the chest is near the view", FpWrap(chest() - g_fpT.viewYaw));
        const auto rel = [&](Thing& t) { FpPlace q; memcpy(&q, t.mr.data() + 0x88, 60); return FpWrap(std::atan2(q.p[1] - sam_[1], q.p[0] - sam_[0]) - g_fpT.viewYaw); };
        Check(std::fabs(rel(pack)) > 2.4f, "  the pack on his back is behind you", rel(pack)); Check(std::fabs(rel(bag)) > 2.3f, "  what hangs on him without a joint too", rel(bag)); Check(std::fabs(rel(box)) > 2.3f, "  and cargo the game keeps apart from him", rel(box));
        FpPlace q; memcpy(&q, boot.mr.data() + 0x88, 60); Check(!memcmp(&q, &boot.given, 60), "  a thing on his foot stays with the foot"); memcpy(&q, cart.mr.data() + 0x88, 60); Check(!memcmp(&q, &cart.given, 60), "  a carrier he pulls stays where it is"); memcpy(&q, rock.mr.data() + 0x88, 60); Check(!memcmp(&q, &rock.given, 60), "  and a rock he passes");
        memcpy(&q, pack.rep.data() + 0xa0, 60); { FpPlace m; memcpy(&m, pack.mr.data() + 0x88, 60); double e = 0; for (int k = 0; k < 3; ++k) e += std::fabs(q.p[k] - m.p[k]); Check(e < 1e-4, "  its owner is where it is (visibility box)", e); }
        const FpHeadNow hn = FpHeadGet(); Check(std::fabs(FpWrap(hn.yaw - game_)) < 1e-3, "  the game's own body is still known", hn.yaw);
        { const auto once = mats; FpSkin(smr.data()); float d = 0; for (size_t i = 0; i < mats.size() / 4; ++i) d = std::max(d, std::fabs(reinterpret_cast<const float*>(mats.data())[i] - reinterpret_cast<const float*>(once.data())[i])); Check(d < 1e-3, "  no new bones: not turned twice", d); }
        // with the hand up: the wrist is where the hand is, also on the turned body
        s_handPose = {0, 0, 0, 1, 0.1f, -0.35f, -0.35f}; s_hand = true; g_fpSkel = nullptr; for (int i = 0; i < 60; ++i) { play(1, -0.02); }
        s_hand = false;
        static uint8_t cut = 0; g_pCap60 = &cut; cut = 1; play(3, 0); memcpy(&q, pack.mr.data() + 0x88, 60); Check(!g_fpOn && !memcmp(&q, &pack.given, 60) && std::fabs(FpWrap(chest() - game_)) < 1e-3, "cutscene: body and pack are the game's at once"); cut = 0; g_pCap60 = nullptr;
        // the game's own look-around camera at his head: first person stays; a room's fixed camera: the game's picture
        face(0); play(60, 0); Check(g_fpOn, "back in first person"); { const double keep[3] = {cam[0], cam[1], cam[2]}; const double c1[3] = {sam_[0], sam_[1], sam_[2] + 1.5};
          for (int i = 0; i < 40; ++i) { memcpy(cam, c1, 24); game(0.095f, 0.055f, 1.435f); g_clock += 0.02; FpSkin(smr.data()); FpViewTick(cam, R, F, U); } Check(g_fpOn, "look-around camera: first person stays"); g_pivotOn = 1; for (int i = 0; i < 40; ++i) { g_clock += 0.02; FpViewTick(cam, R, F, U); } Check(g_fpOn, "  also while it turns in place");
          memcpy(cam, keep, 24); for (int i = 0; i < 40; ++i) { g_clock += 0.02; FpViewTick(cam, R, F, U); } Check(!g_fpOn, "a private room's camera: the game's picture"); g_pivotOn = 0;
          auto run = [&] { for (int i = 0; i < 40; ++i) { g_clock += 0.02; FpViewTick(cam, R, F, U); } }; run(); Check(g_fpOn, "  the camera moves again: first person"); g_fpGunKind = 0x31; run(); g_pivotOn = 1; run(); Check(g_fpOn, "FP73: a ladder held far down turns the camera in place: first person stays"); g_fpGunKind = 0; run(); Check(g_fpOn, "  put down, the camera still stands: stays"); g_pivotOn = 0; run(); g_pivotOn = 1; run(); Check(!g_fpOn, "  the next time with empty hands: the room again"); g_pivotOn = 0; run(); }
        memcpy(smr.data() + 0xa0, rot0, 36); g_fpWith = 0;
    }
    {
        printf("-- the right stick while a wheel is open\n");
        g_fpViewAt = GetTickCount64(); g_fpPadCorr = 0.4f; g_fpPadPitch = -0.6f; g_fpPadOffset = 0.5f; bool same = true;
        for (int i = 0; i < 16; ++i) { const float a = i * 0.3927f, x = std::cos(a), y = std::sin(a); float lx = 0, ly = 0, rx = x, ry = y; FpPad(false, false, true, lx, ly, rx, ry); same = same && rx == x && ry == y; }
        Check(same, "all 16 directions reach the game as pushed");
        float lx = 0, ly = 1, rx = 0, ry = 1; FpPad(false, false, true, lx, ly, rx, ry); Check(std::fabs(lx) > 0.4f && ry == 1, "  walking on keeps its course", lx);
        lx = ly = rx = 0; ry = 1; FpPad(false, false, false, lx, ly, rx, ry); Check(ry == -0.6f && rx == 0.4f, "  no wheel: up and down come from the head, as before", ry);
    }
    {
        printf("-- the HUD on the right wrist\n");
        // Head at 1.6 m looking 45 degrees down; the hand in front of the chest, the back of it straight up, fingers to the left.
        const float eye[3] = {0, 1.6f, 0}, eq[4] = {-0.38268f, 0, 0, 0.92388f}, hp[3] = {0, 1.2f, -0.4f}, hq[4] = {0, 0, 0.70711f, 0.70711f};
        const wrist::Place o = wrist::Put(hp, hq, eye, eq, 0.11f, 0.13f, 0.06f);
        float x[3], y[3], z[3], b[3]; wrist::Turn(o.q, 1, 0, 0, x); wrist::Turn(o.q, 0, 1, 0, y); wrist::Turn(o.q, 0, 0, 1, z); wrist::Turn(hq, 0, 1, 0, b);
        Check(z[1] > 0.99f, "faces out of the back of the arm", z[1]);
        Check(y[2] < -0.99f, "its top is away from the player", y[2]);
        Check(x[0] > 0.99f, "reads left to right", x[0]);
        Check(std::fabs(o.p[1] - 1.26f) < 0.001f, "6 cm off the arm", o.p[1]);
        Check(std::fabs(o.p[0] - (o.w - 0.11f) / 2 - b[0] * 0.13f) < 0.001f, "the first part sits on the wrist", o.p[0]);
        Check(o.facing > 0.5f, "seen from here", o.facing);
        const float palm[4] = {0, 0, -0.70711f, 0.70711f}; Check(wrist::Put(hp, palm, eye, eq, 0.11f, 0.13f, 0.06f).facing < -0.3f, "palm up: turned away"); Check(wrist::Put(hp, palm, eye, eq, 0.11f, 0.13f, 0.06f, true).facing > 0.3f && wrist::Put(hp, hq, eye, eq, 0.11f, 0.13f, 0.06f, true).facing < -0.3f, "on the left arm: the other way round");
        std::srand(5); float worst = 0;
        for (int i = 0; i < 20000; ++i) {
            float q[2][4]; for (auto& v : q) { float l = 0; for (float& k : v) { k = std::rand() / float(RAND_MAX) - 0.5f; l += k * k; } l = std::sqrt(l); for (float& k : v) k /= l; }
            const wrist::Place r = wrist::Put(hp, q[0], eye, q[1], 0.11f, 0.13f, 0.06f); float n[3], u[3], h[3], w[3];
            wrist::Turn(r.q, 0, 0, 1, n); wrist::Turn(q[0], 1, 0, 0, h); wrist::Turn(r.q, 0, 1, 0, u); wrist::Turn(q[1], 0, 1, 0, w);
            float e = std::fabs(1 - wrist::Dot(n, h)); if (std::fabs(wrist::Dot(w, h)) < 0.97f && wrist::Dot(u, w) <= 0) e = 1;
            if (!(e <= worst)) worst = e;
        }
        Check(worst < 0.001f, "any hand and head: on the arm, never upside down", worst);
        for (const int* s : {new int[2]{2112, 2304}, new int[2]{1920, 1080}, new int[2]{2560, 1440}}) {
            const wrist::Box a = wrist::Part(0, s[0], s[1]), c = wrist::Part(1, s[0], s[1]);
            Check(a.x0 > 0 && a.x1 < c.x0 && c.x1 < s[0] && a.y1 < s[1] && a.y0 == c.y0 && a.y1 == c.y1 && a.x1 - a.x0 + c.x1 - c.x0 <= 640 && a.y1 - a.y0 + wrist::RowPx(a.y1 - a.y0) <= 800, "parts lie in the picture", float(s[0]));
        }
        {
            const wrist::Box a = wrist::Part(0, 2112, 2304); const int part = a.x1 - a.x0, row = wrist::RowPx(a.y1 - a.y0); const float wide = 16.0f * 2304 / (9.0f * 2112); wrist::Box s[28];
            static const char* const kPic[10] = {" _ | ||_|", "     |  |", " _  _||_ ", " _  _| _|", "   |_|  |", " _ |_  _|", " _ |_ |_|", " _   |  |", " _ |_||_|", " _ |_| _|"};
            bool all = true, inside = true; float form = 0;
            for (int n = 0; n < 10; ++n) {
                const int k = wrist::Digits(n, part, row, wide, s, 28), H = int(row * 0.76f), y0 = (row - H) / 2, w = std::max(3, int(H * 0.52f / wide)), x0 = (part - w) / 2; form = w * wide / H;
                auto lit = [&](float u, float v) { const int x = int(x0 + u * w), y = int(y0 + v * H); for (int i = 0; i < k; ++i) if (x >= s[i].x0 && x < s[i].x1 && y >= s[i].y0 && y < s[i].y1) return true; return false; };
                const float at[9][2] = {{-1, 0}, {0.5f, 0.05f}, {-1, 0}, {0.04f, 0.25f}, {0.5f, 0.5f}, {0.94f, 0.25f}, {0.04f, 0.75f}, {0.5f, 0.95f}, {0.94f, 0.75f}};
                for (int i = 0; i < 9; ++i) if (at[i][0] >= 0 && lit(at[i][0], at[i][1]) != (kPic[n][i] != ' ')) { all = false; printf("     digit %d place %d\n", n, i); }
            }
            Check(all, "ammo digits 0 to 9 read right"); Check(form > 0.4f && form < 0.6f, "  upright, not stretched", form);
            for (int n : {0, 7, 36, 100, 888, 8888, 99999}) { const int k = wrist::Digits(n, part, row, wide, s, 28); inside = inside && k > 0; for (int i = 0; i < k; ++i) inside = inside && s[i].x0 >= 0 && s[i].x1 <= part && s[i].y0 >= 0 && s[i].y1 <= row && s[i].x0 < s[i].x1 && s[i].y0 < s[i].y1; }
            Check(inside, "  up to four of them inside the row"); Check(wrist::Digits(-1, part, row, wide, s, 28) == 0, "  no weapon: nothing");
        }
        wrist::Pick p; double t = 10; bool on = false, tap = true; auto run = [&](double sec, bool seen, bool d) { bool all = true; for (double e = t + sec; t < e; t += 0.0139) { on = p.Step(t, true, seen, d); all = all && on; } return all; };
        run(0.1, true, false); Check(on, "on the wrist"); tap = run(0.12, true, true) && run(0.5, true, false); Check(tap, "a tap leaves it there");
        run(0.5, true, true); Check(!on, "wheel open: back ahead"); run(0.6, true, false); Check(on, "wheel closed: on the wrist again");
        Check(run(0.5, false, false), "hand not seen for a moment: stays"); run(0.4, false, false); Check(!on, "not seen longer: back ahead");
    }
    for (int turn = -150; turn <= 150; turn += 30) for (int down = -60; down <= 115; down += 5) {  // FP74: the hand from up over ahead to past straight down
        const float a = down * kFpPi / 180, y = turn * kFpPi / 180, s = std::sin(y), c = std::cos(y);
        const float f[3] = {std::cos(a) * s, -std::sin(a), -std::cos(a) * c}, u[3] = {std::sin(a) * s, std::cos(a), -std::sin(a) * c}; float r = 9, p = 9;
        const bool ok = FpPoint(f, u, &r, &p) && std::fabs(FpWrap(r - y)) < 0.01f && std::fabs(p + std::min(a, kFpPi / 2)) < 0.01f;
        if (!ok) { ++bad; printf("FAIL hand %d right, %d down: %.1f %.1f\n", turn, down, r * 57.3f, p * 57.3f); }
    }
    printf("%d failed\n", bad); return bad != 0;
}
