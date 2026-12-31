// FP58: reloading by hand with the game's own magazines. A gun has two loose ones, entities of their own (records at weapon +0x2f0, 0x18 each:
// 0 the one that was in it, 1 the fresh one). The game's reload animation calls four things in turn, read in exe+0x300fc20 and 0x28883c0: the gun's own
// magazine hidden and the old one shown in the hand, dropped, the fresh one in the hand, loaded. Here the player's hand decides when each happens.
static const struct { uint32_t rva; uint8_t code[16]; } kFpMag[] = {  // exe+0x2911200 does the second for the game, but the names of its points come out empty in this game: at Sam's feet (12-29)
    {0x29253f0, {0xf6, 0x81, 0x52, 0x04, 0x00, 0x00, 0x01, 0x75, 0x07, 0x80, 0x89, 0xe0, 0x02, 0x00, 0x00, 0x02}},  // (weapon): its own magazine hidden
    {0x2daec60, {0x48, 0x85, 0xd2, 0x0f, 0x84, 0xa2, 0x02, 0x00, 0x00, 0x48, 0x8b, 0xc4, 0x56, 0x57, 0x41, 0x54}},  // (magazine, entity, &point, &own point): on that point of the entity
    {0x293c900, {0x40, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0x01, 0x48, 0x8b, 0xf9, 0x48, 0x85, 0xc0, 0x74}},  // (record): let go of, it falls
    {0x293b130, {0xf6, 0x81, 0x52, 0x04, 0x00, 0x00, 0x01, 0x75, 0x07, 0x80, 0xa1, 0xe0, 0x02, 0x00, 0x00, 0xfd}},  // (weapon): its own magazine shown
    {0x293b260, {0x48, 0x8b, 0x49, 0x08, 0xb2, 0x01, 0x48, 0x8b, 0x01, 0x48, 0xff, 0xa0, 0xa0, 0x00, 0x00, 0x00}},  // (record): hidden
    {0x235f640, {0x40, 0x53, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0x05, 0xe3, 0x19, 0xc0, 0x02, 0x48, 0x33, 0xc4}},  // (entity, hidden)
    {0x190aa00, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0xc7, 0x01, 0x00, 0x00, 0x00, 0x00}},  // (&name, text)
    {0x190ad20, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x19, 0x48, 0x8d, 0x05, 0x70, 0x7f, 0xc5, 0x02}},  // (&name): done with it
    {0x27e1580, {0x40, 0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xec, 0xb0, 0x00, 0x00, 0x00, 0x0f, 0xb6, 0x81, 0x78}},  // (his weapons): rounds from the spare ones into the weapon in use
};
enum { kMagHide, kMagShowAt, kMagDrop, kMagBack, kMagAway, kMagHidden, kMagName, kMagNameEnd, kMagFill };
static bool g_fpMagOk = false;
static std::atomic<bool> g_fpMagNear{false};  // the left hand could take the magazine out
struct FpMagAt { double p[3]; float a[9]; double t; float gun[9]; float mid[3], s, c; uint8_t* drum = nullptr; bool grip = false; };  // drum: the weapon whose drum it is, no loose magazine
//  // mid: from its place to its middle, in its own axes; s, c: how far it leans to the front (the handgun's lies along the grip)
// gun: the weapon's axes (right, along the barrel, up)
static FpMagAt g_fpMagWell{}, g_fpMagHand{};        // under g_fpHeadLock, as drawn: where the gun's magazine sits; the fresh one
static std::atomic<uint8_t*> g_fpMagLoose{nullptr};  // its fresh magazine, wherever that is
static std::atomic<uint8_t*> g_fpMagGun{nullptr};  // the entity of the weapon in the hand, if it has loose magazines
static std::atomic<uint8_t*> g_fpMagNew{nullptr}, g_fpMagOld{nullptr};   // the fresh one's entity while it is in the hand; the old one's until it falls
// 0-2: the middle of a loose magazine from the bone of the weapon's own one, in the magazine's axes; 3: [FirstPerson] MagTest, so many ms the old one stays at
// the weapon, to compare; 4-6: a held one's middle from the root of the middle finger: along the fingers, out of the palm, to the thumb's side; 7: Sam's arms as the game moves them.
// 8-10: the middle of a shotgun's drum from its bone, in the bone's axes; 11-13: a held drum's middle, as 4-6. 14: the charging handle held that far back.
static volatile float g_fpMagTune[16] = {0, -0.036f, -0.0715f, 0, 0.012f, 0.034f, 0.065f, 0, 0, 0, 0, 0.03f, 0.085f, -0.02f};
// FP59: the shotguns have the two records but no model for them, in the game Sam's hand is empty as well (seen from four sides, 12-30). Their drum gets a bone of the gun for it (..._Box, fp_mesh.inc):
// while the hand has it, that bone is drawn in the hand; let go of: not drawn, the gun is empty until a new one is in.
static std::atomic<uint8_t*> g_fpMagWeapon{nullptr};  // the entity of the weapon in the hand
static std::atomic<int> g_fpDrumState{0};             // 0 on the gun, 1 gone, 2 in the hand, 3 the hand takes it out, 4 falls
// FP62: the magazine in the gun is taken out by the left hand: first it only slides along its well, then it is in the hand. How far it slid; since when it is loose (0: not yet).
static std::atomic<float> g_fpMagSlide{0}; static std::atomic<double> g_fpMagFree{0};
static FpMagAt g_fpMagOut{};                          // where the one that is taken out is drawn; under g_fpHeadLock
struct FpDrum { uint8_t* mr = nullptr; int state = 0; std::vector<int> bones; float p[3], a[9]; double t = 0; };  // bones: the drum and what hangs on it; p, a: where to draw it, in the gun's space
static FpDrum g_fpDrum; static SRWLOCK g_fpDrumLock = SRWLOCK_INIT;
static struct { uint8_t* mats = nullptr; std::vector<float> own, put; } g_fpDrumKept[2];  // under g_fpDrumLock
// The gun's own matrices back, if what was put there is still there. Under g_fpDrumLock.
static void FpDrumOwn(uint8_t* mats, int flip, size_t n) {
    auto& k = g_fpDrumKept[flip & 1]; const auto& b = g_fpDrum.bones; if (k.mats != mats || k.put.size() != b.size() * 16) { k.mats = nullptr; return; }
    float* m = reinterpret_cast<float*>(mats); bool same = true;
    for (size_t i = 0; i < b.size(); ++i) same = same && size_t(b[i]) < n && !memcmp(m + b[i] * 16, &k.put[i * 16], 64);
    if (same) for (size_t i = 0; i < b.size(); ++i) memcpy(m + b[i] * 16, &k.own[i * 16], 64);
    k.mats = nullptr;
}
static bool FpDrumMats(uint8_t* mr, uint8_t** mats, int* flip, size_t* n) {
    uint8_t* rec[10] = {}; if (!FpRead(flip, mr + 0x260, 4) || !FpRead(rec, mr + 0x180 + (*flip & 1) * 0x70, sizeof rec) || !rec[8] || rec[9] <= rec[8]) return false;
    *mats = rec[8]; *n = size_t(rec[9] - rec[8]) / 64; return *n < 512;
}
// After the game's blend of the gun, and again when it is placed.
static void FpDrumPut(uint8_t* mr) {
    if (!mr || g_fpDrum.mr != mr) return;
    AcquireSRWLockExclusive(&g_fpDrumLock); uint8_t* mats = nullptr; int flip = 0; size_t n = 0;
    if (g_fpDrum.mr == mr && FpDrumMats(mr, &mats, &flip, &n)) {
        FpDrumOwn(mats, flip, n); const FpDrum& d = g_fpDrum; float* m = reinterpret_cast<float*>(mats); bool ok = d.state && g_fpDrumState.load() && !d.bones.empty(); for (int b : d.bones) ok = ok && size_t(b) < n;
        if (ok) {
            auto& k = g_fpDrumKept[flip & 1]; const size_t c = d.bones.size(); k.own.resize(c * 16); k.put.resize(c * 16); for (size_t i = 0; i < c; ++i) memcpy(&k.own[i * 16], m + d.bones[i] * 16, 64);
            const float* r = &k.own[0]; float R[9], T[9], D[9]; const bool turn = fparm::Axes(r, r + 4, R);
            for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) T[x * 3 + y] = R[y * 3 + x];
            fparm::Mul(T, d.a, D);
            for (size_t i = 0; i < c && turn; ++i) {
                float* o = m + d.bones[i] * 16; const float* w = &k.own[i * 16]; float v[3]; const bool hand = d.state >= 2 && Now() - d.t < 0.5;
                for (int x = 0; x < 3; ++x) { if (hand) fparm::Turn(w + x * 4, D, o + x * 4); else o[x * 4] = o[x * 4 + 1] = o[x * 4 + 2] = 0; v[x] = w[12 + x] - r[12 + x]; }
                if (hand) { fparm::Turn(v, D, v); for (int x = 0; x < 3; ++x) o[12 + x] = d.p[x] + v[x]; }
            }
            for (size_t i = 0; i < c; ++i) memcpy(&k.put[i * 16], m + d.bones[i] * 16, 64);
            k.mats = mats;
        }
    }
    ReleaseSRWLockExclusive(&g_fpDrumLock);
}
static uint8_t* FpMagEntity(uint8_t* mr) { uint8_t* model = nullptr, *e = nullptr; return FpRead(&model, mr + 0x20, 8) && model && FpRead(&e, model + 0x48, 8) ? e : nullptr; }
// How a magazine is held: in the closed left fist, its feed end out on the thumb's side, the front to the fingers. Close to the weapon it turns into place.
static bool FpMagHold(const FpMagAt& w, const FpJointNow* j, FpPlace& to);
static void FpMagTaken(const FpMagAt& w, const FpJointNow* j, FpPlace& to) {
    using namespace fparm; const float s = g_fpMagSlide.load(); const double free_ = g_fpMagFree.load(); FpPlace h = to; memcpy(to.p, w.p, 24); memcpy(to.a, w.a, 36);
    for (int k = 0; k < 3; ++k) to.p[k] -= (w.drum ? w.gun[6 + k] : w.s * w.a[3 + k] + w.c * w.a[6 + k]) * s;
    if (free_ > 0 && FpMagHold(w, j, h)) { const float e = float(std::clamp((Now() - free_) / 0.12, 0.0, 1.0)); Mix(to.a, h.a, e, to.a); for (int k = 0; k < 3; ++k) to.p[k] += (h.p[k] - to.p[k]) * e; }
}
static void FpMagWhere(uint8_t* mr, FpPlace& to) {
    using namespace fparm;
    uint8_t* const fresh = g_fpMagNew.load(), *old = g_fpMagOld.load(); if (!fresh && !old) return;
    uint8_t* const e = FpMagEntity(mr); if (!e || (e != fresh && e != old)) return;
    const double now = Now(); FpJointNow j[4]; int id[4] = {38, 42, 45, 52};
    AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell; for (int i = 0; i < 4; ++i) j[i] = g_fpJoints[id[i]]; ReleaseSRWLockShared(&g_fpHeadLock);
    if (now - w.t > 0.3) return;
    if (e == old) { FpMagTaken(w, j, to); return; }
    FpMagHold(w, j, to);
}
static bool FpMagHold(const FpMagAt& w, const FpJointNow* j, FpPlace& to) {
    using namespace fparm; const double now = Now(); const int t4 = w.drum ? 11 : 4;
    for (int i = 0; i < 4; ++i) if (!j[i].moved || now - j[i].t > 0.25) return false;
    float in[3], ac[3], f[9], hand[9], t[9]; for (int k = 0; k < 3; ++k) { in[k] = j[2].to[k] - j[0].to[k]; ac[k] = j[1].to[k] - j[3].to[k]; }
    if (!Axes(in, ac, f)) return false;
    memcpy(hand, f + 6, 12); memcpy(hand + 3, f, 12); memcpy(hand + 6, f + 3, 12);  // right (out of the left palm), ahead, up
    float lean[9]; memcpy(lean, hand, 12); for (int k = 0; k < 3; ++k) { lean[3 + k] = w.c * hand[3 + k] + w.s * hand[6 + k]; lean[6 + k] = w.c * hand[6 + k] - w.s * hand[3 + k]; }  // upright in the fist
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) t[r * 3 + c] = Dot(w.a + r * 3, w.gun + c * 3);
    Mul(t, lean, to.a);
    for (int k = 0; k < 3; ++k) to.p[k] = j[2].at[k] + j[2].to[k] + f[k] * g_fpMagTune[t4] + hand[k] * g_fpMagTune[t4 + 1] + hand[6 + k] * g_fpMagTune[t4 + 2];
    // from here to.p is its middle; at the end it goes back to its place
    const auto back = [&] { float m[3]; Turn(w.mid, to.a, m); for (int k = 0; k < 3; ++k) to.p[k] -= m[k]; };
    double q = 0; float off[3], wm[3]; Turn(w.mid, w.a, wm); for (int k = 0; k < 3; ++k) { off[k] = float(to.p[k] - w.p[k] - wm[k]); q += off[k] * off[k]; }
    const float near_ = std::clamp((0.14f - float(std::sqrt(q))) / 0.08f, 0.0f, 1.0f); if (near_ <= 0) { back(); return true; }
    Mix(to.a, w.a, near_, to.a);  // and into line with the well: what is left is the way in
    float way[3]; for (int k = 0; k < 3; ++k) way[k] = w.drum ? w.gun[6 + k] : w.s * w.a[3 + k] + w.c * w.a[6 + k];
    const float in_ = Dot(off, way); for (int k = 0; k < 3; ++k) to.p[k] -= (off[k] - way[k] * in_) * near_ * 0.8f;
    back(); return true;
}
template <class... A> static void FpMagCall(int i, A... a) { reinterpret_cast<void(__fastcall*)(A...)>(g_base + kFpMag[i].rva)(a...); }
static void FpMagShowAt(uint8_t* mag, uint8_t* on, const char* point) {  // as exe+0x2911200
    uint8_t** vt = *reinterpret_cast<uint8_t***>(mag); void* n = nullptr, *own = nullptr;
    reinterpret_cast<void(__fastcall*)(uint8_t*)>(vt[0xa8 / 8])(mag); FpMagCall(kMagHidden, mag, uint8_t(0));
    FpMagCall(kMagName, &n, point); FpMagCall(kMagName, &own, ""); FpMagCall(kMagShowAt, mag, on, &n, &own); FpMagCall(kMagNameEnd, &own); FpMagCall(kMagNameEnd, &n);
    *reinterpret_cast<float*>(mag + 0x3cc) = 2.0f;
}
static void FpMagPut(uint8_t* mag, const FpMagAt& at) {  // to where it was drawn: the game has it at its own hand
    struct alignas(32) { double p[3]; float a[9]; float pad[7]; } w{}; memcpy(w.p, at.p, 24); memcpy(w.a, at.a, 36);
    if (at.t && g_sigs[S_FPSETXF].at) reinterpret_cast<void(__fastcall*)(uint8_t*, const void*)>(g_sigs[S_FPSETXF].at)(mag, &w);
}
// Where the game's own code faults (a crash leaves no other trace): the address and what lies on the stack that looks like a caller.
static LONG CALLBACK FpFault(EXCEPTION_POINTERS* e) {
    static std::atomic<int> says{0};
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const uint8_t* ip = reinterpret_cast<uint8_t*>(e->ContextRecord->Rip); const size_t text = 0x3b3a000;
    if (ip && (ip < g_base || ip >= g_base + text)) return EXCEPTION_CONTINUE_SEARCH;
    ULONG_PTR low = 0, high = 0; GetCurrentThreadStackLimits(&low, &high); if (reinterpret_cast<ULONG_PTR>(&low) - low < 0x10000) return EXCEPTION_CONTINUE_SEARCH;  // no room left to write it down: it would crash here instead
    if (says++ >= 12) return EXCEPTION_CONTINUE_SEARCH;
    std::string l; char b[24]; const uint64_t* sp = reinterpret_cast<uint64_t*>(e->ContextRecord->Rsp);
    for (int i = 0, n = 0; i < 400 && n < 24; ++i) { uint8_t* v = nullptr; if (!FpRead(&v, sp + i, 8)) break; if (v > g_base + 0x1000 && v < g_base + text) { sprintf_s(b, " %llx", (unsigned long long)(v - g_base)); l += b; ++n; } }
    Log("FAULT in the game at %llx, address %llx, rcx %llx rdx %llx rax %llx rbx %llx, callers%s", (unsigned long long)(ip ? ip - g_base : 0), (unsigned long long)e->ExceptionRecord->ExceptionInformation[1], e->ContextRecord->Rcx, e->ContextRecord->Rdx, e->ContextRecord->Rax, e->ContextRecord->Rbx, l.c_str());
    return EXCEPTION_CONTINUE_SEARCH;
}
// "May he reload now" (his weapons), asked by all of the game's own reloads (exe+0x2884xxx, 0x28bdae1, 0x28dfdxx). With the VR hands the gun reloads when the player does it: by hand or by the button, not by itself when it is empty.
static std::atomic<uint8_t*> g_fpMagHold{nullptr};  // Sam's weapons; the state of the magazine, as XrSetMag
typedef bool(__fastcall* FnFpMayReload)(uint8_t* hold); static FnFpMayReload o_fpMayReload = nullptr;
static bool __fastcall H_FpMayReload(uint8_t* hold) {
    if (!o_fpMayReload(hold)) return false;
    if (!g_fpOn || hold != g_fpMagHold.load() || !XrByHand()) return true;
    if (Now() - g_fpReloadAsk.load() < 0.5 && g_fpMagNow.load() <= 0) return true;
    static std::atomic<double> told{0}; static std::atomic<int> says{0}; const double now = Now(); if (now - told.load() > 2 && says < 100) { told = now; ++says; Log("FPB the game wanted to reload by itself: no"); }
    return false;
}
// FP61: shots. All bullets of the game go into its bullet system here (exe+0x2916860; the description: where from +0x60, how fast +0x70, floats). The game sends Sam's to
// what its own camera looks at, and that camera comes after the hand by 5 to 25 degrees (user's log 12-30). So they leave the gun as it is drawn, along its barrel.
// The weapon's own shot function (exe+0x2984220) keeps the direction before the spread at +0xf4: the bullet is turned from that, its spread stays.
typedef void(__fastcall* FnFpBullet)(uint8_t* sys, uint8_t* d); static FnFpBullet o_fpBullet = nullptr;
typedef void(__fastcall* FnFpShot)(uint8_t* gun); static FnFpShot o_fpShot = nullptr;
static thread_local uint8_t* t_fpShot = nullptr;
// A shotgun's pellets are made in exe+0x294c9a0 from one description, each turned by chance from its direction (+0x70): that is the volley's.
typedef void(__fastcall* FnFpPellets)(uint8_t* d, uint8_t* cfg, const void* at, float spread, float part); static FnFpPellets o_fpPellets = nullptr;
static thread_local uint8_t* t_fpVolley = nullptr;
static void __fastcall H_FpPellets(uint8_t* d, uint8_t* cfg, const void* at, float spread, float part) { uint8_t* const was = t_fpVolley; t_fpVolley = d; o_fpPellets(d, cfg, at, spread, part); t_fpVolley = was; }
static int g_fpShotOn = 1;
static void FpBulletAim(uint8_t* d, uint32_t from) {
    if (!g_fpShotOn || !g_fpOn || !XrByHand() || (!g_fpGunOut.load() && from != 0x2978760)) return;  // the sticky gun counts no rounds
    float s[3], v[3], n[3]; double gun[3], at[3]; float ga[9]; const double now = Now();
    if (!FpRead(s, d + 0x60, 12) || !FpRead(v, d + 0x70, 12)) return;
    const auto rig = FpRigSeen();
    if (now - rig.at > 0.25 || !FpGunNow(gun, ga)) return;
    double q = 0; for (int k = 0; k < 3; ++k) { at[k] = s[k]; q += (s[k] - gun[k]) * (s[k] - gun[k]); }
    uint8_t *who = nullptr, *sam = RpGetSam(); FpRead(&who, d + 0x20, 8);
    static std::atomic<int> says{0};
    if (!(q < 1.5 * 1.5)) return;
    if (!sam || who != sam + 0x20) { if (says++ < 200) Log("FPB shot by the gun, but not Sam's: %p, Sam %p, from %x", who, sam, from); return; }
    const float speed = std::sqrt(fparm::Dot(v, v)); if (!(speed > 1)) { if (says++ < 200) Log("FPB shot: Sam's, but no speed yet (%.2f, from %x)", speed, from); return; }
    const uint8_t* const before = t_fpVolley ? t_fpVolley + 0x70 : t_fpShot ? t_fpShot + 0xf4 : nullptr;
    if (!before || !FpRead(n, before, 12) || !fparm::Norm(n) || fparm::Dot(n, v) < 0.7f * speed) { memcpy(n, v, 12); fparm::Norm(n); }
    const float* b = rig.a + 3; const float c = std::clamp(fparm::Dot(n, b), -1.0f, 1.0f); float e[3]; fparm::Cross(n, b, e);
    if (fparm::Norm(e)) { float r[9]; fparm::About(e, std::acos(c), r); fparm::Turn(v, r, v); }
    if (fparm::Dot(v, b) < 0.5f * speed) { if (says++ < 200) Log("FPB shot: turned the wrong way (%.2f), left as it was", fparm::Dot(v, b) / speed); return; }
    FpWithHand(at); double m = 0; for (int k = 0; k < 3; ++k) { m += (at[k] - s[k]) * (at[k] - s[k]); s[k] = float(at[k]); }
    memcpy(d + 0x60, s, 12); memcpy(d + 0x70, v, 12);
    if (says++ < 200) Log("FPB shot: %.1f degrees onto the barrel, moved %.0f cm, %.0f m/s, spread %.1f, the game's gun pointed %.1f beside it (from %x), %.1f from where your hand points", std::acos(c) * 57.2958f, std::sqrt(m) * 100, speed, std::acos(std::clamp(fparm::Dot(v, b) / speed, -1.0f, 1.0f)) * 57.2958f, std::acos(std::clamp(fparm::Dot(ga + 3, n), -1.0f, 1.0f)) * 57.2958f, from, [&] { AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; ReleaseSRWLockShared(&g_fpHeadLock); return w.barOk ? std::acos(std::clamp(fparm::Dot(v, w.bar) / speed, -1.0f, 1.0f)) * 57.2958f : -1.0f; }());
}
static void __fastcall H_FpBullet(uint8_t* sys, uint8_t* d) { if (d) FpBulletAim(d, uint32_t(static_cast<uint8_t*>(_ReturnAddress()) - g_base)); o_fpBullet(sys, d); }
// Grenades, rockets, what the sticky gun shoots: things of their own that fly. The weapon's fire function (exe+0x2917260) fills in one description for all and gives it to
// one of these, by the kind of the round: each (the thing, the description, ...).
struct FpFly { uint32_t rva; uint8_t code[12]; }; static const FpFly kFpFly[5] = {
    {0x2977650, {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48}}, {0x2977cb0, {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48}},
    {0x2978170, {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48}}, {0x2978760, {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x18, 0x56, 0x57, 0x41, 0x54, 0x41}},
    {0x295d030, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b}}};
typedef void*(__fastcall* FnFpFlying)(uint8_t* thing, uint8_t* d, void* c, void* e); static FnFpFlying o_fpFlying[5] = {};
template <int I> static void* __fastcall H_FpFlying(uint8_t* thing, uint8_t* d, void* c, void* e) {
    static std::atomic<int> says{0}; float s[3], v[3], ga[9]; double gun[3] = {};
    if (d && FpRead(s, d + 0x60, 12) && FpRead(v, d + 0x70, 12) && says++ < 30) {
        const bool g = FpGunNow(gun, ga); Log("FPB flying thing %x: speed %.1f, %.0f cm from the gun, gun %d out %d", kFpFly[I].rva, std::sqrt(fparm::Dot(v, v)), std::sqrt((s[0] - gun[0]) * (s[0] - gun[0]) + (s[1] - gun[1]) * (s[1] - gun[1]) + (s[2] - gun[2]) * (s[2] - gun[2])) * 100, int(g), int(g_fpGunOut.load()));
    }
    if (d) FpBulletAim(d, kFpFly[I].rva);
    return o_fpFlying[I](thing, d, c, e);
}
// The grenade launcher: exe+0x291a750 (the weapon's record, where from: three doubles and the axes right, ahead, up, the speed, ...). Grenades from the bare hand and other
// people's come here too: only what the weapon in Sam's hand shoots is turned.
typedef void*(__fastcall* FnFpLaunch)(uint8_t* rec, const uint8_t* at, float* v, float time, uint8_t a, uint32_t b); static FnFpLaunch o_fpLaunch = nullptr;
static void* __fastcall H_FpLaunch(uint8_t* rec, const uint8_t* at, float* v, float time, uint8_t a, uint32_t b) {
    const uint32_t from = uint32_t(static_cast<uint8_t*>(_ReturnAddress()) - g_base); uint8_t *wm = nullptr, *const mine = g_fpMagWeapon.load(), *const sam = RpGetSam();
    alignas(16) uint8_t to[0x40]; alignas(16) float w[4]; alignas(16) uint8_t d[0x80] = {};
    const bool gun = mine && FpRead(&wm, rec + 0x308, 8) && wm == mine + 0x20;  // the launcher in his hand comes the same way
    if (!gun && sam && g_fpOn && FpRead(to, at, 0x3c) && FpRead(w, v, 16)) {  // FP84: a grenade from the bare hand, swung by the player: from his hand, as fast as his hand was
        double g[3], me[3]; memcpy(g, to, 24); double q = 99; if (FpRead(me, sam + 0xc8, 24)) { q = 0; for (int k = 0; k < 3; ++k) q += (g[k] - me[k]) * (g[k] - me[k]); }
        AcquireSRWLockShared(&g_fpFlingLock); const auto f = g_fpFling; ReleaseSRWLockShared(&g_fpFlingLock);
        const double ago = XrFlung(); const bool hand = g_fpToss && q < 2.5 * 2.5 && ago < 2.5 && Now() - f.t < 2.6 && f.top > 1.0f; static int says = 0;
        if (q < 9 && says++ < 100) Log("FPB something thrown from %x (its weapon %p, in the hand %p), %.2f m from Sam: speed %.2f %.2f %.2f %.2f, time %.2f, %u %u; swung %.2f s ago, hand %.1f m/s (%.2f %.2f %.2f)%s", from, wm, mine, std::sqrt(q), w[0], w[1], w[2], w[3], time, a, b, ago, f.top, f.v[0], f.v[1], f.v[2], hand ? ": by the hand" : "");
        if (hand) { for (int k = 0; k < 3; ++k) w[k] = f.v[k] * 2; memcpy(to, f.p, 24);  /* twice the hand: the game throws at 30 m/s, an arm in a room at 6 to 10 */ return o_fpLaunch(rec, to, w, time, a, b); }
    }
    if ((from != 0x29177fc && from != 0x29192a1) || !mine || !sam || !FpRead(&wm, rec + 0x308, 8) || wm != mine + 0x20 || !FpRead(to, at, 0x3c) || !FpRead(w, v, 16)) return o_fpLaunch(rec, at, v, time, a, b);
    double p[3]; memcpy(p, to, 24); float s[3], was[3], now[3], e[3]; for (int k = 0; k < 3; ++k) s[k] = float(p[k]);
    uint8_t* const who = sam + 0x20; memcpy(d + 0x20, &who, 8); memcpy(d + 0x60, s, 12); memcpy(d + 0x70, w, 12); memcpy(was, w, 12);
    FpBulletAim(d, from); memcpy(now, d + 0x70, 12); float s2[3]; memcpy(s2, d + 0x60, 12);
    if (memcmp(was, now, 12)) {
        memcpy(w, now, 12); for (int k = 0; k < 3; ++k) p[k] += double(s2[k]) - s[k];
        memcpy(to, p, 24);
        if (fparm::Norm(was) && fparm::Norm(now)) {
            const float c = std::clamp(fparm::Dot(was, now), -1.0f, 1.0f); fparm::Cross(was, now, e);
            if (fparm::Norm(e)) { float r[9], x[9]; memcpy(x, to + 24, 36); fparm::About(e, std::acos(c), r); for (int k = 0; k < 3; ++k) fparm::Turn(x + k * 3, r, x + k * 3); memcpy(to + 24, x, 36); }
        }
    }
    return o_fpLaunch(rec, to, w, time, a, b);
}
// FP85: every weapon's step once a frame, exe+0x2916de0(weapon, dt): it launches as many as its data [weapon+0x338]+0x45c says. For a grenade Sam's movement counts it up
// 0.6 s after the swing. Swung by the player it is counted here, at the moment his hand is fastest, and Sam's own one for it is left out.
typedef void*(__fastcall* FnFpWeaponStep)(uint8_t* weapon, float dt); static FnFpWeaponStep o_fpWeaponStep = nullptr;
static void* __fastcall H_FpWeaponStep(uint8_t* weapon, float dt) {
    static std::atomic<uint8_t*> mine_{nullptr}; static double sent = -9; static int says = 0; static bool owed = false;  // owed: Sam's own launch for it is still to come (0.6 s after the swing, with the trigger 1.3 s)
    uint8_t *data = nullptr, *owner = nullptr, *const sam = RpGetSam(); int n = 0; const double ago = XrFlung();
    if (!g_fpOn || !g_fpToss || !sam || ago > 2.5 || !FpRead(&data, weapon + 0x338, 8) || !data || data == g_fpMagWeapon.load() || !FpRead(&owner, data + 0x300, 8) || (owner != sam && owner != sam + 0x20) || !FpRead(&n, data + 0x45c, 4)) return o_fpWeaponStep(weapon, dt);
    uint8_t st[8] = {}, kind = 0; FpRead(st, data + 0x450, 8); FpRead(&kind, data + 0x12, 1);
    if (says < 300) { static uint8_t* was = nullptr; static int nWas = -1; static uint8_t sWas = 0; if (was != data || n != nWas || st[4] != sWas) { was = data; nWas = n; sWas = st[4]; ++says; Log("FPB thrown weapon %p, kind %02x: %.3f s after the swing began, counter %d, state %u %u, flags %02x%02x%02x%02x", data, kind, ago, n, st[4], st[5], st[3], st[2], st[1], st[0]); } }
    AcquireSRWLockShared(&g_fpFlingLock); const auto f = g_fpFling; ReleaseSRWLockShared(&g_fpFlingLock); const double now = Now();
    if (mine_.load() == data && owed && now - sent < 2.5) {
        if (n > 0 && now - sent > 0.1) { owed = false; const int none = 0; SIZE_T done = 0; WriteProcessMemory(GetCurrentProcess(), data + 0x45c, &none, 4, &done); if (says < 300) { ++says; Log("FPB grenade: Sam's own launch left out, %.2f s after the hand's", now - sent); } }
    } else if (n == 0 && st[4] == 1 && st[5] == 1 && f.top > 1.0f && now - ago > sent && f.t > now - ago - 0.3 && (now - f.t > 0.04 || ago > 0.25)) {
        const int one = 1; SIZE_T done = 0; if (WriteProcessMemory(GetCurrentProcess(), data + 0x45c, &one, 4, &done)) { mine_ = data; sent = now; owed = true; if (says < 300) { ++says; Log("FPB grenade: leaves the hand %.3f s after the swing began, hand %.1f m/s", ago, f.top); } }
    }
    return o_fpWeaponStep(weapon, dt);
}
static void __fastcall H_FpShot(uint8_t* gun) { uint8_t* const was = t_fpShot; t_fpShot = gun; o_fpShot(gun); t_fpShot = was; }
static void FpShotInstall() {
    static const uint8_t add[16] = {0x40, 0x53, 0x55, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0x74, 0x24, 0x50, 0x48, 0x8d, 0x99, 0x18}, shot[8] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x10, 0x48};
    g_fpShotOn = IniInt(L"FirstPerson", L"ShotsFromBarrel", 1) ? 1 : 0;
    uint8_t is[16]; if (!FpRead(is, g_base + 0x2916860, 16)) return;
    const uint8_t* a = add + (is[0] == 0x40 ? 0 : 1); if (memcmp(is, a, 12) || memcmp(g_base + 0x2984220, shot, sizeof shot)) { Log("FPB shots: the game's code is different, off"); return; }
    MH_STATUS s = MH_CreateHook(g_base + 0x2916860, reinterpret_cast<void*>(&H_FpBullet), reinterpret_cast<void**>(&o_fpBullet)); if (s == MH_OK) s = MH_EnableHook(g_base + 0x2916860);
    MH_STATUS t = MH_CreateHook(g_base + 0x2984220, reinterpret_cast<void*>(&H_FpShot), reinterpret_cast<void**>(&o_fpShot)); if (t == MH_OK) t = MH_EnableHook(g_base + 0x2984220);
    static const uint8_t pel[14] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x57, 0x48, 0x8d, 0xac, 0x24, 0x90, 0xfe, 0xff}; MH_STATUS v = MH_UNKNOWN;
    if (!memcmp(g_base + 0x294c9a0, pel, sizeof pel)) { v = MH_CreateHook(g_base + 0x294c9a0, reinterpret_cast<void*>(&H_FpPellets), reinterpret_cast<void**>(&o_fpPellets)); if (v == MH_OK) v = MH_EnableHook(g_base + 0x294c9a0); }
    void* const fly[5] = {reinterpret_cast<void*>(&H_FpFlying<0>), reinterpret_cast<void*>(&H_FpFlying<1>), reinterpret_cast<void*>(&H_FpFlying<2>), reinterpret_cast<void*>(&H_FpFlying<3>), reinterpret_cast<void*>(&H_FpFlying<4>)}; int ok = 0;
    for (int i = 0; i < 5; ++i) if (uint8_t* const at = g_base + kFpFly[i].rva; !memcmp(at, kFpFly[i].code, 12) && MH_CreateHook(at, fly[i], reinterpret_cast<void**>(&o_fpFlying[i])) == MH_OK && MH_EnableHook(at) == MH_OK) ++ok;
    {   static const uint8_t stp[15] = {0x41, 0x56, 0xb8, 0xb0, 0x06, 0x01, 0x00, 0xe8, 0x34, 0xc5, 0x1e, 0x01, 0x48, 0x2b, 0xe0}; MH_STATUS q = MH_UNKNOWN;
        if (!memcmp(g_base + 0x2916de0, stp, sizeof stp)) { q = MH_CreateHook(g_base + 0x2916de0, reinterpret_cast<void*>(&H_FpWeaponStep), reinterpret_cast<void**>(&o_fpWeaponStep)); if (q == MH_OK) q = MH_EnableHook(g_base + 0x2916de0); }
        Log("FPB grenades by hand: hook %s", MH_StatusToString(q)); }
    static const uint8_t lau[14] = {0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x57, 0x49, 0x8d, 0xab, 0xb8, 0xfe, 0xff, 0xff, 0x48}; MH_STATUS w = MH_UNKNOWN;
    if (!memcmp(g_base + 0x291a750, lau, sizeof lau)) { w = MH_CreateHook(g_base + 0x291a750, reinterpret_cast<void*>(&H_FpLaunch), reinterpret_cast<void**>(&o_fpLaunch)); if (w == MH_OK) w = MH_EnableHook(g_base + 0x291a750); }
    Log("FPB shots from the barrel: hooks %s %s %s, %d of 5 for things that fly, launcher %s", MH_StatusToString(s), MH_StatusToString(t), MH_StatusToString(v), ok, MH_StatusToString(w));
}
static void FpGunBlend(uint8_t* mr);
static void FpMagInstall() {
    FpShotInstall();
    static const uint8_t may[16] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x0f};
    if (memcmp(g_base + 0x27915e0, may, sizeof may)) Log("FPB reload by itself: the game's code is different, off");
    else { MH_STATUS s = MH_CreateHook(g_base + 0x27915e0, reinterpret_cast<void*>(&H_FpMayReload), reinterpret_cast<void**>(&o_fpMayReload)); if (s == MH_OK) s = MH_EnableHook(g_base + 0x27915e0); Log("FPB reload by itself: hook %s", MH_StatusToString(s)); }
    AddVectoredExceptionHandler(0, FpFault);
    for (const auto& c : kFpMag) if (memcmp(g_base + c.rva, c.code, sizeof c.code)) { Log("FPB magazines by hand: the game's code is different at %x, off", c.rva); return; }
    g_fpMagTune[3] = float(std::clamp(IniInt(L"FirstPerson", L"MagTest", 0), 0, 60000));
    g_fpMagOk = true; g_fpAfterBlend = FpGunBlend; Log("FPB magazines by hand: the game's functions found (%p)", const_cast<float*>(g_fpMagTune));
}
static void FpSightModel(uint8_t* mr, const FpPlace& at); static void FpCockModel(uint8_t* mr, const FpPlace& at); static void FpStrandModel(uint8_t* mr, const FpPlace& at); static void FpGunBlend(uint8_t* mr);
// The gun's part with the drum was placed: where the drum sits, and where the hand has it.
static void FpDrumModel(uint8_t* mr, const FpPlace& at, const std::vector<int>& bones) {
    using namespace fparm;
    uint8_t* const gun = g_fpMagWeapon.load(), *e = FpMagEntity(mr), *up = nullptr; if (!gun || !e || (e != gun && (!FpRead(&up, e + 0x70, 8) || up != gun))) return;
    uint8_t* mats = nullptr; int flip = 0; size_t n = 0; float m[16], ax[9], o[3];
    AcquireSRWLockExclusive(&g_fpDrumLock);
    bool ok = FpDrumMats(mr, &mats, &flip, &n) && size_t(bones[0]) < n;
    if (ok) { if (g_fpDrum.mr == mr) FpDrumOwn(mats, flip, n); else { g_fpDrum.mr = mr; g_fpDrum.bones = bones; g_fpDrumKept[0].mats = g_fpDrumKept[1].mats = nullptr; } g_fpDrum.state = g_fpOn ? g_fpDrumState.load() : 0; ok = FpRead(m, mats + bones[0] * 64, 64) && Axes(m, m + 4, ax); }
    ReleaseSRWLockExclusive(&g_fpDrumLock);
    if (!ok) return;
    { static uint8_t* was = nullptr; static double seen = 0; const double t = Now(); if (mr != was || t - seen > 0.5) FpMeshDrum(mr, 1, bones[0]); was = mr; seen = t; }  // 1: ..._001_Hips
    FpMagAt w; Turn(m + 12, at.a, o); for (int k = 0; k < 3; ++k) w.p[k] = at.p[k] + o[k];
    Mul(ax, at.a, w.a); memcpy(w.gun, at.a, 36); w.s = 0; w.c = 1; w.drum = gun; w.t = Now(); for (int k = 0; k < 3; ++k) w.mid[k] = g_fpMagTune[8 + k] + ax[k * 3] * (kFpDrumMid[0] - m[12]) + ax[k * 3 + 1] * (kFpDrumMid[1] - m[13]) + ax[k * 3 + 2] * (kFpDrumMid[2] - m[14]);
    FpJointNow j[4]; const int id[4] = {38, 42, 45, 52};
    AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMagWell = w; for (int i = 0; i < 4; ++i) j[i] = g_fpJoints[id[i]]; ReleaseSRWLockExclusive(&g_fpHeadLock);
    FpPlace to{};
    const int ds = g_fpDrumState.load(); static FpPlace fallAt{}; static double fallT = 0; static int dsWas = 0; bool draw = false; memcpy(to.p, w.p, 24); memcpy(to.a, w.a, 36);
    if (ds == 4 && dsWas != 4) { AcquireSRWLockShared(&g_fpHeadLock); memcpy(fallAt.p, g_fpMagHand.p, 24); memcpy(fallAt.a, g_fpMagHand.a, 36); ReleaseSRWLockShared(&g_fpHeadLock); fallT = w.t; }
    dsWas = ds;
    if (ds == 2) draw = FpMagHold(w, j, to); else if (ds == 3) { FpMagTaken(w, j, to); draw = true; } else if (ds == 4) { const double f = w.t - fallT; to = fallAt; to.p[2] -= 4.9 * f * f; draw = true; }
    if (draw) {
        FpMagAt h = w; memcpy(h.p, to.p, 24); memcpy(h.a, to.a, 36); if (ds != 4) { AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMagHand = h; ReleaseSRWLockExclusive(&g_fpHeadLock); }
        float back[9], d[3]; for (int r = 0; r < 3; ++r) { d[r] = float(to.p[r] - at.p[r]); for (int c = 0; c < 3; ++c) back[r * 3 + c] = at.a[c * 3 + r]; }
        AcquireSRWLockExclusive(&g_fpDrumLock); Turn(d, back, g_fpDrum.p); Mul(to.a, back, g_fpDrum.a); g_fpDrum.t = w.t; ReleaseSRWLockExclusive(&g_fpDrumLock);
    }
    FpDrumPut(mr);
}
// A model that was placed in the hands: the gun's part with the magazine's bone, or the fresh magazine.
static void FpMagModel(uint8_t* mr, const FpPlace& at) {
    if (!g_fpMagOk) return;
    FpSightModel(mr, at); FpCockModel(mr, at); FpStrandModel(mr, at);
    if (uint8_t* const e = FpMagEntity(mr); e && (e == g_fpMagNew.load() || e == g_fpMagOld.load())) {
        const bool out_ = e != g_fpMagNew.load(); FpMagAt m{}; memcpy(m.p, at.p, 24); memcpy(m.a, at.a, 36); m.t = Now();
        AcquireSRWLockExclusive(&g_fpHeadLock); (out_ ? g_fpMagOut : g_fpMagHand) = m; ReleaseSRWLockExclusive(&g_fpHeadLock); return;
    }
    static struct { uint8_t* skel = nullptr; uint64_t mark = 0; int bone = -1; bool drum = false; std::vector<int> all; } known[64]; static SRWLOCK lock = SRWLOCK_INIT; static int next = 0;
    uint8_t* vt = nullptr, *skel = nullptr;
    if (!FpRead(&vt, mr, 8) || !vt || vt != g_fpSmrType.load() || !(skel = FpSkelOf(mr))) return;
    const uint64_t mark = FpSkelMark(skel); int bone = -2; bool drum = false; std::vector<int> all;
    AcquireSRWLockExclusive(&lock);
    for (const auto& k : known) if (k.skel == skel && k.mark == mark) { bone = k.bone; drum = k.drum; all = k.all; }
    if (bone == -2) {
        bone = -1; std::string l; AcquireSRWLockExclusive(&g_fpMeshLock); const auto names = FpSetOf(skel)->name; ReleaseSRWLockExclusive(&g_fpMeshLock);
        for (size_t i = 0; i < names.size(); ++i) { l += " " + names[i]; const std::string& t = names[i]; if (bone < 0 && t.size() > 4 && (t.find("_Mag") != std::string::npos)) bone = int(i); }
        if (bone < 0) for (size_t i = 0; i < names.size() && bone < 0; ++i) if (names[i].find("_Box") != std::string::npos) { bone = int(i); drum = true; }
        if (drum) {  // and what hangs on it
            std::vector<uint8_t> j(names.size() * 0x10); uint8_t* js = nullptr; std::vector<char> in(names.size(), 0); all.push_back(bone); in[bone] = 1;
            if (FpRead(&js, skel + 0x28, 8) && FpRead(j.data(), js, j.size())) for (size_t i = bone + 1; i < names.size(); ++i) { const int p = *reinterpret_cast<int16_t*>(j.data() + i * 0x10 + 8); if (p >= 0 && p < int(i) && in[p]) { in[i] = 1; all.push_back(int(i)); } }
        }
        known[next] = {skel, mark, bone, drum, all}; next = (next + 1) & 63;
        static int says = 0; if (says++ < 60) Log("FPB gun part %p: magazine bone %d of%s", mr, bone, l.substr(0, 900).c_str());
    }
    ReleaseSRWLockExclusive(&lock);
    if (bone < 0) {  // the handgun: no bone for it, the magazine is made in the gun's own space, the game hangs it on the gun as it is (read in its follow record, 12-30)
        uint8_t* const gun = g_fpMagGun.load(); if (!gun || FpMagEntity(mr) != gun) return;
        FpMagAt w; memcpy(w.p, at.p, 24); memcpy(w.a, at.a, 36); memcpy(w.gun, at.a, 36); w.t = Now(); w.mid[0] = w.mid[1] = w.mid[2] = w.s = 0; w.c = 1; w.grip = true;
        uint8_t *e = g_fpMagLoose.load(), *m = nullptr, *b = nullptr; float x[8];  // its box: entity +0xb8 model, +0x98: least, most
        if (e && FpRead(&m, e + 0xb8, 8) && m && FpRead(&b, m + 0x98, 8) && b && FpRead(x, b, 32)) {
            const float dx = x[4] - x[0], dy = x[5] - x[1], dz = x[6] - x[2];
            if (dx > 0.01f && dx < 0.1f && dy > dx && dy < 0.2f && dz > dy && dz < 0.4f) {
                for (int k = 0; k < 3; ++k) w.mid[k] = (x[k] + x[4 + k]) / 2;
                const float r = (dy - dx * 1.1f) / dz, l = std::sqrt(1 + r * r); if (r > 0) { w.s = r / l; w.c = 1 / l; }
            }
        }
        AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMagWell = w; ReleaseSRWLockExclusive(&g_fpHeadLock); return;
    }
    if (drum) { FpDrumModel(mr, at, all); return; }
    int flip = 0; uint8_t* rec[10] = {}; float m[16], ax[9], o[3];
    if (!FpRead(&flip, mr + 0x260, 4) || !FpRead(rec, mr + 0x180 + (flip & 1) * 0x70, sizeof rec) || !rec[8] || size_t(rec[9] - rec[8]) < size_t(bone + 1) * 64 || !FpRead(m, rec[8] + bone * 64, 64) || !fparm::Axes(m, m + 4, ax)) return;
    FpMagAt w; fparm::Turn(m + 12, at.a, o); for (int k = 0; k < 3; ++k) w.p[k] = at.p[k] + o[k];
    fparm::Mul(ax, at.a, w.a); memcpy(w.gun, at.a, 36); w.mid[0] = w.mid[1] = w.mid[2] = w.s = 0; w.c = 1;
    for (int k = 0; k < 3; ++k) w.p[k] += w.a[k] * g_fpMagTune[0] + w.a[3 + k] * g_fpMagTune[1] + w.a[6 + k] * g_fpMagTune[2]; w.t = Now();
    AcquireSRWLockExclusive(&g_fpHeadLock); g_fpMagWell = w; ReleaseSRWLockExclusive(&g_fpHeadLock);
}
// The left palm from the middle of the magazine in the gun: how far out along the well; near_: it could take it.
static bool FpMagReach(const FpMagAt& w, float* out, bool* near_) {
    const FpHandsWant h = FpHandsSam(); *near_ = false;
    if (!h.on[0] || Now() - h.t > 0.25 || Now() - w.t > 0.3) return false;
    float m[3], d[3], q = 0; fparm::Turn(w.mid, w.a, m); *out = 0; float ahead = 0;
    for (int k = 0; k < 3; ++k) { d[k] = float(h.palm[0][k] - w.p[k]) - m[k]; *out -= d[k] * (w.drum ? w.gun[6 + k] : w.s * w.a[3 + k] + w.c * w.a[6 + k]); ahead += d[k] * w.gun[3 + k]; q += d[k] * d[k]; }
    const float side = std::sqrt(std::max(q - *out * *out, 0.0f));
    *near_ = w.grip ? *out > 0.05f && *out < 0.17f && side < 0.07f : *out > -0.03f && *out < 0.17f && side < 0.11f && ahead < 0.09f;  // the handgun's is in the grip, where the left hand also only holds
    static double told = 0; static int says = 0; if (q < 0.35f * 0.35f && Now() - told > 0.5 && says < 150) { told = Now(); ++says; Log("FPB magazine: left palm %.1f cm out along the well, %.1f ahead, %.1f beside it%s", *out * 100, ahead * 100, side * 100, *near_ ? ", can take it" : ""); }
    return true;
}
// One step of taking it out. 0: goes on, 1: let go of, it falls, 2: it is back in.
static int FpMagTug(const FpMagAt& w, bool start, bool held, int rounds, float gap) {
    static float from = 0; static double at = 0; static bool away = false; float out = 0; bool near_ = false; const double now = Now(); bool know = FpMagReach(w, &out, &near_);
    static double lastAt = 0, stoodAt = 0; if (now - lastAt > 0.2 && !start) stoodAt = now; lastAt = now; if (now - stoodAt < 0.15) { know = false; if (!start) return 0; }  // after a standstill the gun and the hand are not of the same moment
    if (start) { from = out; at = now; away = false; g_fpMagSlide = 0; g_fpMagFree = 0; return 0; }
    if (know && g_fpMagFree.load() == 0) { const float s = std::clamp(out - from - 0.012f, 0.0f, 0.075f); g_fpMagSlide = s; if (s > 0.065f) { g_fpMagFree = now; g_fpTapAt[0] = now; } }
    away = away || (g_fpMagFree.load() > 0 && (gap > 0.16f || (know && out > from + 0.12f)));
    if (away && (gap < 0.10f || (know && near_ && out < from + 0.015f))) return 2;  // about as near as a fresh one has to come
    if (held) return 0;
    if (g_fpMagFree.load() > 0 || g_fpMagSlide.load() > 0.008f) return 1;
    return rounds == 0 && now - at < 0.4 ? 1 : 2;  // a tap on an empty one lets it go
}
// FP62: cocking. After a magazine went into an empty gun the left hand pulls the charging handle (or the slide) back once. It is the gun's own bone: moved back along the barrel.
struct FpCock { uint8_t* mr = nullptr; std::vector<int> bones; }; static FpCock g_fpCock; static std::atomic<float> g_fpCockSlide{0};  // under g_fpDrumLock
static struct { uint8_t* mats = nullptr; std::vector<float> own, put; } g_fpCockKept[2];
static struct { double p[3]; float ahead[3]; double t; float a[9]; } g_fpCockAt{};  // the handle at rest, world; under g_fpHeadLock
static std::atomic<bool> g_fpCockNeed{false}; static constexpr float kFpCockWay = 0.05f;
static void FpCockOwn(uint8_t* mats, int flip, size_t n) {  // the gun's own matrices back
    auto& k = g_fpCockKept[flip & 1]; const auto& b = g_fpCock.bones; if (k.mats != mats || k.put.size() != b.size() * 16) { k.mats = nullptr; return; }
    float* m = reinterpret_cast<float*>(mats); bool same = true; for (size_t i = 0; i < b.size(); ++i) same = same && size_t(b[i]) < n && !memcmp(m + b[i] * 16, &k.put[i * 16], 64);
    if (same) for (size_t i = 0; i < b.size(); ++i) memcpy(m + b[i] * 16, &k.own[i * 16], 64);
    k.mats = nullptr;
}
static void FpCockPut(uint8_t* mr) {
    if (!mr || g_fpCock.mr != mr) return;
    AcquireSRWLockExclusive(&g_fpDrumLock); uint8_t* mats = nullptr; int flip = 0; size_t n = 0; const float s = g_fpCockSlide.load();
    if (g_fpCock.mr == mr && FpDrumMats(mr, &mats, &flip, &n)) {
        FpCockOwn(mats, flip, n); const auto& b = g_fpCock.bones; bool ok = s > 0.0005f && !b.empty(); for (int x : b) ok = ok && size_t(x) < n;
        if (ok) { auto& k = g_fpCockKept[flip & 1]; float* m = reinterpret_cast<float*>(mats); k.own.resize(b.size() * 16); k.put.resize(b.size() * 16);
            for (size_t i = 0; i < b.size(); ++i) { memcpy(&k.own[i * 16], m + b[i] * 16, 64); m[b[i] * 16 + 13] -= s; memcpy(&k.put[i * 16], m + b[i] * 16, 64); } k.mats = mats; }
    }
    ReleaseSRWLockExclusive(&g_fpDrumLock);
}
static std::atomic<int> g_fpRopeOff{0}; static void FpRopeBlend(uint8_t* mr); static void FpStrandPut(uint8_t* mr);
static void FpGunBlend(uint8_t* mr) { FpDrumPut(mr); FpCockPut(mr); FpStrandPut(mr); FpRopeBlend(mr); }
// FP62: the sight. The game paints a reticle on a plate in front of a dark wall. The plate is not drawn, the wall is taken out, and the mod draws a
// reticle that floats where the shots go, seen only through that window (fp_lines_xr.inc).
static void FpSightModel(uint8_t* mr, const FpPlace& at) {
    uint8_t* const gun = g_fpMagWeapon.load(), *e = FpMagEntity(mr), *up = nullptr, *rep = nullptr; if (!gun || !e || (e != gun && (!FpRead(&up, e + 0x70, 8) || up != gun))) return;
    static struct { uint8_t* mr = nullptr; double t = 0; FpHidden h; bool hid = false, open = false; } seen[24]; auto* s = &seen[0]; const double now = Now();
    for (auto& x : seen) { if (x.mr == mr) { s = &x; break; } if (x.t < s->t) s = &x; }
    if (s->mr != mr || now - s->t > 0.5) { s->mr = mr; s->h = FpHidden{}; s->hid = s->open = false; FpMeshSmall(mr); }
    s->t = now; if (!FpRead(&rep, mr + 0x28, 8) || !rep) return;
    if (!g_fpSightOn) { if (s->hid) { FpShowParts(mr, rep, s->h); s->hid = false; } return; }
    FpSight k; uint8_t* const plate = FpSightFind(mr, &k); if (!plate) return;
    {   // FP67: every gun's model has this screen, but the game draws it only on guns that have an optic (part +0x10c, 0 on the ones with iron sights): those stay as they are.
        static uint8_t* ours[64] = {}; static int next = 0; uint8_t b[2]; if (!FpRead(b, plate + 0x10c, 2)) return;  // +0x10c drawn, +0x10d shown; 0 there is the mod's own hiding
        bool mine = false; for (auto*& x : ours) if (x == plate) { if (b[1]) x = nullptr; else mine = true; }
        if (!s->hid && !mine) { if (!b[0] || !b[1]) return; ours[next++ % 64] = plate; }
    }
    if (!s->open) { s->open = true; FpSightWindow(mr, k); FpPicAsk(k.mesh); static int says = 0; if (says++ < 60) Log("FPB sight: weapon %02x has one, %.0f x %.0f mm", g_fpGunKind.load(), (k.hi[0] - k.lo[0]) * 1000, (k.hi[2] - k.lo[2]) * 1000); }
    s->hid = true; FpHideParts(mr, rep, s->h, [&](uint8_t* p) { return p == plate; });
    uint8_t* mats = nullptr; int flip = 0; size_t n = 0; float m[16]; if (!FpDrumMats(mr, &mats, &flip, &n) || k.bone >= n || !FpRead(m, mats + k.bone * 64, 64)) return;
    const float* const r = k.unrest; float yLo = 0, yHi = 0; int nLo = 0, nHi = 0; const float mid = (k.lo[2] + k.hi[2]) * 0.5f;
    for (uint32_t i = 0; i < k.n; ++i) if (k.p[i][2] < mid) { yLo += k.p[i][1]; ++nLo; } else { yHi += k.p[i][1]; ++nHi; }
    if (!nLo || !nHi) return; yLo /= nLo; yHi /= nHi;
    const auto put = [&](float x, float y, float z, double* o) {  // at rest -> as the bone stands -> the world
        const float v[3] = {x, y, z}; float a[3], b[3], c[3]; for (int q = 0; q < 3; ++q) a[q] = v[0] * r[q] + v[1] * r[4 + q] + v[2] * r[8 + q] + r[12 + q];
        for (int q = 0; q < 3; ++q) b[q] = a[0] * m[q] + a[1] * m[4 + q] + a[2] * m[8 + q] + m[12 + q];
        fparm::Turn(b, at.a, c); for (int q = 0; q < 3; ++q) o[q] = at.p[q] + c[q];
    };
    FpSightRec g; double right[3], top[3]; const float cx = (k.lo[0] + k.hi[0]) * 0.5f, cy = (yLo + yHi) * 0.5f;
    put(cx, cy, mid, g.c); put(k.hi[0], cy, mid, right); put(cx, yHi, k.hi[2], top);
    for (int q = 0; q < 3; ++q) { g.u[q] = float(right[q] - g.c[q]); g.v[q] = float(top[q] - g.c[q]); g.ahead[q] = at.a[3 + q]; }
    AcquireSRWLockShared(&g_fpHeadLock); const auto rig = g_fpRig; ReleaseSRWLockShared(&g_fpHeadLock);
    const double* const from = now - rig.at < 0.1 ? rig.p : at.p; for (int q = 0; q < 3; ++q) g.to[q] = from[q] + (now - rig.at < 0.1 ? rig.a[3 + q] : at.a[3 + q]) * 15.0;  // where the game's own dot is too
    if (FpMirror mi; FpMirrorNow(&mi)) { FpMirP(mi, g.c); FpMirP(mi, g.to); FpMirV(mi.n, g.u); FpMirV(mi.n, g.v); FpMirV(mi.n, g.ahead); for (float& q : g.u) q = -q; }  // the window where it is seen, its picture not backwards
    g.red = g_fpSightOn == 2; g.at = GetTickCount64(); g_fpLineAt = g.at; AcquireSRWLockExclusive(&g_fpLineLock); g_fpSightRec = g; ReleaseSRWLockExclusive(&g_fpLineLock);
}
static void FpCockModel(uint8_t* mr, const FpPlace& at) {
    uint8_t* const gun = g_fpMagWeapon.load(), *e = FpMagEntity(mr), *up = nullptr, *skel = nullptr, *vt = nullptr;
    if (!g_fpCockOn || !gun || !e || (e != gun && (!FpRead(&up, e + 0x70, 8) || up != gun)) || !FpRead(&vt, mr, 8) || !vt || vt != g_fpSmrType.load() || !(skel = FpSkelOf(mr))) return;
    static struct { uint8_t* skel = nullptr; uint64_t mark = 0; std::vector<int> bones; } known[32]; static int next = 0; const uint64_t mark = FpSkelMark(skel); std::vector<int> bones; bool have = false;
    AcquireSRWLockExclusive(&g_fpDrumLock); for (const auto& k : known) if (k.skel == skel && k.mark == mark) { bones = k.bones; have = true; } ReleaseSRWLockExclusive(&g_fpDrumLock);
    if (!have) {
        AcquireSRWLockExclusive(&g_fpMeshLock); const auto names = FpSetOf(skel)->name; ReleaseSRWLockExclusive(&g_fpMeshLock); std::string l;
        for (const char* w : {"_ChargingHandle", "_HandleL", "_HandleR", "_Slide", "_Bolt"}) for (size_t i = 0; i < names.size(); ++i) if (names[i].find(w) != std::string::npos) { bones.push_back(int(i)); l += " " + names[i]; }  // the first is what the hand takes
        AcquireSRWLockExclusive(&g_fpDrumLock); known[next].skel = skel; known[next].mark = mark; known[next].bones = bones; next = (next + 1) & 31; ReleaseSRWLockExclusive(&g_fpDrumLock);
        static int says = 0; if (!bones.empty() && says++ < 40) Log("FPB cocking: weapon %02x, moves%s", g_fpGunKind.load(), l.c_str());
    }
    if (bones.empty()) return;
    uint8_t* mats = nullptr; int flip = 0; size_t n = 0; float m[16], o[3];
    AcquireSRWLockExclusive(&g_fpDrumLock); bool ok = FpDrumMats(mr, &mats, &flip, &n) && size_t(bones[0]) < n;
    if (ok) { if (g_fpCock.mr == mr) FpCockOwn(mats, flip, n); else { g_fpCock.mr = mr; g_fpCock.bones = bones; g_fpCockKept[0].mats = g_fpCockKept[1].mats = nullptr; } ok = FpRead(m, mats + bones[0] * 64, 64); }
    ReleaseSRWLockExclusive(&g_fpDrumLock); if (!ok) return;
    fparm::Turn(m + 12, at.a, o); AcquireSRWLockExclusive(&g_fpHeadLock); for (int k = 0; k < 3; ++k) { g_fpCockAt.p[k] = at.p[k] + o[k]; g_fpCockAt.ahead[k] = at.a[3 + k]; } memcpy(g_fpCockAt.a, at.a, 36); g_fpCockAt.t = Now(); ReleaseSRWLockExclusive(&g_fpHeadLock);
    FpCockPut(mr);
}
static bool FpCockKnown() { AcquireSRWLockShared(&g_fpHeadLock); const double t = g_fpCockAt.t; ReleaseSRWLockShared(&g_fpHeadLock); return Now() - t < 0.3; }
// Right before a magazine is loaded.
static void FpCockSeat() { if (g_fpCockOn && g_fpRounds.load() == 0 && FpCockKnown()) { g_fpCockNeed = true; static int says = 0; if (says++ < 100) Log("FPB cocking: the gun was empty, its handle has to be pulled"); } }
static void FpCockTick(uint8_t* rec) {
    static uint8_t* was = nullptr; static double gone = 0, back = 0; static bool held = false, full = false; static float from = 0, let = 0; static int says = 0; const double now = Now();
    if (!g_fpCockOn) g_fpCockNeed = false;
    static double lastAt = 0; if (rec || now - lastAt > 0.2) gone = now; lastAt = now;
    if ((rec && rec != was) || now - gone > 0.6) { was = rec; g_fpCockNeed = false; g_fpCockSlide = 0; held = false; }
    AcquireSRWLockShared(&g_fpHeadLock); const auto c = g_fpCockAt; ReleaseSRWLockShared(&g_fpHeadLock); const FpHandsWant h = FpHandsSam();
    if (!rec || now - c.t > 0.3 || !h.on[0] || now - h.t > 0.25) { XrSetCock(false); return; }
    float q = 0, out = 0; for (int k = 0; k < 3; ++k) { const float d = float(h.palm[0][k] - c.p[k]); q += d * d; out -= d * c.ahead[k]; } q = std::sqrt(q);
    if (g_fpMagTune[14] > 0) { g_fpCockSlide = g_fpMagTune[14]; let = 0; back = now; return; }  // lab: the handle held there
    const bool take = XrCockHeld(); XrSetCock(!held && q < (g_fpCockNeed.load() ? 0.14f : 0.08f));
    { static double told = 0; if (g_fpCockNeed.load() && !held && now - told > 1 && says < 200) { told = now; ++says; float v[3]; for (int r = 0; r < 3; ++r) { v[r] = 0; for (int k = 0; k < 3; ++k) v[r] += float(h.palm[0][k] - c.p[k]) * c.a[r * 3 + k]; } Log("FPB cocking: the left hand is %.0f cm from the handle (%.0f right, %.0f ahead, %.0f up)", q * 100, v[0] * 100, v[1] * 100, v[2] * 100); } }
    if (take && !held) { held = true; full = false; from = out; if (says++ < 200) Log("FPB cocking: the left hand on the handle, %.1f cm from it", q * 100); }
    if (held && take) {
        g_fpGrip = true; const float s = std::clamp(out - from, 0.0f, kFpCockWay); g_fpCockSlide = s;
        if (!full && s > kFpCockWay * 0.85f) { full = true; g_fpTapAt[0] = g_fpTapAt[1] = now; if (says++ < 200) Log("FPB cocking: all the way back%s", g_fpCockNeed.load() ? ", ready to fire" : ""); g_fpCockNeed = false; }
    } else if (held) { held = false; back = now; let = g_fpCockSlide.load(); if (let > 0.02f) g_fpTapAt[1] = now; }
    else if (g_fpCockSlide.load() > 0) g_fpCockSlide = std::max(let * (1.0f - float((now - back) / 0.05)), 0.0f);  // springs forward
}
// The same for a weapon with a drum. Returns what XrSetMag wants, -1: this is no such weapon.
static int FpDrumTick(uint8_t* hold, uint8_t* rec) {
    enum { In, Out, Hand, Pull, Fall }; static double fallAt = 0; static bool tugWas = false; const bool tug = XrMagPull(); static int inIt = -1; static int state = In, says = 0; static uint8_t* gun = nullptr; static double seenAt = 0, tookAt = 0; static bool was = false; const double now = Now();
    AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell, h = g_fpMagHand; ReleaseSRWLockShared(&g_fpHeadLock);
    const bool good = rec && w.drum && w.drum == g_fpMagWeapon.load() && now - w.t < 0.3, shut = XrMagHeld(); static double lastAt = 0; if (good || now - lastAt > 0.2) seenAt = now; lastAt = now;  // the whole game stood still: nothing was put away
    if (state != In && ((rec && rec != gun) || now - seenAt > 0.6)) { state = In; if (says++ < 200) Log("FPB drum: weapon away, back on it, nothing loaded"); }
    if (state == Fall && now - fallAt > 1.2) state = Out;
    if (good) { float out; bool near_; FpMagReach(w, &out, &near_); g_fpMagNear = near_ && state == In; }
    if (good && tug && !tugWas && state == In) { gun = rec; state = Pull; inIt = g_fpRounds.load(); FpMagTug(w, true, true, 0, 0); if (says++ < 200) Log("FPB drum: the left hand takes it out, %d rounds", inIt); }
    else if (good && state == Pull) {
        double q = 0; for (int k = 0; k < 3; ++k) { const double d = w.p[k] + w.mid[0] * w.a[k] + w.mid[1] * w.a[3 + k] + w.mid[2] * w.a[6 + k] - h.p[k] - h.mid[0] * h.a[k] - h.mid[1] * h.a[3 + k] - h.mid[2] * h.a[6 + k]; q += d * d; }
        if (const int r = FpMagTug(w, false, tug, inIt, now - h.t < 0.1 ? float(std::sqrt(q)) : 0.0f)) { state = r == 1 ? Fall : In; fallAt = now; if (says++ < 200) Log("FPB drum: %s", r == 1 ? "let go of, falls" : "back in"); }
    }
    tugWas = tug;
    if (good && shut && !was && state != Hand) { gun = rec; state = Hand; tookAt = now; if (says++ < 200) Log("FPB drum: in the left hand"); }
    else if (good && state == Hand) {
        double q = 0; for (int k = 0; k < 3; ++k) { const double d = w.p[k] + w.mid[0] * w.a[k] + w.mid[1] * w.a[3 + k] + w.mid[2] * w.a[6 + k] - h.p[k] - h.mid[0] * h.a[k] - h.mid[1] * h.a[3 + k] - h.mid[2] * h.a[6 + k]; q += d * d; } q = std::sqrt(q);
        static double told = 0; if (now - told > 0.5 && says++ < 200) { told = now; Log("FPB drum: %.1f cm from its place, hand seen %.0f ms ago", q * 100, (now - h.t) * 1000); }
        if (h.drum == w.drum && now - h.t < 0.3 && q < 0.11 && now - tookAt > 0.15) { FpCockSeat(); FpMagCall(kMagFill, hold); state = In; g_fpTapAt[0] = g_fpTapAt[1] = now; if (says++ < 200) Log("FPB drum: seated, %.1f cm", q * 100); }
        else if (!shut) { state = Out; if (says++ < 200) Log("FPB drum: let go of"); }
    }
    was = shut; g_fpDrumState = state; return good || state != In ? (state > Hand ? int(Out) : state) : -1;
}
// Game thread, once per frame. rec: the weapon in the hand, null: none.
static void FpMagTick(uint8_t* sam, uint8_t* hold, uint8_t* rec) {
    enum { In, Out, Hand, Pull }; static bool oldIn = false, tugWas = false; static int inIt = -1; const bool tug = XrMagPull(); g_fpMagNear = false;
    static int state = In, says = 0; static uint8_t *gun = nullptr, *list = nullptr, *fell = nullptr; static double dropAt = 0, tookAt = 0, seenAt = 0, fellAt = 0; static bool was = false; static FpMagAt from{};
    const double now = Now();
    if (dropAt > 0 && !sam) dropAt = 0;
    const auto parts = [&](uint8_t* w, uint8_t** l) { uint8_t f = 0, lock = 1; int n = 0; uint8_t* e[2] = {}; return w && FpRead(&f, w + 0x2e0, 1) && (f & 1) && FpRead(&lock, w + 0x452, 1) && !(lock & 1) && FpRead(&n, w + 0x2e8, 4) && n >= 2 && n < 8 && FpRead(l, w + 0x2f0, 8) && *l && FpRead(&e[0], *l + 8, 8) && FpRead(&e[1], *l + 0x18 + 8, 8) && e[0] && e[1] && FpRead(&e[0], e[0] + 0xb8, 8) && FpRead(&e[1], e[1] + 0xb8, 8) && e[0] && e[1]; };  // most weapons have the two, but no model for them
    uint8_t* l = nullptr; const bool good = g_fpMagOk && g_fpOn && sam && hold && parts(rec, &l);
    if (rec) seenAt = now;
    if (state != In && (rec ? rec != gun : now - seenAt > 0.6 || !sam)) {  // put away or changed: it goes as it was, nothing loaded
        uint8_t* q = nullptr; if (parts(gun, &q) && q == list) { FpMagCall(kMagBack, gun); FpMagCall(kMagAway, list + 0x18); if (state == Pull) FpMagCall(kMagAway, list); }
        if (says++ < 300) Log("FPB magazine: weapon away, everything back in it, nothing loaded");
        state = In; g_fpMagNew = g_fpMagOld = nullptr; dropAt = 0; oldIn = false;
    }
    if (fell) {  // it falls from where it was seen
        int s = 0; if (now - fellAt > 1.0 || !FpRead(&s, fell + 0x3c0, 4)) fell = nullptr;
        else if (s == 3) { FpMagPut(fell, from); if (says++ < 300) Log("FPB magazine: falls, %.0f ms after it was let go of", (now - fellAt) * 1000); fell = nullptr; }
    }
    { uint8_t* wm = nullptr; g_fpMagWeapon = g_fpMagOk && g_fpOn && sam && rec && FpRead(&wm, rec + 0x308, 8) && wm ? wm - 0x20 : nullptr; }
    const int box = g_fpMagOk ? FpDrumTick(hold, !good && state == In && sam && hold ? rec : nullptr) : -1;
    g_fpGrip = state == Hand || state == Pull || box == Hand || g_fpDrumState.load() == 3; g_fpArmsGame = g_fpMagTune[7] > 0;
    if (!good && state != In) return;  // the weapon was not drawn for a moment
    uint8_t* gm = nullptr; g_fpMagGun = good && FpRead(&gm, rec + 0x308, 8) && gm ? gm - 0x20 : nullptr;
    AcquireSRWLockShared(&g_fpHeadLock); const bool seen = now - g_fpMagWell.t < 0.3; ReleaseSRWLockShared(&g_fpHeadLock);
    if (good) { uint8_t* le = nullptr; FpRead(&le, l + 0x18 + 8, 8); g_fpMagLoose = le; FpMagOpen(le); }
    const bool can = good && (state != In || seen);  // where it goes is not known: the game's own reload, never a gun that cannot be loaded
    const int tells = can ? (state == Pull ? int(Out) : state) : box; g_fpMagNow = tells; g_fpMagHold = hold;
    const bool shut = XrMagHeld();
    if (can && state == In) { AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell; ReleaseSRWLockShared(&g_fpHeadLock); float out; bool near_; FpMagReach(w, &out, &near_); g_fpMagNear = near_; }
    XrSetMag(tells == 0 && g_fpCockNeed.load() ? 3 : tells, g_fpMagNear.load());
    if (!can) { was = shut; tugWas = tug; return; }
    uint8_t* const fresh = l + 0x18, *ent = nullptr; FpRead(&ent, fresh + 8, 8);
    if (dropAt > 0 && now >= dropAt) {  // the one from the gun: let go of a moment after it was shown there
        uint8_t* e = nullptr; FpRead(&e, l + 8, 8); AcquireSRWLockShared(&g_fpHeadLock); from = g_fpMagWell; ReleaseSRWLockShared(&g_fpHeadLock);
        FpMagCall(kMagDrop, l); dropAt = 0; g_fpMagOld = nullptr; fell = e; fellAt = now;
    }
    if (tug && !tugWas && state == In && dropAt == 0) {
        AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell; ReleaseSRWLockShared(&g_fpHeadLock);
        gun = rec; list = l; uint8_t* e = nullptr; FpRead(&e, l + 8, 8); inIt = g_fpRounds.load(); FpMagTug(w, true, true, 0, 0);
        FpMagCall(kMagHide, rec); FpMagShowAt(e, sam, "MTP_L_Hand_a"); g_fpMagOld = e; state = Pull; if (says++ < 300) Log("FPB magazine: the left hand takes it out, %d rounds", inIt);
    } else if (state == Pull) {
        AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell, h = g_fpMagOut; ReleaseSRWLockShared(&g_fpHeadLock);
        double q = 0; for (int k = 0; k < 3; ++k) q += (w.p[k] - h.p[k]) * (w.p[k] - h.p[k]);
        const int r = FpMagTug(w, false, tug, inIt, now - h.t < 0.1 ? float(std::sqrt(q)) : 0.0f); uint8_t* e = nullptr; FpRead(&e, l + 8, 8);
        if (r == 1) { from = now - h.t < 0.3 ? h : w; FpMagCall(kMagDrop, l); g_fpMagOld = nullptr; fell = e; fellAt = now; state = Out; }
        else if (r == 2) { FpMagCall(kMagBack, rec); FpMagCall(kMagAway, l); g_fpMagOld = nullptr; state = In; g_fpTapAt[0] = now; }
        if (r && says++ < 300) Log("FPB magazine: %s, slid %.1f cm, %s", r == 1 ? "let go of" : "back in", g_fpMagSlide.load() * 100, g_fpMagFree.load() > 0 ? "was in the hand" : "still in the well");
    }
    tugWas = tug;
    if (shut && !was && state != Hand && state != Pull) {
        gun = rec; list = l; oldIn = state == In;
        FpMagShowAt(ent, sam, "MTP_L_Hand_a"); g_fpMagNew = ent; state = Hand; tookAt = now;
        if (says++ < 300) Log("FPB magazine: the fresh one in the left hand (%p)", ent);
    } else if (state == Hand) {
        AcquireSRWLockShared(&g_fpHeadLock); const FpMagAt w = g_fpMagWell, h = g_fpMagHand; ReleaseSRWLockShared(&g_fpHeadLock);
        double q = 0; for (int k = 0; k < 3; ++k) q += (w.p[k] - h.p[k]) * (w.p[k] - h.p[k]); q = std::sqrt(q);
        const bool know = now - w.t < 0.3 && now - h.t < 0.3;
        static double told = 0; if (now - told > 0.5 && says++ < 300) { told = now; Log("FPB magazine: well %s %.0f ms, hand %s %.0f ms, %.1f cm apart (%.1f %.1f %.1f)", w.t ? "seen" : "NOT SEEN", (now - w.t) * 1000, h.t ? "seen" : "NOT SEEN", (now - h.t) * 1000, q * 100, (h.p[0] - w.p[0]) * 100, (h.p[1] - w.p[1]) * 100, (h.p[2] - w.p[2]) * 100); }
        if (know && oldIn && q < 0.12) {  // the old one is still in: pushed out by the new one, as before
            uint8_t* e = nullptr; FpRead(&e, l + 8, 8); g_fpMagSlide = 0; g_fpMagFree = 0; oldIn = false; tookAt = now;
            FpMagCall(kMagHide, rec); FpMagShowAt(e, sam, "MTP_L_Hand_a"); g_fpMagOld = e; dropAt = now + 0.05 + g_fpMagTune[3] / 1000.0;  // hung on Sam as the game does it, drawn at the gun by FpMagWhere. Hung on the gun it crashed: after the game's own reload the gun waits for it (user 12-30)
        }
        if (know && !oldIn && q < 0.08 && now - tookAt > 0.15) {
            FpCockSeat(); FpMagCall(kMagBack, rec); FpMagCall(kMagAway, fresh); FpMagCall(kMagFill, hold); state = In; g_fpMagNew = nullptr;
            g_fpTapAt[0] = g_fpTapAt[1] = now; if (says++ < 300) Log("FPB magazine: seated, %.1f cm", q * 100);
        } else if (!shut) {
            FpMagCall(kMagDrop, fresh); state = oldIn ? In : Out; oldIn = false; from = h; fell = ent; fellAt = now; g_fpMagNew = nullptr; if (says++ < 300) Log("FPB magazine: the fresh one was let go of");
        }
    }
    was = shut;
}// FP63: the climbing rope goes through the player's closed hands (fp_rope.h). Read live 12-30: DSRopeEntity (vtable exe+0x3de66f0), +0x330 its simulator, that one's
// +0x368 is Sam while he has it. Its model has the bones of the rope in the world, the first two are the anchor's.
#include "fp_rope.h"
// FP68: the strand (weapon 29) between the hands. Readied, the game draws it from Sam's right hand to where its own left hand is; here its free end goes to the player's left fist while
// that holds it. Its model hangs on the right hand's joint, bones ..._000_String to ..._010_String, ..._100_String and the loose ends ..._Cloth_PBD.
static struct { uint8_t* mr = nullptr; std::vector<int> line, tail; float right[3], left[3], down[3], w = 0; } g_fpStrand;  // under g_fpDrumLock
static struct { uint8_t* mats = nullptr; std::vector<float> own, put; } g_fpStrandKept[2];
static void FpStrandPut(uint8_t* mr) {
    if (!mr || g_fpStrand.mr != mr) return;
    AcquireSRWLockExclusive(&g_fpDrumLock); uint8_t* mats = nullptr; int flip = 0; size_t n = 0;
    if (g_fpStrand.mr == mr && FpDrumMats(mr, &mats, &flip, &n) && n) {
        auto& k = g_fpStrandKept[flip & 1]; float* const m = reinterpret_cast<float*>(mats); if (k.mats == mats && k.put.size() == n * 16 && !memcmp(m, k.put.data(), n * 64)) memcpy(m, k.own.data(), n * 64); k.mats = nullptr;
        auto& s = g_fpStrand; bool ok = s.w > 0; for (int b : s.line) ok = ok && size_t(b) < n; for (int b : s.tail) ok = ok && size_t(b) < n;
        if (ok) {
            k.own.assign(m, m + n * 16); const float e = s.w * s.w * (3 - 2 * s.w), l = fprope::Span(m, s.line, s.tail, s.right, s.left, s.down, e); if (l > 0) { k.put.assign(m, m + n * 16); k.mats = mats; }
            static double said = 0; static int says = 0; if (Now() - said > 1 && says++ < 100) { said = Now(); Log("FPB strand between the hands: %.0f cm long, hands %.0f cm apart%s", l * 100, fprope::Dist(s.right, s.left) * 100, l > 0 ? "" : ", wound up: left alone"); }
        }
    }
    ReleaseSRWLockExclusive(&g_fpDrumLock);
}
static void FpStrandModel(uint8_t* mr, const FpPlace& at) {
    if ((g_fpGunKind.load() & 255) != 0x29 && g_fpStrand.mr != mr) return;
    uint8_t *skel = nullptr, *vt = nullptr; if (!FpRead(&vt, mr, 8) || !vt || vt != g_fpSmrType.load() || !(skel = FpSkelOf(mr))) return;
    static struct { uint8_t* skel = nullptr; uint64_t mark = 0; std::vector<int> line, tail; } known[32]; static int next = 0; const uint64_t mark = FpSkelMark(skel); int have = -1;
    AcquireSRWLockExclusive(&g_fpDrumLock); for (int i = 0; i < 32; ++i) if (known[i].skel == skel && known[i].mark == mark) have = i; ReleaseSRWLockExclusive(&g_fpDrumLock);
    if (have < 0) {
        AcquireSRWLockExclusive(&g_fpMeshLock); const auto names = FpSetOf(skel)->name; ReleaseSRWLockExclusive(&g_fpMeshLock); std::vector<int> line, tail;
        for (size_t i = 0; i < names.size(); ++i) { if (names[i].find("_String") != std::string::npos) line.push_back(int(i)); else if (names[i].find("_Cloth_PBD") != std::string::npos) tail.push_back(int(i)); }
        if (line.size() < 8) line.clear();
        AcquireSRWLockExclusive(&g_fpDrumLock); have = next; next = (next + 1) & 31; known[have].skel = skel; known[have].mark = mark; known[have].line = line; known[have].tail = tail; ReleaseSRWLockExclusive(&g_fpDrumLock);
    }
    if (known[have].line.empty()) return;
    const FpHandsWant w = FpHandsSam(); const double now = Now(); static double last = 0; const float dt = float(std::clamp(now - last, 0.0, 0.1)); last = now;
    const bool holds = g_fpOn && g_fpArms && now - w.t < 0.25 && w.on[0] && w.on[1] && XrSteady() && (g_fpGunKind.load() & 255) == 0x29;
    AcquireSRWLockExclusive(&g_fpDrumLock); auto& s = g_fpStrand; if (s.mr != mr) { s.mr = mr; s.w = 0; g_fpStrandKept[0].mats = g_fpStrandKept[1].mats = nullptr; } s.line = known[have].line; s.tail = known[have].tail;
    s.w = std::clamp(s.w + (holds ? dt : -dt) * 8.0f, 0.0f, 1.0f);
    if (holds) for (int k = 0; k < 3; ++k) { s.left[k] = s.right[k] = 0; for (int c = 0; c < 3; ++c) { s.left[k] += float(w.palm[0][c] - at.p[c]) * at.a[k * 3 + c]; s.right[k] += float(w.palm[1][c] - at.p[c]) * at.a[k * 3 + c]; } s.down[k] = -at.a[k * 3 + 2]; }
    if (holds) { static bool told = false; uint8_t* mats = nullptr; int flip = 0; size_t n = 0; if (!told && s.w >= 1 && FpDrumMats(mr, &mats, &flip, &n)) { told = true; std::string l; char b[64]; for (const auto* v : {&s.line, &s.tail}) { for (int i : *v) if (size_t(i) < n) { const float* m = reinterpret_cast<float*>(mats) + i * 16; sprintf_s(b, " %d(%.2f %.2f %.2f)", i, m[12], m[13], m[14]); l += b; } l += " |"; } Log("FPB strand bones, line and loose ends:%s right %.2f %.2f %.2f left %.2f %.2f %.2f", l.c_str(), s.right[0], s.right[1], s.right[2], s.left[0], s.left[1], s.left[2]); } }
    ReleaseSRWLockExclusive(&g_fpDrumLock); FpStrandPut(mr);
}
static void FpRopeBlend(uint8_t* mr) {
    if (g_fpAction.load() != 9 && g_fpRopeOff.load() == 0) return;
    uint8_t *model = nullptr, *e = nullptr, *vt = nullptr, *sim = nullptr, *who = nullptr, *mats = nullptr; int flip = 0; size_t n = 0;
    if (!FpRead(&model, mr + 0x20, 8) || !model || !FpRead(&e, model + 0x48, 8) || !e || !FpRead(&vt, e, 8) || vt != FpExe() + 0x3de66f0) return;
    if (!FpRead(&sim, e + 0x330, 8) || !sim || !FpRead(&who, sim + 0x368, 8) || !who || who != RpGetSam() || !FpDrumMats(mr, &mats, &flip, &n) || n < 8 || n > 400) return;
    static struct { uint8_t* mats = nullptr; std::vector<float> own, put; } kept[2]; auto& kp = kept[flip & 1]; float* const m = reinterpret_cast<float*>(mats);
    if (kp.mats == mats && kp.put.size() == n * 16 && !memcmp(m, kp.put.data(), n * 64)) memcpy(m, kp.own.data(), n * 64);  // the game blended nothing new
    kp.mats = nullptr; const double now = Now(); static double last = 0; const float dt = float(std::clamp(now - last, 0.0, 0.1)); last = now;
    AcquireSRWLockShared(&g_fpHeadLock); const FpHandsWant w = g_fpHandsWant; FpHandNow hand[2] = {g_fpHands[0], g_fpHands[1]}; ReleaseSRWLockShared(&g_fpHeadLock);
    const int holds = g_fpOn && g_fpArms && now - w.t < 0.25 && g_fpAction.load() == 9 ? XrClimbHands() : 0; static float in_[2] = {}; static float was[2][3]; fprope::Hold h[2]; int low = 0; const int first = 2;
    for (int k = 0; k < 2; ++k) {
        const bool on = (holds >> k & 1) && w.on[k]; in_[k] = std::clamp(in_[k] + (on ? dt : -dt) * 7.0f, 0.0f, 1.0f); if (on) for (int c = 0; c < 3; ++c) was[k][c] = float(w.palm[k][c]);
        h[k].on = in_[k] > 0; h[k].w = in_[k] * in_[k] * (3 - 2 * in_[k]); memcpy(h[k].at, was[k], 12);
        if (now - hand[k].t < 0.25) { float g[3], best = 9; int at = 0; for (int c = 0; c < 3; ++c) g[c] = float(hand[k].at[c] + hand[k].off[c]); for (size_t i = first; i < n; ++i) { const float d = fprope::Dist(m + i * 16 + 12, g); if (d < best - 0.05f) { best = d; at = int(i) - first; } } if (best < 0.5f) low = std::max(low, at); }
    }
    g_fpRopeOff = h[0].on || h[1].on; if (!g_fpRopeOff.load()) return;
    kp.own.assign(m, m + n * 16); float at[2]; const int moved = fprope::Bend(m, first, int(n) - first, h, low ? low + 5 : 40, at); if (moved) { kp.put.assign(m, m + n * 16); kp.mats = mats; }
    static double said = 0; static int says = 0; if (now - said > 1 && says++ < 200) { said = now; Log("FPB rope in the hands: left %.1f, right %.1f of %zu bones, Sam's own hands at %d, %d bones moved", at[0], at[1], n, low, moved); }
}
