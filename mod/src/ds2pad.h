// FP40: the controls of the Death Stranding 2 VR mod (github.com/petonexus/ds2-vr, docs/LIVE.md), written anew for the first game. The gestures, their
// places and times follow that mod's description and measurements; the buttons are the first game's: jump A, interact X, pick up Y, crouch B, scan RB (held:
// hold the breath), compass LB, call out Back, D-pad up equipment, right tools and weapons, down structures, left items. test/ds2_pad_test.cpp
//   on foot: right A = Y as a tap; right B = B; right stick click = jump; right stick down or your head lowered = crouch; left X = X; left Y tap = last weapon or tool, held = Y;
//     grips = Sam's hands; a weapon out: right grip = aim, right trigger fires (and aims by itself), left hand on its front = aim
//     right hand at the right ear = scan, there its stick is the D-pad; left grip at the left ear = compass; an empty hand closed at the mouth = hold the breath
//     both open hands beside the mouth = call out; arms spread while Sam tips over = both straps; right hip: grip puts the weapon away, pull up draws it
//     the left wrist read like a watch: right stick opens a wheel (up weapons and tools, down structures, right equipment), right grip or Y takes;
//     a finger of the right hand on it = the game's menu (in menus: Back)
//   menu button: short = the mod's panel, held = the game's menu; in menus the other way round
//   menus: as an Xbox pad, grips = LB, RB, a hand at its ear: its stick is the D-pad
#pragma once
#include "vrpad.h"
namespace ds2 {
struct V { float x = 0, y = 0, z = 0; };
static inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V Cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float Len(V a) { return std::sqrt(Dot(a, a)); }
struct Pose {
    V p; float q[4] = {0, 0, 0, 1};
    V Turn(V v) const { const V u{q[0], q[1], q[2]}, t = Cross(u, v) * 2; return v + t * q[3] + Cross(u, t); }
    V Back(V v) const { const V u{-q[0], -q[1], -q[2]}, t = Cross(u, v) * 2; return v + t * q[3] + Cross(u, t); }
};
struct Body { bool turned = false; float torso = 0, drop = 0.25f;  // FP69: which way the shoulders face in the room, how far they are under the eyes
    bool head = false, hand[2] = {}; float up = 0; Pose eyes, grip[2]; };  // up: the head against where it was recentred, metres
//                          // OpenXR axes, one space
struct World { bool passing[2] = {};  // FP90: what that hand holds is on its way to the other one
    int gear = 0;  // FP86: 1 glasses on, 2 a hat on, 4 the hood is up, 8 they can be taken by hand, 16 something of it is put away behind the back
    bool toss = false, low[2] = {}, leaf[2] = {}; int collect = 0, collects = 0;  // low: the hand is behind the lower back, rack or not; leaf: a plant is in it
      // the game offers a crystal or a plant (1) or a cryptobiote (2; 3: to eat, his health is low) right now; it takes one (1 with the right hand, 2 the left)
    bool spray = false; int sprayTo = 0; bool plant = false, gripped = false, strapOnly = false, pick[2] = {}, strand = false, lou = false, canLou = false, nearPod[2] = {}, nearMag = false, nearCock = false, armed = false, tips = false, panel = false, holds[2] = {}, over[2] = {}; int crouched = -1;
    // from the game's own player state (EDSPlayerActionStateExported, EDSPlayerActionFlagExported); false or -1 when it is not known
    int action = -1; bool ladder = false, rope = false, bb = false, reload = false, guard = false, unsteady = false, offer[2] = {}; double z = 0; int mag = -1, rounds = -1; bool bars = false, nearBar[2] = {}; int touch = 0; bool seat[2] = {}; int room = 0; };  // bars: Sam rides and it is known which hand is at the handlebar; touch: the open right hand is at 1 a terminal's plate, 2 something else to Access, 3 the platform of the room's elevator; seat: that hand is held out to a vehicle to get on; room: the function (292 to 295) of what the right hand is held out to in a private room
     // panel: the mod's own menu is open

struct Map {
    // out, for the caller to take and clear
    bool tick[2] = {}, panel = false, asked[2] = {};
    const char* said = nullptr;   // what was understood, for the log
    bool reading = false;         // the left wrist is held like a watch

    VrPad Step(VrRaw r, double now, int mode, const Body& b, const World& w) {  // 0 menus, third person; 1 on foot; 2 zipline; 3 in a vehicle
        const bool foot = mode == 1, ride = mode == 3, world = foot || ride;
        VrPad o; uint16_t out = 0;
        if (mode != was_) { Changed(r, mode); was_ = mode; }
        if (now - last_ > 0.2) { ear_[0] = ear_[1] = Ear{}; wheel_ = 0; }
        last_ = now;
        const bool rise[2] = {Close(0, r.lg), Close(1, r.rg)};
        for (int h = 0; h < 2; ++h) if (!shut_[h]) spent_[h] = false;
        if (std::fabs(r.rx) < 0.3f && std::fabs(r.ry) < 0.3f) hold_ = false;

        // ---- the ears: the right one scans, a stick there is the D-pad
        for (int h = 0; h < 2; ++h) {
            Ear& e = ear_[h]; const bool there = AtEar(b, h, e.at), came = there && !e.at && e.away;
            if (there != e.at) { e.wait = true; if (there) tick[h] = true; }
            if (came && h == 1 && world && !wheel_) { scan_ = now + 0.15; said = "right hand at the ear: scan"; }
            e.at = there; e.away = b.head && b.hand[h] && !there;
            float &x = h ? r.rx : r.lx, &y = h ? r.ry : r.ly;
            const bool pad = there && (h == 1 || mode == 0) && !(h == 1 && wheel_);
            if (std::sqrt(x * x + y * y) <= 0.3f) e.wait = false;
            const uint16_t had = e.held;
            e.held = pad && !e.wait ? Way(x, y, e.held) : uint16_t(0);
            if (e.held && e.held != had) tick[h] = true;
            if (pad || e.wait) x = y = 0;
            out |= e.held;
        }
        if (world && rise[0] && ear_[0].at && !w.holds[0] && Local(b, 0).z <= 0.10f) { compass_ = spent_[0] = tick[0] = true; said = "left hand at the ear: compass"; }
        if (!shut_[0] || !ear_[0].at || !world) compass_ = false;
        if (compass_) out |= 0x0100;

        // ---- the left wrist, read like a watch: the wheels, and a finger on it
        reading = Watch(b);
        if (foot) Wheel(r, now, rise[1], w, out); else wheel_ = 0;
        if (Finger(b, r, now)) { tick[1] = true; if (world) start_ = now + 0.15; else backTap_ = now + 0.15; said = "finger on the left wrist: menu"; }

        // ---- hands at the mouth
        bool breath = false;
        for (int h = 0; h < 2; ++h) {
            const V at = Local(b, h) - V{0, -0.09f, -0.09f}; const float d = b.head && b.hand[h] ? Len(at) : 9.0f, s = h ? r.rg : r.lg;
            if (!foot || w.armed || w.holds[h]) { mouth_[h] = open_[h] = false; continue; }
            if (mouth_[h] && (s < 0.4f || (d > 0.16f && d < 9))) mouth_[h] = false;
            if (s <= 0.35f) open_[h] = d < 0.10f; else if (d >= 0.10f) open_[h] = false;
            const bool pair = b.hand[0] && b.hand[1] && Len(b.grip[0].p - b.grip[1].p) <= 0.30f;
            if (open_[h] && s >= 0.6f) { open_[h] = false; if (!pair) { mouth_[h] = tick[h] = true; if (!breathTill_) said = "hand at the mouth: hold the breath"; breathTill_ = now + 0.65; } }
            if (mouth_[h]) { breath = true; spent_[h] = true; (h ? r.rt : r.lt) = 0; }
        }
        if (breath || now < breathTill_) out |= 0x0200; else breathTill_ = 0;
        if (Call(b, r, now, foot && !w.armed && !w.holds[0] && !w.holds[1])) out |= 0x0020;

        // ---- the right hip: put away, draw
        if (foot && rise[1] && !spent_[1] && !w.holds[1] && !shut_[0] && !w.tips && AtHip(b)) {
            spent_[1] = true;
            if (w.armed) { draw_ = now + 0.15; tick[1] = true; said = "right hip: weapon away"; } else { hip_ = true; hipAt_ = now; hipFrom_ = b.grip[1].p; }
        }
        if (hip_) {
            const V d = b.grip[1].p - hipFrom_;
            if (!foot || !shut_[1] || shut_[0] || !b.hand[1] || !b.head || now - hipAt_ > 0.85) hip_ = false;
            else if (d.y >= 0.20f && now - hipAt_ >= 0.14 && Dot(d, Front(b)) >= 0.14f) { hip_ = false; draw_ = now + 0.15; tick[1] = true; said = "pulled up from the right hip: last weapon"; }
        }

        // ---- the grips and the triggers
        const bool lg = shut_[0] && !spent_[0], rg = shut_[1] && !spent_[1];
        float lt = r.lt < 0.05f ? 0 : r.lt, rt = r.rt < 0.05f ? 0 : r.rt;
        if (foot && w.armed) {
            const bool aim = rg || (lg && (w.holds[0] || OnGun(b)));
            if (rt > 0.12f && !pull_) { pull_ = now; assist_ = !aim && lt < 0.12f; }
            if (rt <= 0.06f) { pull_ = 0; assist_ = false; }
            if (aim) lt = 1;
            if (assist_) { lt = 1; if (now - pull_ < 0.2) rt = 0; }  // fired from the hip: Sam aims first
        } else {
            pull_ = 0; assist_ = false;
            if (foot) {
                o.gripOnly = lg && lt < 0.25f;
                if (lg) lt = 1;
                if (rg) rt = 1;
                if (Spread(b, now, w)) { o.gripOnly = o.gripOnly || lt < 0.25f; lt = rt = 1; }
            } else spreads_ = false;
        }
        for (int h = 0; h < 2; ++h) {  // let go over the shoulder: kept until the package is on his back
            float& t = h ? rt : lt; const bool on = t > 0.25f;
            if (!foot) { had_[h] = false; keep_[h] = 0; continue; }
            if (had_[h] && !on && w.over[h] && w.holds[h]) { keep_[h] = now + 2.0; asked[h] = true; }
            had_[h] = on; if (!w.holds[h]) keep_[h] = 0;
            if (now < keep_[h]) { t = 1; if (!h) o.gripOnly = true; }
        }
        if (mode == 0) { if (shut_[0]) out |= 0x0100; if (shut_[1]) out |= 0x0200; }
        if (ride) Steer(b, r);  else level_ = false;

        // ---- the sticks
        if (foot) {
            const bool down = !hold_ && !wheel_ && r.ry < -0.7f && std::fabs(r.rx) < 0.7f;
            if (down && !down_) crouch_ = now + 0.15;
            down_ = down;
            if (hold_) r.rx = r.ry = 0;
        } else down_ = false;
        if (world && !wheel_) r.ry = 0;
        o.lx = r.lx; o.ly = r.ly; o.rx = r.rx; o.ry = r.ry;

        // ---- the buttons
        const bool f[5] = {r.a, r.b, r.x, r.y, r.r3};
        bool k[5]; for (int i = 0; i < 5; ++i) { if (!f[i]) late_[i] = false; k[i] = f[i] && !late_[i]; }
        if (r.l3) out |= 0x0040;
        if (world) {
            if (k[0]) { if (!aAt_) aAt_ = now; if (now - aAt_ < 0.4) out |= 0x8000; } else aAt_ = 0;
            if (k[1]) out |= 0x2000;
            if (k[2]) out |= 0x4000;
            if (k[4]) out |= 0x1000;
            if (k[3]) { if (!yAt_) yAt_ = now; if (now - yAt_ >= 0.5) out |= 0x8000; }
            else if (yAt_) { if (foot && now - yAt_ < 0.4) draw_ = now + 0.15; yAt_ = 0; }
        } else {
            aAt_ = yAt_ = 0;
            out |= uint16_t((k[0] ? 0x1000 : 0) | (k[1] ? 0x2000 : 0) | (k[2] ? 0x4000 : 0) | (k[3] ? 0x8000 : 0) | (k[4] ? 0x0080 : 0));
        }
        if (r.menu && !menu_) { menuAt_ = now; long_ = false; }
        const bool longer = r.menu && !long_ && now - menuAt_ >= 0.9, brief = !r.menu && menu_ && !long_;
        if (longer) long_ = true;
        if (foot) Duck(b, w, now, now < crouch_ || (out & 0x2000));
        menu_ = r.menu;
        if (world || mode == 2 ? longer : brief && !w.panel) start_ = now + 0.15;
        if (world || mode == 2 ? brief : longer || (brief && w.panel)) panel = true;

        if (now < start_) out |= 0x0010;
        if (now < backTap_) out |= 0x0020;
        if (world) { if (now < scan_) out |= 0x0200; if (now < crouch_) out |= 0x2000; if (now < draw_ && !wheel_) out |= 0x0008; }
        o.buttons = out; o.lt = lt; o.rt = rt;
        return o;
    }

protected:
    struct Ear { bool at = false, away = false, wait = false; uint16_t held = 0; };
    Ear ear_[2]; int was_ = -1; double last_ = 0;
    bool shut_[2] = {}, spent_[2] = {}, late_[5] = {}, compass_ = false, hold_ = false, down_ = false;
    bool mouth_[2] = {}, open_[2] = {}, hip_ = false, assist_ = false, had_[2] = {}, menu_ = false, long_ = false;
    double scan_ = 0, draw_ = 0, crouch_ = 0, start_ = 0, backTap_ = 0, breathTill_ = 0, hipAt_ = 0, pull_ = 0, keep_[2] = {}, aAt_ = 0, yAt_ = 0, menuAt_ = 0; V hipFrom_;
    bool facing_ = false, away_ = false; double looked_ = 0, touch_ = 0;
    uint16_t wheel_ = 0; bool armedStick_ = false, wheelRest_ = false; double seen_ = 0;
    bool spreads_ = false; double tipped_ = -9, spreadAt_ = 0;
    double callAt_ = 0, called_ = 0; bool saidCall_ = false;
    bool level_ = false; float flat_ = 0, turn_ = 0;  // turn_: how far the wheel is turned by hand (only kept from hand to hand while Hold runs)

    void Changed(const VrRaw& r, int mode) {  // a button held while the meanings change does nothing until it is let go
        const bool f[5] = {r.a, r.b, r.x, r.y, r.r3};
        for (int i = 0; i < 5; ++i) late_[i] = f[i];
        aAt_ = yAt_ = 0; scan_ = draw_ = crouch_ = 0; wheel_ = 0; hip_ = false; hold_ = true;
        if (mode) spent_[0] = spent_[1] = true;  // so does a grip that turned a page
        ear_[0].wait = ear_[1].wait = ear_[0].at || ear_[1].at;
    }
    // Your head goes down or comes up: B once, if Sam is not that way already (a second time if he did not follow). It only stands him up again
    // from a crouch it made itself.
    void Duck(const Body& b, const World& w, double now, bool pressed) {
        if (!b.head) return;
        const bool d = b.up < (low_ ? -0.15f : -0.25f);
        if (d != low_) { low_ = d; left_ = d || ours_ ? 2 : 0; ours_ = false; }
        if (pressed && !mine_) { left_ = 0; ours_ = false; settled_ = now + 1.2; }
        if (now >= crouch_) mine_ = false;
        if (!left_ || now < settled_ || w.crouched < 0) return;
        if ((w.crouched > 0) == low_) { left_ = 0; return; }
        --left_; ours_ = low_; mine_ = true; crouch_ = now + 0.15; settled_ = now + 1.2; said = low_ ? "head lowered: crouch" : "head up: stand";
    }
    bool low_ = false, ours_ = false, mine_ = false; int left_ = 0; double settled_ = 0;
    bool Close(int h, float v) { const bool now = v > (shut_[h] ? 0.4f : 0.6f), rise = now && !shut_[h]; shut_[h] = now; return rise; }
    static V Local(const Body& b, int h) { return b.head && b.hand[h] ? b.eyes.Back(b.grip[h].p - b.eyes.p) : V{9, 9, 9}; }
    static V Front(const Body& b) { V f = b.eyes.Turn({0, 0, -1}); f.y = 0; const float l = Len(f); return l > 0.3f ? f * (1 / l) : V{0, 0, 0}; }
    struct At { float out, up, ahead; };
    static At Place(const Body& b, int h) { const V f = Front(b), d = b.grip[h].p - b.eyes.p; return {Dot(d, Cross(f, {0, 1, 0})) * (h ? 1.f : -1.f), d.y, Dot(d, f)}; }
    static bool AtEar(const Body& b, int h, bool was) { V a = Local(b, h); if (a.x > 8) return false; if (!h) a.x = -a.x; return Len(a - V{0.14f, -0.04f, 0.07f}) < (was ? 0.14f : 0.10f); }
    static bool AtHip(const Body& b) { if (!b.head || !b.hand[1] || Len(Front(b)) < 0.5f) return false; const At a = Place(b, 1); return a.up >= -0.92f && a.up <= -0.52f && a.out >= 0.16f && a.out <= 0.43f && a.ahead >= -0.14f && a.ahead <= 0.13f; }
    static uint16_t Way(float x, float y, uint16_t held) {
        if (std::sqrt(x * x + y * y) < (held ? 0.3f : 0.6f)) return 0;
        const float lean[4] = {y, -y, -x, x}; int s = 0;
        for (int i = 1; i < 4; ++i) if (lean[i] > lean[s]) s = i;
        for (int i = 0; i < 4; ++i) if (held == (1 << i) && lean[i] >= 0.7f * lean[s]) return held;
        return uint16_t(1 << s);
    }
    // The left hand on the front of what the right hand holds.
    static bool OnGun(const Body& b) {
        if (!b.hand[0] || !b.hand[1]) return false;
        const V d = b.grip[0].p - b.grip[1].p, a = b.grip[1].Turn({0, -0.5f, -0.866f}); const float along = Dot(d, a);
        return along > 0.05f && along < 0.65f && Len(d - a * along) < 0.22f;
    }
    static Pose Panel(const Body& b) { Pose p = b.grip[0]; const V fingers = p.Turn({0, -1, 0}), back = p.Turn({-1, 0, 0}); p.p = p.p + back * 0.05f - fingers * 0.03f; return p; }
    bool Watch(const Body& b) {
        if (!b.head || !b.hand[0]) return facing_ = false;
        const Pose p = Panel(b); const V d = b.eyes.p - p.p; const float l = Len(d);
        if (l < 0.05f || l > (facing_ ? 1.1f : 0.9f)) return facing_ = false;
        const float to = Dot(p.Turn({-1, 0, 0}), d) / l, look = -Dot(b.eyes.Turn({0, 0, -1}), d) / l;
        return facing_ = facing_ ? to > 0.4226f : to > 0.8192f && look > 0.8192f;  // 65 and 35 degrees
    }
    void Wheel(VrRaw& r, double now, bool grip, const World& w, uint16_t& out) {
        const float x = r.rx, y = r.ry, m = std::sqrt(x * x + y * y);
        if (reading) seen_ = now;
        if (!wheel_) {
            if (!reading || ear_[1].at || shut_[1]) { armedStick_ = false; return; }
            if (m > 0.3f && -x > std::fabs(y)) { armedStick_ = false; return; }  // to the left there is no wheel: it turns
            if (m <= 0.3f) armedStick_ = true;
            else {
                if (armedStick_ && m >= 0.65f) {
                    wheel_ = Way(x, y, 0); wheel_ = wheel_ == 1 ? 8 : wheel_ == 2 ? 2 : wheel_ == 8 ? 1 : 4;  // up: weapons and tools; down: structures; right: equipment; left: items
                    armedStick_ = wheelRest_ = false; tick[0] = true; said = wheel_ == 8 ? "wheel: weapons and tools" : wheel_ == 2 ? "wheel: structures" : wheel_ == 1 ? "wheel: equipment" : "wheel: items";
                }
                hold_ = true;  // no crouch and no turn from this push
            }
        }
        if (!wheel_) return;
        const bool take = grip || r.y || r.rt > 0.5f || r.b;
        if (grip) spent_[1] = true;
        if (r.y) late_[3] = true;
        late_[0] = r.a; if (r.b) late_[1] = true;
        if (take || now - seen_ > 0.6) { wheel_ = 0; hold_ = true; tick[1] = tick[1] || take; r.rt = 0; return; }
        if (m <= 0.3f) wheelRest_ = true;
        if (!wheelRest_) r.rx = r.ry = 0;
        hold_ = false; out |= wheel_; (void)w;
    }
    bool Finger(const Body& b, const VrRaw& r, double now) {
        if (!b.head || !b.hand[0] || !b.hand[1] || wheel_) { looked_ = touch_ = 0; away_ = false; return false; }
        const V tip = b.grip[1].p + b.grip[1].Turn({0, -0.10f, -0.03f}); const float gap = Len(tip - Panel(b).p);
        if (gap >= 0.12f) away_ = true;
        if (!facing_) looked_ = 0; else if (!looked_) looked_ = now;
        const bool on = away_ && looked_ && gap <= 0.07f && r.rt <= 0.1f && r.rg <= 0.35f && r.lg <= 0.35f;
        if (!on) { touch_ = 0; return false; }
        if (!touch_) touch_ = now;
        if (now - looked_ < 0.25 || now - touch_ < 0.1) return false;
        away_ = false; return true;
    }
    bool Call(const Body& b, const VrRaw& r, double now, bool may) {
        if (!may || !b.head) { callAt_ = called_ = 0; saidCall_ = false; return false; }
        bool there = r.lg <= 0.35f && r.rg <= 0.35f && r.lt <= 0.35f && r.rt <= 0.35f;
        for (int h = 0; h < 2; ++h) { V a = Local(b, h); if (!h) a.x = -a.x; there = there && a.x >= 0.04f && a.x <= 0.14f && a.y >= -0.13f && a.y <= -0.02f && a.z <= -0.02f && a.z >= -0.115f; }
        if (!there) { callAt_ = 0; saidCall_ = false; }
        else { if (!callAt_) callAt_ = now; if (!saidCall_ && !called_ && now - callAt_ >= 0.35) { called_ = now; saidCall_ = true; said = "both hands at the mouth: call out"; } }
        if (called_ && (now - called_ >= 1.5 || (!there && now - called_ >= 0.6))) called_ = 0;
        return called_ != 0;
    }
    bool Spread(const Body& b, double now, const World& w) {
        if (w.tips) tipped_ = now;
        if (!b.head || !b.hand[0] || !b.hand[1] || w.holds[0] || w.holds[1] || (!spreads_ && now - tipped_ > 0.6)) { spreadAt_ = 0; return spreads_ = false; }
        const float more = spreads_ ? 0.08f : 0; bool all = true; float up[2];
        for (int h = 0; h < 2; ++h) { const At a = Place(b, h); up[h] = a.up; all = all && a.out >= (spreads_ ? 0.38f : 0.45f) && a.up >= -0.50f - more && a.up <= 0.10f + more && std::fabs(a.ahead) <= 0.35f + more; }
        if (!all || std::fabs(up[0] - up[1]) > 0.35f + more) { spreadAt_ = 0; return spreads_ = false; }
        if (!spreadAt_) spreadAt_ = now;
        if (!spreads_ && now - spreadAt_ >= 0.12) { spreads_ = true; said = "arms spread: balance"; }
        return spreads_;
    }
    // Both closed hands on a wheel in front: the right one lower turns right. The thumb always wins.
    void Steer(const Body& b, VrRaw& r) {
        const bool closed = level_ ? r.lg >= 0.4f && r.rg >= 0.4f : shut_[0] && shut_[1];
        if (!closed || !b.head || !b.hand[0] || !b.hand[1]) { level_ = false; return; }
        const V f = Front(b), d = b.grip[1].p - b.grip[0].p; const At l = Place(b, 0), q = Place(b, 1);
        const auto in = [](const At& a) { return a.ahead > 0.08f && a.ahead < 0.95f && a.up < 0.20f && a.up > -0.85f; };
        const float across = Dot(d, Cross(f, {0, 1, 0}));
        if (!in(l) || !in(q) || across < 0.14f || across > 0.80f) { level_ = false; return; }
        const float a = std::atan2(-d.y, std::sqrt(d.x * d.x + d.z * d.z));
        if (!level_) { level_ = true; flat_ = a - turn_; }
        if (std::sqrt(r.lx * r.lx + r.ly * r.ly) > 0.18f) return;
        const float t = turn_ = a - flat_; r.lx = std::clamp(std::max(0.0f, std::fabs(t) - 0.055f) / 0.465f, 0.0f, 1.0f) * (t < 0 ? -1.0f : 1.0f); r.ly = 0;
    }
};
}

namespace ds2 {
// FP42: the hand moves of that mod on top of our own buttons (vrpad.h). Runs before our map: a grip that a move uses is taken out of r, and what
// the moves press comes back to be added to our map's result. On foot, except steering. No move fires while a package is in that hand, but the swing.
struct Add { uint16_t buttons = 0; float lt = 0, rt = 0; bool strap = false, steady = false, fist = false; bool climbs = false, raw = true, look = false, dodge = false, items = false, reload = false, cargo = false, boost = false, hop = false, still = false, noGrab = false, mag = false, out = false, cock = false, belt[2] = {}, grip[2] = {}, bar[2] = {}, pod[2] = {}, lull = false; int wear[2] = {};  /* FP86: that hand has 1 the glasses, 2 the hat, 3 what was behind the back */ int has = 0;  /* FP82: 1, 2: a crystal or plant is in the left, right hand; 4, 8: the game has just taken it; 16, 32: closed on a cryptobiote; 64, 128: puts it away; 256, 512: eats it */ int way = 0;  // reload, cargo, boost, hop: the game's own functions, no buttons
     float mx = 0, my = 0; };  // fist: the left hand is closed on nothing to aim with
struct Moves : Map {
    bool back[2] = {};      // in: the hand is behind the lower back, where our own weapon rack is
    bool thumbOff[2] = {};  // in: the controller feels no thumb
    bool let[2] = {};       // out: a hand with a package opened (FP84)
    bool shutOn[2] = {};    // out: that hand closed while the other one holds a package (FP90)
    bool flung = false;     // out: the swing that throws a grenade began (FP84)
    bool lefty = false;     // in: the hands are swapped, the buttons are not
    int laid[2] = {};       // out: what a hand had was let go of: 1 it is worn, 2 behind the back (FP86)
    int hood = 0;           // out: 1 pulled up, 2 pulled down
    Add Do(VrRaw& r, double now, int mode, const Body& b_, const World& w) {
        Body b = b_; Add o; const bool foot = mode == 1;
        if (mode != was_) { const bool from = was_ >= 0; was_ = mode; hip_ = false; scan_ = draw_ = crouch_ = 0; x_ = a_ = l3_ = back_ = fight_ = 0; sign_[0] = sign_[1] = false; ear_[0].wait = ear_[1].wait = from && (ear_[0].at || ear_[1].at); for (auto& h : h_) h = Hand{}; swings_ = 0; }
        if (now - last_ > 0.2) { ear_[0] = ear_[1] = Ear{}; for (auto& h : h_) h = Hand{}; }
        const float dt = float(std::clamp(now - last_, 0.0, 0.1)); last_ = now;
        for (int h = 0; h < 2; ++h) if (w.passing[h]) (h ? r.rg : r.lg) = 1;  // FP90: held until the other hand has it
        bool rise[2] = {Close(0, r.lg), Close(1, r.rg)};
        for (int h = 0; h < 2; ++h) if (!shut_[h]) spent_[h] = idle_[h] = false;
        for (int h = 0; h < 2; ++h) { if (rise[h] && w.holds[1 - h] && !w.holds[h]) shutOn[h] = true; if (carried_[h] && !w.holds[h] && w.holds[1 - h] && !carried_[1 - h] && shut_[h]) { spent_[h] = idle_[h] = true; tick[1 - h] = true; said = h ? "the package goes to the left hand" : "the package goes to the right hand"; } }
        for (int h = 0; h < 2; ++h) carried_[h] = w.holds[h];
        for (int h = 0; h < 2; ++h) if (!shut_[h]) { held_[h] = 0; seat_[h] = false; }
        if (!w.bb) bbAt_ = 0; else if (!bbAt_) bbAt_ = now;
        if (mode == 3) { if (w.bars) Hold(b, r, rise, w, o); else Steer(b, r); if (level_ || w.bars) r.lg = r.rg = 0; Bars(b, now, dt, o); return o; }  // both hands on the wheel are no pedals
        level_ = bar_[0] = bar_[1] = false; turn_ = 0;
        if (!foot) { Unwear(); if (mode == 0) Room(b, r, now, rise, w, o); compass_ = mouth_[0] = mouth_[1] = spreads_ = false; hang_[0] = hang_[1] = false; return o; }
        if (w.ladder || w.rope) { Unwear(); Climb(b, r, now, rise, w, o); return o; }
        Wear(b, r, now, rise, w, o);
        hang_[0] = hang_[1] = false; err_ = 0; way_ = 0;
        const bool empty = !w.holds[0] && !w.holds[1];
        for (int h = 0; h < 2; ++h) {  // FP67: a hand closed on a vehicle gets on; closed still when he sits, it has the handlebar
            if (rise[h] && w.seat[h] && !w.holds[h] && !(h && w.armed) && !w.tips && now > ride_ + 1.0) { seat_[h] = spent_[h] = tick[h] = true; ride_ = now + 0.15; said = "hand closed on the vehicle: get on"; }
            if (seat_[h]) (h ? r.rg : r.lg) = 0;
        }
        if (now < ride_) o.buttons |= 0x4000;  // Use Vehicle: a short X

        // ears
        for (int h = 0; h < 2; ++h) {
            Ear& e = ear_[h]; const bool there = AtEar(b, h, e.at), came = there && !e.at && e.away;
            if (there != e.at) { e.wait = true; if (there) tick[h] = true; }
            if (came && h == 1 && !shut_[1] && !w.spray) {  // FP74: with the spray the hand passes the ear on its way to the load
                scan_ = now + 0.15; said = "right hand at the ear: scan"; }
            e.at = there; e.away = b.head && b.hand[h] && !there;
        }
        {
            Ear& e = ear_[1];
            if (std::sqrt(r.rx * r.rx + r.ry * r.ry) <= 0.3f) e.wait = false;
            const uint16_t had = e.held; e.held = e.at && !e.wait ? Way(r.rx, r.ry, e.held) : uint16_t(0);
            if (e.held && e.held != had) tick[1] = true;
            if (e.at || e.wait) r.rx = r.ry = 0;
            o.buttons |= e.held;
        }
        if (rise[0] && ear_[0].at && !w.holds[0] && Local(b, 0).z <= 0.10f) { compass_ = spent_[0] = tick[0] = true; said = "left hand at the ear: compass"; }
        if (!shut_[0] || !ear_[0].at) compass_ = false;
        if (compass_) {
            o.buttons |= 0x0100;
            lou_ = r.ry < (lou_ ? -0.5f : -0.75f) && std::fabs(r.rx) < 0.6f;  // compass and the right stick down: LB + D-pad down, the BB
            if (lou_) { o.buttons |= 0x0002; r.ry = 0; }
        } else lou_ = false;
        if (w.bb && w.lou) { Soothe(b, r, now, dt, w, o); return o; }
        lulls_[0] = lulls_[1] = lulled_ = false; back__ = 0;
        if (Pod(b, r, now, w, empty, o)) return o;
        if (w.bb) { r.lg = r.rg = 0; return o; }  // what is held stays held: the game drops the BB without it (log 12-29)
        if (Spray(b, r, now, w, o)) return o;
        // FP69: the backpack's straps: a hand that closes at the front of its own shoulder holds the strap, wherever it goes, until it opens
        for (int h = 0; h < 2; ++h) {
            const bool fist = (h ? r.rt : r.lt) > 0.5f;
            // FP90 (user): a grip that is held already takes the strap too, when the hand comes there and stays a moment. Not one that is busy with something else.
            const bool there = AtStrap(b, h); if (!there || !shut_[h]) strapAt_[h] = 0; else if (!strapAt_[h]) strapAt_[h] = rise[h] ? -1 : now;
            const bool comes = !belt_[h] && shut_[h] && strapAt_[h] > 0 && now - strapAt_[h] >= 0.12 && (!spent_[h] || idle_[h]) && !grab_[h].on && !sign_[h] && !w.passing[h];
            if (((rise[h] && !spent_[h]) || comes) && !Gives(b, w, h) && !w.armed && !w.holds[h] && !w.offer[h] && !w.guard && now >= fight_ && (!fist || w.tips || w.unsteady) && there) { idle_[h] = false; belt_[h] = spent_[h] = tick[h] = true; beltAt_[h] = now; said = h ? "right hand on the backpack's strap" : "left hand on the backpack's strap"; }
            if (belt_[h] && fist && now - beltAt_[h] < 0.3 && !w.tips && !w.unsteady) belt_[h] = spent_[h] = false;  // the trigger came with the grip: a fist, not a hand on the strap
            if (!shut_[h] || w.holds[h] || w.armed) belt_[h] = false;
            if (belt_[h]) { (h ? o.rt : o.lt) = 1; o.belt[h] = true; if (!h) o.strap = true; (h ? r.rg : r.lg) = 0; }
        }
        // mouth
        bool breath = false;
        for (int h = 0; h < 2; ++h) {
            const float d = b.head && b.hand[h] ? Len(Local(b, h) - V{0, -0.09f, -0.09f}) : 9.0f, s = h ? r.rg : r.lg;
            if (w.armed || w.holds[h]) { mouth_[h] = open_[h] = false; continue; }
            if (mouth_[h] && (s < 0.4f || (d > 0.16f && d < 9))) mouth_[h] = false;
            if (s <= 0.35f) open_[h] = d < 0.10f; else if (d >= 0.10f) open_[h] = false;
            if (open_[h] && s >= 0.6f) { open_[h] = false; if (!(b.hand[0] && b.hand[1] && Len(b.grip[0].p - b.grip[1].p) <= 0.30f)) { mouth_[h] = tick[h] = true; said = "hand at the mouth: hold the breath"; breathTill_ = now + 0.65; } }
            if (mouth_[h]) { breath = spent_[h] = true; (h ? r.rt : r.lt) = 0; }
        }
        if (breath || now < breathTill_) o.buttons |= 0x0200;
        if (Struggle(b, now, w, o)) return o;  // no blow, sprint or throw out of these swings; the grips stay the straps
        if (Call(b, r, now, !w.armed && empty)) o.buttons |= 0x0020;
        if (Thumb(b, r, now, w)) back_ = now + 0.12;
        if (Wave(b, r, now, w)) back_ = now + 0.25;
        Touch(b, r, now, w, o);
        Collect(b, r, now, rise, w, o);
        Magazine(b, r, now, rise[0], w, o); Pouch(b, now, rise[0], w, o); Throw(b, r, now, w, o); Plant(b, r, now, w, o); Edge(b, r, now, rise, w, empty); Tap(b, r, now, w); List(b, r, now, w);
        if (w.unsteady) tipped_ = now;
        // His own blow leans him 19 degrees and a run up to 23 (simulator 12-29): that is no tipping over. Counted as one it ended the fight after every punch (straps taken, no dodge) and the sprint after its first moment.
        if (w.action == 16) hit_ = now;  // FastAttack
        const bool tips = w.unsteady || (w.tips && now - hit_ > 0.6), falls = w.unsteady || (w.tips && (shut_[0] || shut_[1]) && now >= l3_);
        // hip
        if (rise[1] && !spent_[1] && !w.holds[1] && !shut_[0] && !w.tips && !back[1] && AtHip(b)) {
            spent_[1] = true;
            if (w.armed) { draw_ = now + 0.15; tick[1] = true; said = "right hip: weapon away"; } else { hip_ = true; hipAt_ = now; hipFrom_ = b.grip[1].p; }
        }
        if (hip_) {
            const V d = b.grip[1].p - hipFrom_;
            if (!shut_[1] || shut_[0] || !b.hand[1] || !b.head || now - hipAt_ > 0.85) hip_ = false;
            else if (d.y >= 0.20f && now - hipAt_ >= 0.14 && Dot(d, Front(b)) >= 0.14f) { hip_ = false; draw_ = now + 0.15; tick[1] = true; said = "pulled up from the right hip: last weapon"; }
        }
        // arms
        if (!w.strapOnly && Spread(b, now, w)) { o.strap = true; o.lt = o.rt = 1; }
        o.steady = w.armed && shut_[0] && !spent_[0] && !w.holds[0] && (steady_ ? !b.hand[0] || !b.hand[1] || Len(b.grip[0].p - b.grip[1].p) < (w.strand ? 1.8f : 0.95f) : w.strand ? b.hand[0] && b.hand[1] && Len(b.grip[0].p - b.grip[1].p) < 0.32f : NearGun(b));
        if (o.steady && !steady_) { tick[0] = true; said = w.strand ? "left hand on the strand's end" : "left hand on the weapon: steady aim"; }
        steady_ = o.steady;
        for (int h = 0; h < 2; ++h) Path(b, h, dt, now);
        const float push = std::sqrt(r.lx * r.lx + r.ly * r.ly);
        if (!w.armed && empty && !tips && !Grabs(now)) Punch(b, r, now);
        Dodge(b, r, now, now < fight_ || o.steady, dt, o);
        for (int h = 0; h < 2; ++h) Swing(h, h ? r.rg : r.lg, h ? r.rt : r.lt, w, now);
        Jump(b, now, empty && push > 0.4f && !Grabs(now)); Run(b, now, !w.armed && empty && !falls && push > 0.7f);
        for (int h = 0; h < 2; ++h) if (now < h_[h].keep) (h ? o.rt : o.lt) = 1;
        if ((!shut_[0] && !shut_[1]) || w.armed || tips || !empty) fight_ = 0;
        if (w.guard) fight_ = quiet_ = 0;  // the game offers to guard: then the fists are his hands
        o.fist = !w.armed && shut_[0];
        if (now < quiet_ || now < fight_) r.lg = r.rg = r.lt = r.rt = 0;  // fists are no hands on the straps while he fights (log 12-29: he took them after every blow)
        for (int h = 0; h < 2; ++h) if ((spent_[h] || sign_[h]) && shut_[h]) (h ? r.rg : r.lg) = 0;
        // A closed grip holds the weapon and is no trigger: R2 without aiming takes the strap, and after it the game throws no grenade for a second (measured
        // 12-29: 0.5 s after it nothing, 0.9 s sometimes nothing, 1.5 s after it a throw). Only a grip that closes while he aims, tips over or is offered a package is R2, as before.
        const bool aims = r.lt > 0.25f || o.steady || o.lt > 0;
        if (!w.armed || !shut_[1]) calm_ = offered_ = false; else if (!aims && !calm_) { calm_ = true; offered_ = w.offer[1]; }
        if (calm_ && !back[1] && (aims || !(tips || offered_))) r.rg = 0;  // aiming on a steep slope he leans like one who tips over (11 degrees): still no shot
        if ((w.armed || kept_) && !aims && (r.rt > 0.05f || r.rg > 0.6f)) pulled_ = now;
        if (w.strapOnly && !w.armed && !kept_ && !w.guard) for (int h = 0; h < 2; ++h) {  // FP69, the strict setting: only a hand on the strap balances. Packages, the rack and throws as before
            if (o.belt[h] || w.holds[h] || w.offer[h] || w.pick[h] || back[h] || now < h_[h].keep) continue;
            (h ? r.rg : r.lg) = 0; if (w.tips || w.unsteady) (h ? r.rt : r.lt) = 0;
        }
        Duck(b, w, now, now < crouch_ || r.b);
        if (now < scan_) o.buttons |= 0x0200;
        if (now < draw_) o.buttons |= 0x0008;
        if (now < crouch_) o.buttons |= 0x2000;
        if (now >= xFrom_ && now < x_) o.buttons |= 0x4000;
        if (now < a_) o.buttons |= 0x1000;
        if (now < l3_) o.buttons |= 0x0040;
        if (now < back_) o.buttons |= 0x0020;
        if (now < start_) o.buttons |= 0x0010;
        o.reload = now < load_; o.cargo = now < list_;
        if (now < use_) o.buttons |= 0x0004;
        return o;
    }

private:
    struct Hand {
        bool have = false, fast = false, thumb = false, shut = false; V at, v; float way = 0, ahead = 0; double low = -9, fist = 0, next = 0, swung = -9, keep = 0, up = 0; V rest;
    } h_[2];
    // Ladders and ropes, hand over hand: a hand that closes holds on; what it is pulled down Sam goes up. The stick is pushed until his own place in
    // the game has followed, so it needs no speeds. The thumb's stick always wins.
    void Climb(const Body& b, VrRaw& r, double now, const bool rise[2], const World& w, Add& o) {
        const bool stick = std::sqrt(r.lx * r.lx + r.ly * r.ly) > 0.3f;
        for (int h = 0; h < 2; ++h) {
            if (!shut_[h] || !b.hand[h]) { hang_[h] = false; continue; }
            if (rise[h] && !stick) { if (!hang_[0] && !hang_[1]) { err_ = 0; way_ = 0; want_ = 0; pos_ = top_ = 0; } hang_[h] = true; lead_ = h; grabY_ = b.grip[h].p.y; tick[h] = true; if (!told_ || now - told_ > 5) said = w.ladder ? "hand on the ladder" : "hand on the rope"; told_ = now; }
            else if (!hang_[h] && !stick && held_[h] && now - held_[h] < 2.5) {  // never opened, only the game stood still for a moment: it still holds
                if (!hang_[1 - h]) { err_ = 0; way_ = 0; want_ = 0; pos_ = top_ = 0; lead_ = h; grabY_ = b.grip[h].p.y; }
                hang_[h] = true;
            }
        }
        if (stick) hang_[0] = hang_[1] = false;
        for (int h = 0; h < 2; ++h) held_[h] = hang_[h] ? now : stick ? 0 : held_[h];
        if (!hang_[lead_] && hang_[1 - lead_]) { lead_ = 1 - lead_; grabY_ = b.grip[lead_].p.y; }
        const float rose = std::fabs(w.z - z_) < 0.5 ? float(w.z - z_) : 0; z_ = w.z;
        if (!hang_[lead_]) { err_ = 0; way_ = 0; return; }
        const float y = b.grip[lead_].p.y; err_ = std::clamp(err_ + grabY_ - y - rose, -0.70f, 0.70f); pos_ += grabY_ - y; grabY_ = y;
        // Sam takes whole steps of 68 cm (measured 12-29), so he ends above a pull of 40. That is no reason to send him down again, which he did between
        // all pulls: only the way the hand itself went last starts him, what he is ahead comes off the next pull.
        if (want_ > 0 ? pos_ > top_ : want_ < 0 && pos_ < top_) top_ = pos_;
        if (std::fabs(pos_ - top_) > 0.06f) { want_ = pos_ > top_ ? 1 : -1; top_ = pos_; }
        const int was = way_;
        if (way_ && err_ * way_ < 0.04f) way_ = 0;
        if (!way_ && err_ * want_ > 0.12f) way_ = want_;
        if (way_ && way_ != was) { pushAt_ = now; pushZ_ = w.z; }
        if (way_ && now - pushAt_ > 1.4) {  // pushed for so long and he did not move that way: perhaps this one wants the stick the other way of reading it
            if ((w.z - pushZ_) * way_ < 0.04) { flip_ = !flip_; if (++stuck_ >= 2) { stuck_ = 0; err_ = 0; way_ = 0; } said = "climbing: Sam does not move, trying the stick the other way"; } else stuck_ = 0;
            pushAt_ = now; pushZ_ = w.z;
        }
        o.climbs = true; o.grip[0] = hang_[0]; o.grip[1] = hang_[1]; o.way = way_; o.raw = w.ladder != flip_; r.lx = r.ly = 0;
        for (int h = 0; h < 2; ++h) if (hang_[h]) (h ? r.rg : r.lg) = (h ? r.rt : r.lt) = 0;
    }
    double held_[2] = {}; bool hang_[2] = {}, flip_ = false; int lead_ = 0, way_ = 0, stuck_ = 0, want_ = 0; float grabY_ = 0, err_ = 0, pos_ = 0, top_ = 0; double z_ = 0, pushAt_ = 0, pushZ_ = 0, told_ = 0;
    // An edge: a hand closes above, near the head, and is pulled down: jump / climb, held as long as he climbs.
    void Edge(const Body& b, VrRaw& r, double now, const bool rise[2], const World& w, bool empty) {
        for (int h = 0; h < 2; ++h) {
            if (w.armed || !empty || w.offer[h] || !shut_[h] || !b.head || !b.hand[h] || (h ? r.rt : r.lt) > 0.5f || now < fight_ || sign_[h]) { edge_[h] = 0; continue; }
            if (rise[h] && !spent_[h]) { const At a = Place(b, h); if (a.up > -0.10f && a.up < 0.75f && a.ahead > 0.15f && a.ahead < 0.80f) { edge_[h] = 1; edgeY_[h] = b.grip[h].p.y; } }
            if (edge_[h] == 1 && edgeY_[h] - b.grip[h].p.y > 0.14f) { edge_[h] = 2; a_ = now + 0.5; tick[h] = true; said = "hand pulled down from above: climb up"; }
            if (edge_[h] == 2) { spent_[h] = true; if (w.action == 8) a_ = now + 0.1; }
        }
    }
    int edge_[2] = {}; float edgeY_[2] = {};
    // Reload: the left hand closes at the left hip and goes to the weapon: the game's Reload function (239), put in by H_FpRaw.
    void Magazine(const Body& b, VrRaw& r, double now, bool rise, const World& w, Add& o) {
        if (w.armed && rise && !spent_[0] && !w.holds[0] && w.nearCock && !mag_ && (w.mag == 3 || !w.nearMag)) { cock_ = tick[0] = true; said = "left hand on the charging handle"; }
        if (cock_) { spent_[0] = true; if (!shut_[0] || !w.armed) cock_ = false; else o.cock = true; }
        if (w.armed && rise && !spent_[0] && !w.holds[0] && (w.mag == 0 || w.mag == 3) && w.nearMag && !mag_) { out_ = tick[0] = true; said = "left hand on the magazine in the weapon"; }
        if (out_) { spent_[0] = true; if (!shut_[0] || !w.armed) { said = !w.armed ? "  let go of the magazine: no weapon in the hand" : "  let go of the magazine"; out_ = false; } else o.out = true; }
        if (w.armed && rise && !spent_[0] && !back[0] && !w.holds[0] && b.head && b.hand[0] && Len(Front(b)) > 0.5f) {
            const At a = Place(b, 0);
            if (a.up >= -0.95f && a.up <= -0.50f && a.out >= 0.10f && a.out <= 0.45f && a.ahead >= -0.16f && a.ahead <= 0.16f) { pull_ = now; pullP_ = b.grip[0].p; tick[0] = true; }
        }
        if (pull_) {  // pulled away: a magazine. Held there: the items, as without a weapon (the blood bags are needed in a fight)
            spent_[0] = true;
            if (!shut_[0] || !w.armed) pull_ = 0;
            else if (b.hand[0] && Len(b.grip[0].p - pullP_) > 0.07f) { pull_ = 0; mag_ = now; tick[0] = true; said = "left hip: a new magazine"; }
            else if (now - pull_ > 0.45) { pull_ = 0; pouch_ = 3; pouchGun_ = true; pouchAt_ = now; from_ = b.grip[0].p; tick[0] = true; said = "left hip, held there: item wheel, weapon out"; }
        }
        if (mag_) {
            spent_[0] = true;
            if (w.mag >= 0) {  // the game's own magazine is in the hand: what happens at the weapon the engine side decides
                if (w.mag == 2) magIn_ = true;
                if (!shut_[0] || (!w.armed && w.mag != 2)) mag_ = 0; else if (magIn_ && (w.mag == 0 || w.mag == 3)) { mag_ = 0; said = "magazine in the weapon"; } else o.mag = true;
                if (!mag_) magIn_ = false;
            } else if (!w.armed || !shut_[0] || now - mag_ > 6) mag_ = 0;
            else if (b.hand[1] && Len(b.grip[0].p - b.grip[1].p) < 0.24f) { mag_ = 0; load_ = now + 0.15; asks_ = now; tick[0] = tick[1] = true; said = "magazine to the weapon: reload"; }
        }
        const bool pull = r.rt > 0.5f;
        if (w.armed && (w.mag > 0 || (w.mag == 0 && w.rounds == 0))) { if (pull && !click_) { tick[1] = true; said = "click: nothing to fire"; } r.rt = 0; }  // no shot without a magazine, and the game does not reload by itself
        click_ = pull;
        if (asks_ && w.reload) { asks_ = 0; said = "  the game reloads"; }
        else if (asks_ && now - asks_ > 1.2) { asks_ = 0; said = "  the game did not reload"; }
    }
    double mag_ = 0, load_ = 0, asks_ = 0, pull_ = 0; V pullP_; bool magIn_ = false, click_ = false, out_ = false, cock_ = false;
    // Items (canteen, blood, food) hang at the left hip while no weapon is out: held there is their wheel (D-pad left).
    // Carried to the mouth: the wheel opens and A is held on what is chosen in it, that is how Sam drinks (user 12-29). A goes first, then the wheel.
    void Pouch(const Body& b, double now, bool rise, const World& w, Add& o) {
        if (!w.armed && rise && !spent_[0] && !shut_[1] && !back[0] && !w.holds[0] && !w.offer[0] && !w.tips && b.head && b.hand[0] && Len(Front(b)) > 0.5f) {
            const At a = Place(b, 0);
            if (a.up >= -0.95f && a.up <= -0.50f && a.out >= 0.10f && a.out <= 0.45f && a.ahead >= -0.16f && a.ahead <= 0.16f) { pouch_ = 1; pouchAt_ = now; from_ = b.grip[0].p; tick[0] = true; said = "left hip: items"; }
        }
        if (!pouch_) return;
        spent_[0] = true;
        const float lips = b.head && b.hand[0] ? Len(Local(b, 0) - V{0, -0.09f, -0.09f}) : 9.0f;
        if (pouch_ == 4 && (!shut_[0] || w.armed || lips > 0.24f)) { use_ = now + 0.15; pouch_ = 5; }
        if (!shut_[0] || (w.armed && !pouchGun_)) { pouch_ = 0; pouchGun_ = false; return; }
        if (pouch_ == 1 && b.hand[0] && Len(b.grip[0].p - from_) > 0.12f) pouch_ = 2;
        if (pouch_ == 1 && now - pouchAt_ > 0.45) { pouch_ = 3; tick[0] = true; said = "  held there: item wheel"; }
        if (pouch_ == 2 && lips < 0.13f) { pouch_ = 4; sipAt_ = now; sips_ = false; tick[0] = true; said = "  carried to the mouth: item wheel"; }
        if (pouch_ == 4 && now - sipAt_ > 0.5) { if (!sips_) { sips_ = tick[0] = true; said = "  A in the wheel: drink"; } o.buttons |= 0x1000; }
        o.items = pouch_ == 3 || pouch_ == 4;
    }
    int pouch_ = 0; bool sips_ = false, pouchGun_ = false; double pouchAt_ = 0, use_ = 0, sipAt_ = 0; V from_;
    // Both hands closed round the pod in front of the belly: compass, then D-pad down (that is how the game takes the BB), again until he has it. Open: back.
    bool Pod(const Body& b, VrRaw& r, double now, const World& w, bool empty, Add& o) {
        const bool goes = pod_ && w.bb && now - podAt_ < 5;  // he has it: the rest goes by itself, the hands may open
        if (!goes && (!shut_[0] || !shut_[1] || !b.head || !b.hand[0] || !b.hand[1])) { podAt_ = 0; pod_ = false; return false; }
        if (!pod_) {
            const At a = Place(b, 0), c = Place(b, 1); bool ok = empty && !w.armed && !w.tips && !w.unsteady && !w.guard && !spent_[0] && !spent_[1] && now >= fight_ && Len(b.grip[0].p - b.grip[1].p) < 0.24f;
            for (const At& x : {a, c}) ok = ok && x.up > -0.75f && x.up < -0.42f && x.ahead > 0.08f && x.ahead < 0.45f && std::fabs(x.out) < 0.22f;
            if (!ok) { podAt_ = 0; return false; }
            if (!podAt_) podAt_ = now;
            if (now - podAt_ < 0.4) return false;
            pod_ = true; podAt_ = now; tick[0] = tick[1] = true; said = "both hands round the pod: the BB";
        }
        const double t = now - podAt_;
        if (w.bb && !podHas_) { tick[0] = tick[1] = true; said = "  he has the BB"; }
        podHas_ = w.bb;
        o.buttons |= 0x0100; if (t > 0.5 && (w.bb || std::fmod(t - 0.5, 0.6) < 0.4)) o.buttons |= 0x0002;
        r.lt = r.rt = r.lg = r.rg = 0;
        if (w.bb && w.canLou && now - bbAt_ > 0.4 && std::fmod(now - bbAt_ - 0.4, 0.8) < 0.2) o.buttons |= 0x4000;  // Soothe Lou: off his chest
        return true;
    }
    double podAt_ = 0; bool pod_ = false, podHas_ = false;
    // FP68: the pod is off his chest and floats. A hand that closes at it has it: it goes with the hand, and up and down is the left stick the game soothes with.
    // Back at the chest and let go of: X, Stop Soothing. Let go of anywhere else it stays where it floats.
    void Soothe(const Body& b, VrRaw& r, double now, float dt, const World& w, Add& o) {
        pod_ = false; podAt_ = 0; int n = 0; float y = 0; bool chest = b.head;
        for (int h = 0; h < 2; ++h) {
            const bool had = lulls_[h]; lulls_[h] = b.hand[h] && shut_[h] && (had || w.nearPod[h]);
            if (lulls_[h] && !had) { tick[h] = true; mids_ = 0; said = h ? "the right hand has the pod" : "the left hand has the pod"; }
            if (!lulls_[h]) continue;
            ++n; y += b.grip[h].p.y; o.pod[h] = true; spent_[h] = true;
            const At a = Place(b, h); chest = chest && a.up > -0.80f && a.up < -0.35f && a.ahead < 0.24f && std::fabs(a.out) < 0.26f; if (a.ahead > 0.28f) lulled_ = true;
        }
        if (n) {
            y /= n; if (!mids_) { mids_ = now; lullY_ = y; } lullY_ += (y - lullY_) * (1 - std::exp(-dt / 1.2f));
            const float s = std::clamp((y - lullY_) / 0.06f, -1.0f, 1.0f); o.lull = true; o.mx = 0; o.my = std::fabs(s) < 0.3f ? 0.0f : s;
            const int way = s > 0.6f ? 1 : s < -0.6f ? -1 : 0; if (way && way != sway_) { sway_ = way; for (int h = 0; h < 2; ++h) tick[h] = tick[h] || lulls_[h]; if (way > 0) said = "soothing Lou"; }
            atChest_ = chest && lulled_;
        } else { if (atChest_) { back__ = now + 0.2; said = "the pod back on his chest"; } atChest_ = false; lulled_ = false; mids_ = 0; }
        if (now < back__) o.buttons |= 0x4000;
        r.lg = r.rg = r.lt = r.rt = 0;
    }
    bool lulls_[2] = {}, lulled_ = false, atChest_ = false; double mids_ = 0, back__ = 0; float lullY_ = 0; int sway_ = 0;
    // The open right hand held low behind the back, fingers backwards: the cargo list (the game's InventoryMenu function, 247).
    void List(const Body& b, const VrRaw& r, double now, const World& w) {
        const bool there = b.head && b.hand[1] && back[1] && !put_ && !w.armed && !w.holds[1] && !w.tips && r.rg < 0.35f && r.rt < 0.2f && Dot(b.grip[1].Turn({0, -1, 0}), Front(b)) < -0.6f;
        // The hand has to have gone there itself. The body's front is only known from the head: looking far round makes hands in front count as behind.
        const V at = b.grip[1].p; const double dt = now - trailAt_; trailAt_ = now;
        if (dt < 0 || dt > 0.5 || !b.hand[1]) trail_ = at; else trail_ = trail_ + (at - trail_) * (1 - std::exp(-float(dt) / 0.5f));
        if (!there) { listAt_ = 0; listed_ = false; return; }
        if (!listAt_) { listAt_ = now; listed_ = Len(at - trail_) < 0.08f; }
        if (!listed_ && now - listAt_ > 0.6) { listed_ = true; list_ = now + 0.15; tick[1] = true; said = "open hand behind the back: cargo list"; }
    }
    double listAt_ = 0, list_ = 0, trailAt_ = -1; bool listed_ = false; V trail_;
    // FP66: in a vehicle a hand that closes at its grip holds on; with one hand the wheel turns by its height, with two by both. Neither: the thumb steers, the hands are free.
    void Hold(const Body& b, VrRaw& r, const bool rise[2], const World& w, Add& o) {
        for (int h = 0; h < 2; ++h) {
            if (!shut_[h]) bar_[h] = false; else if ((rise[h] || (seat_[h] && !bar_[h])) && w.nearBar[h]) { seat_[h] = false; bar_[h] = tick[h] = true; said = h ? "right hand on the handlebar" : "left hand on the handlebar"; }
            o.bar[h] = bar_[h];
        }
        const bool two = bar_[0] && bar_[1]; const int one = bar_[0] == bar_[1] ? -1 : bar_[1] ? 1 : 0;
        if (two) { r.lg = r.rg = 1; oneWas_ = -1; Steer(b, r); return; }
        level_ = false; if (one < 0 || !b.hand[one]) { oneWas_ = -1; if (one < 0) turn_ = 0; return; }
        const float y = b.grip[one].p.y * (one ? -1.0f : 1.0f) / 0.25f; if (one != oneWas_) { oneWas_ = one; oneAt_ = y - turn_; }
        turn_ = std::clamp(y - oneAt_, -1.2f, 1.2f); if (std::sqrt(r.lx * r.lx + r.ly * r.ly) > 0.18f) return;
        r.lx = std::clamp(std::max(0.0f, std::fabs(turn_) - 0.12f) / 0.50f, 0.0f, 1.0f) * (turn_ < 0 ? -1.0f : 1.0f); r.ly = 0;
    }
    bool bar_[2] = {}; int oneWas_ = -1; float oneAt_ = 0;
    // FP71: the BTs' hands hold Sam and the game asks for its Action button again and again: arms thrown to and fro press it. One swing: a hand goes
    // 14 cm or more one way, seen from the head, at 0.7 m/s or faster, and turns back. Two within a second start it; it ends 0.7 s after the last.
    bool Struggle(const Body& b, double now, const World& w, Add& o) {
        if (w.gripped) had_ = now; else if (now - had_ > 1.5) { for (Shake& s : shake_) s = Shake{}; shakes_ = 0; shaking_ = -9; return false; }
        for (int h = 0; h < 2; ++h) {
            Shake& s = shake_[h]; if (!b.hand[h] || !b.head) { s = Shake{}; continue; }
            const V at = b.grip[h].p - b.eyes.p;
            if (!s.on) { s = Shake{true, at, at, now, now}; continue; }
            if (Len(at - s.from) > Len(s.top - s.from)) { s.top = at; s.topAt = now; }
            const float went = Len(s.top - s.from);
            if (Len(at - s.top) > 0.05f && went > 0.05f) {  // turned back
                const double took = std::max(0.01, s.topAt - s.since);
                if (went >= 0.14f && went / took >= 0.7) { shakes_ = now - shook_ < 1.0 ? shakes_ + 1 : 1; shook_ = now; tick[h] = true; if (shakes_ == 2) { shaking_ = shaking_ > now ? shaking_ : now; said = "arms thrown about in the BTs' hands: fighting free"; } if (shakes_ >= 2) till_ = now + 0.7; }
                s.from = s.top; s.since = s.topAt; s.top = at; s.topAt = now;
            } else if (now - s.topAt > 0.25) { s.from = s.top = at; s.since = s.topAt = now; }  // stands still: the next swing starts here
        }
        if (!w.gripped || now >= till_ || shakes_ < 2) return false;  // between two of the hands the count goes on, without the button
        if (std::fmod(now - shaking_, 0.2) < 0.1) o.buttons |= 0x4000;
        return true;
    }
    struct Shake { bool on = false; V from, top; double since = 0, topAt = 0; } shake_[2]; int shakes_ = 0; double had_ = -9, shook_ = -9, shaking_ = -9, till_ = -9;
    // An open raised hand that goes from side to side: hello, the game's own call (Shout).
    bool Wave(const Body& b, const VrRaw& r, double now, const World& w) {
        for (int h = 0; h < 2; ++h) {
            Waver& s = wave_[h]; const V up = b.grip[h].Turn({0, -1, 0});
            bool ok = b.head && b.hand[h] && !w.holds[h] && !(h && w.armed) && !w.tips && !w.touch && (h ? r.rg : r.lg) < 0.35f && (h ? r.rt : r.lt) < 0.2f && up.y > 0.35f && !AtEar(b, h, true);
            if (ok) { const At a = Place(b, h); ok = a.up > -0.30f && a.up < 0.45f && a.ahead > 0.05f && a.ahead < 0.80f; }
            if (!ok) { s = Waver{}; continue; }
            if (!s.on) { s.on = true; s.side = Cross(Front(b), {0, 1, 0}); s.at = now; s.way = 0; s.far_ = Dot(b.grip[h].p + up * 0.12f - b.eyes.p, s.side); }
            const float x = Dot(b.grip[h].p + up * 0.12f - b.eyes.p, s.side);
            if (now - s.at > 0.75) { s.n = 0; s.way = 0; s.far_ = x; s.at = now; }
            if (s.way ? (x - s.far_) * s.way > 0 : false) s.far_ = x;
            if (std::fabs(x - s.far_) > 0.075f) { s.way = x > s.far_ ? 1 : -1; s.far_ = x; if (now - s.at > 0.08) ++s.n; s.at = now; }
            if (s.n >= 3 && now - waved_ > 2.5) { s.n = 0; waved_ = now; tick[h] = true; said = "waving: hello"; return true; }
        }
        return false;
    }
    struct Waver { bool on = false; V side; float far_ = 0; int way = 0, n = 0; double at = 0; } wave_[2]; double waved_ = -9;
    // The open right hand on a terminal's plate, as Sam does it, or on anything else to Access: the game's button (X) is held until it opens. On the elevator's platform: B.
    void Touch(const Body& b, const VrRaw& r, double now, const World& w, Add& o) {
        if (!w.touch || w.armed || w.holds[1] || !b.hand[1] || r.rg > 0.35f || r.rt > 0.2f) { touchAt_ = 0; return; }
        if (!touchAt_) { touchAt_ = now; tick[1] = true; said = w.touch == 1 ? "right hand on the terminal" : w.touch == 3 ? "right hand on the platform" : "right hand laid on it"; }
        if (now - touchAt_ < (w.touch == 1 ? 0.15 : 0.35) || now - touchAt_ > 4.0) return;
        // The prompt goes away while X is held, and a short X is another action (it detaches a carrier): once begun, until the menu is there (a carrier's takes almost 3 s; another mode ends the press).
        if (w.touch == 3) o.buttons |= 0x2000; else if (w.touch == 2) { if (now >= x_ && laid_ != touchAt_) { laid_ = touchAt_; xFrom_ = now; x_ = now + 4.0; } } else { xFrom_ = std::min(xFrom_, now); x_ = now + 0.1; }
    }
    // FP81: chiral crystals, sandalweed and cryptobiotes: a hand reached down low (out to a side or ahead, or right down to the ground) closes while the game offers one,
    // and is pulled up or in. Its button (X) is held from the pull on: a tap does nothing, 0.4 s take it (measured 12-31), and held on it takes one after another out of a
    // nest, with the right and the left hand in turn. So: held as long as the hand stays closed and the game has more. Only begun on an offer: without one X is a punch.
    // Cryptobiotes run and fly away from a slow hand: the closing hand is the grab, no pull, and it need not be that low. FP83: one per grab, put away behind the back.
    // FP90 (user): near is enough, it comes to the hand like a magnet: no reaching right down to the ground any more. The hand only has to be held out a little, below the face.
    static bool Low(const Body& b, int h) { const V d = b.grip[h].p - b.eyes.p; const float out = std::sqrt(d.x * d.x + d.z * d.z); return (-d.y > 0.25f && (out > 0.40f || (out > 0.28f && Dot(d, Front(b)) > 0.12f))) || (-d.y > 0.35f && -d.y - b.up > 1.05f); }
    // FP90: the other hand has a cryptobiote or a plant and this one is at it: closed now it takes it over.
    bool Gives(const Body& b, const World& w, int k) const { const Grab& g = grab_[1 - k]; return g.on && !g.x && (g.bug || g.leaf) && !grab_[k].on && !w.holds[k] && !(k && w.armed) && b.hand[0] && b.hand[1] && Len(b.grip[0].p - b.grip[1].p) < 0.25f; }
    void Collect(const Body& b, const VrRaw& r, double now, const bool rise[2], const World& w, Add& o) {
        bool took = false; for (int k = 0; k < 2; ++k) if (w.collects >> k & 1) { took = took || now - takenAt_[k] > 0.35; takenAt_[k] = now; }  // the flags are away for a moment now and then
        if (w.collect) { offer_ = w.collect; offerAt_ = now; }  // the offer comes and goes while they move about
        for (int k = 0; k < 2; ++k) if (rise[k] && Gives(b, w, k)) {
            grab_[k] = grab_[1 - k]; grab_[k].loose = 0; grab_[1 - k] = Grab{}; spent_[k] = true; tick[0] = tick[1] = true; if (shut_[1 - k]) idle_[1 - k] = true; said = k ? "  from the left hand to the right" : "  from the right hand to the left";
        }
        for (int h = 0; h < 2; ++h) {
            Grab& g = grab_[h];
            if (!g.on) {
                if (!shut_[h] || spent_[h]) g.shut = -9;
                else if (rise[h] && b.head && b.hand[h] && !w.holds[h] && !(h && w.armed) && (!w.tips || w.collect) && !w.unsteady && !w.offer[h] && !back[h] && (h ? r.rt : r.lt) < 0.5f && Low(b, h)) g.shut = now;
                if (now - g.shut < 1.2 && now - offerAt_ < 0.4) { g = Grab{}; g.pull = g.bug = offer_ >= 2; g.eat = offer_ == 3; g.born = now; g.on = spent_[h] = tick[h] = true; g.eyes = b.eyes.p; g.far_ = Len(b.grip[h].p - g.eyes); said = h ? "right hand closed on it" : "left hand closed on it"; }
                continue;
            }
            if (shut_[h]) g.loose = 0; else if (!g.loose) g.loose = now;
            const bool near_ = (g.bug || g.leaf) && b.hand[0] && b.hand[1] && Len(b.grip[0].p - b.grip[1].p) < 0.25f;  // FP90: the other hand is at it: time to close that one
            if (w.holds[h] || w.unsteady || (!shut_[h] && !g.x && !(near_ && now - g.loose < 0.35))) { g = Grab{}; continue; }
            g.leaf = g.leaf || w.leaf[h];
            if (g.bug || g.leaf) {  // FP83 (user): plants and cryptobiotes stay in the hand and are put away behind the lower back: X there, that is when the game takes them. Crystals go to dust in the hand, below.
                //                     FP82: "Consume" instead of "Pick Up": in the fist until it is at the mouth, then X. Let go of 0.65 s after the game took it: held on, the next one is eaten too (1.2 s, measured)
                if (!g.x) {
                    if (now - g.born > 20) { g = Grab{}; continue; }
                    if (g.eat ? w.collect != 3 || !b.head || !b.hand[h] || Len(Local(b, h) - V{0, -0.09f, -0.09f}) > 0.15f : w.collect != (g.bug ? 2 : 1) || !w.low[h]) continue;
                    g.x = now; tick[h] = true; put_ = put_ || (h && !g.eat); said = g.eat ? "  at the mouth: eat" : "  behind the back: put away";
                }
                if (took && !g.n) { g.n = 1; g.live = now; tick[h] = true; if (!g.bug) kept__[h] = now + 1.0; said = g.eat ? "  eaten" : "  collected"; }
                if (now - (g.n ? g.live : g.x) > (g.n ? 1.0 : 2.0)) { if (!g.n) said = "  not taken"; g = Grab{}; pulled__ = now; continue; }
                if (!g.n || now - g.live < 0.65) o.buttons |= 0x4000;
                continue;
            }
            if (w.collect == 3) { g = Grab{}; pulled__ = now; continue; }  // from now on X eats them: not without the mouth
            if (!g.pull && b.hand[h]) { const float d = Len(b.grip[h].p - g.eyes); g.far_ = std::max(g.far_, d); g.pull = g.far_ - d > 0.07f; }
            g.pull = g.pull || now - g.born > 0.6;  // FP90: no pull needed, it is in the hand by then
            if (!g.pull) continue;
            if (!g.x) { if (!w.collect || now - g.born < 0.12) continue; g.x = g.live = g.press = now; said = "  collect"; }  // by then it is known whether it is a plant
            if (w.collect || w.collects) g.live = now;
            if (took) { if (!g.bug) kept__[h] = now + 1.0; ++g.n; tick[h] = true; said = "  collected"; }
            if (now - g.live > 1.0 || now - g.x > 20 || (!shut_[h] && (g.n || now - g.x > 1.2))) { if (!g.n) said = "  nothing collected"; g = Grab{}; pulled__ = now; continue; }
            if (!g.n && w.collect == 1 && now - g.press > 1.3 && g.tries < 3) { ++g.tries; g.press = now + 0.15; }  // FP90: held for 3 s and nothing taken (user's log 01-01): pressed once more
            if (now >= g.press) o.buttons |= 0x4000;
        }
        for (int h = 0; h < 2; ++h) { if (wasOn_[h] && !grab_[h].on && shut_[h]) idle_[h] = true; wasOn_[h] = grab_[h].on; }
        for (int h = 0; h < 2; ++h) o.has |= (grab_[h].on ? grab_[h].bug ? 16 : 1 : 0) << h | (now < kept__[h] ? 4 : 0) << h | (grab_[h].on && grab_[h].x && (grab_[h].bug || grab_[h].leaf) ? grab_[h].eat ? 256 : 64 : 0) << h;
        if (!w.low[1]) put_ = false;
    }
    bool Grabs(double now) const { return grab_[0].on || grab_[1].on || now - pulled__ < 0.4; }  // the pull is no blow and no jump
    int offer_ = 0; double offerAt_ = -9; bool wasOn_[2] = {};
    struct Grab { double loose = 0, press = 0; int tries = 0; bool on = false, pull = false, bug = false, eat = false, leaf = false; V eyes; float far_ = 0; int n = 0; double born = 0, shut = -9, x = 0, live = 0; } grab_[2]; double takenAt_[2] = {-9, -9}; double pulled__ = -9, kept__[2] = {-9, -9}; bool put_ = false;  // put_: the right hand has just put something away there: opened, it does not ask for the cargo list
    // FP86: glasses and hat are taken off by closing the hand on them with its own button held (A right, X left; the user wants the button as a modifier only), and put away behind the back on the left; from
    // there they come back the same way. Let go of (the grip opens) anywhere else they are where they came from. The hood: closed on behind the neck and up over the head = up, from the head back = down.
    static bool LeftBack(const Body& b, int h) {
        if (!b.head || !b.hand[h]) return false;
        const V d = b.grip[h].p - b.eyes.p, f = b.turned ? V{std::sin(b.torso), 0, -std::cos(b.torso)} : Front(b); if (Len(f) < 0.5f) return false;
        const float ahead = Dot(d, f), left = -Dot(d, Cross(f, {0, 1, 0}));
        return ahead < -0.14f && ahead > -0.75f && left > -0.12f && left < 0.55f && d.y < -0.25f && d.y > -1.0f;
    }
    void Unwear() { gear_[0] = gear_[1] = Gear{}; key_[0] = key_[1] = true; mod_[0] = mod_[1] = false; }  // a button held meanwhile is no new press
    void Wear(Body& b, VrRaw& r, double now, bool rise[2], const World& w, Add& o) {
        for (int h = 0; h < 2; ++h) {
            bool& key = (h == 1) != lefty ? r.a : r.x; Gear& g = gear_[h]; const bool down = key, press = down && !key_[h]; key_[h] = down;
            const V at = Local(b, h); const bool seen = at.x < 8;
            const float eyes = Len(at - V{0, -0.03f, -0.08f}), top = Len(at - V{0, 0.16f, 0.03f});
            if (LeftBack(b, h)) { if (g.what && g.what <= 3 && now - behind_[h] > 0.35) tick[h] = true; behind_[h] = now; }
            const bool behind = now - behind_[h] < 0.35;  // the headset loses the controller there
            if (!down) mod_[h] = false;
            if (!g.what) {
                if (mod_[h]) key = false;  // pressed at one of them it is the modifier until it is let go, the game never sees it
                if (!(press || (down && rise[h])) || spent_[h] || !(w.gear & 8) || w.holds[h] || (h && w.armed) || w.unsteady || w.bb || w.lou || ear_[1].held || (seen && ear_[h].at)) continue;
                const bool up = (w.gear & 4) != 0, hat = (w.gear & 2) != 0;
                if (behind) { if (w.gear & 16) g.what = 3; }
                else if ((w.gear & 1) && eyes < 0.20f && (eyes <= top || !(hat || up))) g.what = 1;
                else if (up && top < 0.27f && at.y > 0.02f) g.what = 5;
                else if (hat && !up && top < 0.24f) g.what = 2;
                else if (!up && at.z > 0.07f && at.z < 0.42f && std::fabs(at.x) < 0.28f && at.y > -0.45f && at.y < 0.03f) g.what = 4;
                if (!g.what) continue;
                key = false; mod_[h] = true; if (!rise[h]) { g = Gear{}; continue; }
                spent_[h] = true; rise[h] = false; g.from = at; tick[h] = true; static const char* const kSay[5] = {"hand takes the glasses", "hand takes the hat", "hand takes what was behind the back", "hand at the hood behind the neck", "hand at the hood on the head"}; said = kSay[g.what - 1];
            }
            if (down) mod_[h] = true;
            key = false;
            if (!shut_[h]) {
                if (g.what <= 3) {
                    const bool face = seen && std::min(eyes, top) < 0.30f; laid[h] = g.what == 3 ? (face ? 1 : 2) : behind ? 2 : 1; tick[h] = true;
                    said = laid[h] == 2 ? "  behind the back: put away" : g.what == 3 ? "  put on" : "  back where it was";
                }
                g = Gear{}; continue;
            }
            if (g.what == 4 && seen && at.y > -0.02f && at.y - g.from.y > 0.10f) { hood = 1; g.what = 6; tick[h] = true; said = "  hood pulled up"; }
            if (g.what == 5 && seen && at.z > 0.10f && at.y < 0.08f && Len(at - g.from) > 0.12f) { hood = 2; g.what = 6; tick[h] = true; said = "  hood pulled down"; }
            if (g.what <= 3) o.wear[h] = g.what;
            b.hand[h] = false; (h ? r.rg : r.lg) = 0;  // no other move with this hand meanwhile
        }
    }
    struct Gear { int what = 0; V from; } gear_[2]; bool key_[2] = {}, mod_[2] = {}; double behind_[2] = {-9, -9};  // what: 4 hood up, 5 hood down, 6 done, until the hand opens
    // In a private room: the right hand held out to a thing and closed takes it: 292 to 295 are Y, X, A and B there.
    void Room(const Body& b, VrRaw& r, double now, const bool rise[2], const World& w, Add& o) {
        if (rise[1] && w.room && !w.armed && !w.holds[1] && b.head && b.hand[1] && Place(b, 1).ahead > 0.36f) { static const uint16_t kB[4] = {0x8000, 0x4000, 0x1000, 0x2000}; roomB_ = w.room >= 292 && w.room <= 295 ? kB[w.room - 292] : uint16_t(0); room_ = now + 0.2; took_ = spent_[1] = tick[1] = true; said = "hand held out and closed: takes it"; }
        if (!shut_[1]) took_ = false;
        if (took_) r.rg = 0;
        if (now < room_) o.buttons |= roomB_;
    }
    double ride_ = -9, room_ = -9; bool seat_[2] = {}, took_ = false; uint16_t roomB_ = 0;
    double touchAt_ = 0, laid_ = -1;
    // Both hands on the handlebars: pushed forward and kept there = the vehicle's Booster (272); jerked up together = its Jump (273).
    void Bars(const Body& b, double now, float dt, Add& o) {
        if (!level_) { bars_ = boost_ = false; o.hop = now < hop_; return; }
        float ahead[2], up[2];
        for (int h = 0; h < 2; ++h) { ahead[h] = Place(b, h).ahead; up[h] = b.grip[h].p.y; }
        if (!bars_) { bars_ = true; for (int h = 0; h < 2; ++h) { barAt_[h] = ahead[h]; barUp_[h] = up[h]; barRise_[h] = 0; } }
        const float a = std::min(ahead[0] - barAt_[0], ahead[1] - barAt_[1]);
        const bool was = boost_; boost_ = a > (boost_ ? 0.05f : 0.11f);
        if (boost_ && !was) { tick[0] = tick[1] = true; said = "handlebars pushed forward: boost"; }
        for (int h = 0; h < 2; ++h) {
            if (dt > 0.0005f) barRise_[h] += (std::clamp((up[h] - barUp_[h]) / dt, -4.0f, 4.0f) - barRise_[h]) * std::min(1.0f, dt / 0.04f);
            barUp_[h] = up[h];
        }
        if (now > hop_ + 0.8 && std::min(barRise_[0], barRise_[1]) > 0.9f) { hop_ = now + 0.15; tick[0] = tick[1] = true; said = "handlebars jerked up: jump"; }
        o.boost = boost_; o.hop = now < hop_; if (o.hop) o.buttons |= 0x1000;  // function 273 alone lifts nothing, the game's own button does (measured 12-29)
    }
    bool bars_ = false, boost_ = false; float barAt_[2] = {}, barUp_[2] = {}, barRise_[2] = {}; double hop_ = 0;
    // A throw: the closed right hand goes back beside the head (that aims, by the head), then swings forward (that throws). No shot while it is back.
    void Throw(const Body& b, VrRaw& r, double now, const World& w, Add& o) {
        const bool shut = r.rg > 0.5f || r.rt > 0.5f;
        kept_ = !w.holds[1] && (w.armed || (kept_ && (shut || wound_ || thrown_)));  // the trigger pulled without aiming takes his hand to the strap: it is still the hand with the grenade (12-29)
        if (!kept_ || !b.head || !b.hand[1] || !h_[1].have) { windAt_ = thrown_ = 0; wound_ = false; return; }
        const At a = Place(b, 1); const bool behind = shut && !spent_[1] && a.ahead < -0.16f && a.up > -0.25f && a.up < 0.40f;
        if (!behind && !wound_) windAt_ = 0; else if (!windAt_) windAt_ = now;
        if (behind && !wound_ && !thrown_ && now - windAt_ > 0.12) { wound_ = true; tick[1] = true; said = "hand back over the shoulder with the weapon: ready to throw"; }
        if (wound_ && !shut) wound_ = false;
        if (wound_ && Dot(h_[1].v, Front(b)) > 2.2f) { wound_ = false; thrown_ = std::max(now, pulled_ + 1.5); tick[1] = flung = true; said = thrown_ > now ? "swung forward: throw, as soon as the game is over the early trigger" : "swung forward: throw"; }
        if (behind || wound_ || thrown_) { r.rg = r.rt = 0; }
        if (wound_ || (thrown_ && now - thrown_ < 0.5)) { o.lt = 1; o.look = true; }
        if (thrown_ && now >= thrown_ && now - thrown_ < 0.18) o.rt = 1;
        if (thrown_ && !shut && now - thrown_ > 0.5) thrown_ = 0;
    }
    double windAt_ = 0, thrown_ = 0, pulled_ = -9; bool wound_ = false, calm_ = false, offered_ = false, kept_ = false;
    // FP74: the container repair spray. The right trigger alone sprays; where the hand points it says which way: ahead, or over the shoulder / back at himself = the
    // load on his back. The game has that on X while L2 is held and goes back to ahead when L2 is let go; its prompt tells how it stands (w.sprayTo: 1 ahead, 2 back).
    static bool SprayBack(const Body& b, bool was) {
        if (!b.head || !b.hand[1]) return was;
        const At a = Place(b, 1); const V n = b.grip[1].Turn({0, -0.5f, -0.866f}); const float m = was ? 0.06f : 0;
        return a.ahead < 0.0f + m || (a.up > -0.28f - m && a.ahead < 0.14f + m) || Dot(n, Front(b)) < -0.35f + 2 * m;
    }
    bool Spray(const Body& b, VrRaw& r, double now, const World& w, Add& o) {
        const bool pull = w.spray && !w.holds[1] && r.rt > (pulls_ ? 0.25f : 0.45f);
        if (!pull) { if (pulls_) sprayTill_ = now + 0.25; pulls_ = fires_ = false; tries_ = 0; if (!w.spray || now >= sprayTill_) { if (r.lt < 0.25f) sprays_ = 0; return false; } o.lt = 1; o.noGrab = true; r.rt = r.rg = 0; return true; }
        if (!pulls_) { pulls_ = true; sprayBack_ = SprayBack(b, false); }
        else sprayBack_ = SprayBack(b, sprayBack_);
        const int want = sprayBack_ ? 2 : 1;
        r.rt = r.rg = 0; r.lt = 1; o.lt = 1; o.noGrab = true;  // L2 and R2 are also his hands: a package at his feet would be picked up (seen 12-30)
        if (fires_ && want != sprays_) { fires_ = false; tries_ = 0; turnAt_ = now; }  // the hand went over: stop, the prompt comes back, X
        if (!fires_ && w.sprayTo && now - turnAt_ > 0.35) {
            if (w.sprayTo == want || tries_ >= 3) { fires_ = true; sprays_ = want; tick[1] = true; said = want == 2 ? "spray over the load on his back" : "spray ahead"; }
            else { ++tries_; turnAt_ = now; }
        }
        if (now - turnAt_ < 0.10 && tries_) o.buttons |= 0x4000;
        if (fires_) o.rt = 1;
        return true;
    }
    bool pulls_ = false, fires_ = false, sprayBack_ = false; int sprays_ = 0, tries_ = 0; double turnAt_ = -9, sprayTill_ = -9;
    // FP73: a ladder or an anchor held out with L2: the right hand pushed sharply down puts it there (R2). From the beginning of the push the aim stays as it was.
    void Plant(const Body& b, const VrRaw& r, double now, const World& w, Add& o) {
        if (now < planted_) { o.lt = 1; if (now < planted_ - 0.30) o.rt = 1; o.still = true; return; }
        if (!w.plant || r.lt < 0.5f || !b.head || !b.hand[1] || !h_[1].have) { heldOut_ = 0; push_ = 0; return; }
        if (!heldOut_) heldOut_ = now;
        const V& v = h_[1].v; const bool down = v.y < -0.5f && -v.y > 0.7f * Len(v);
        if (!down) { push_ = 0; return; }
        if (push_ <= 0) { push_ = 0.0001f; pushY_ = h_[1].at.y; }
        push_ = std::max(push_, pushY_ - h_[1].at.y); o.still = true;
        if (now - heldOut_ > 0.4 && now > planted_ + 0.7 && v.y < -1.3f && push_ > 0.12f) { planted_ = now + 0.48; push_ = 0; tick[1] = true; said = "hand pushed down: put it there"; }
    }
    double heldOut_ = 0, planted_ = -9; float push_ = 0, pushY_ = 0;
    // In a fight the head goes quickly to one side: jump that way, which is the game's dodge.
    void Dodge(const Body& b, const VrRaw& r, double now, bool may, float dt, Add& o) {
        if (b.head) {
            const V p{b.eyes.p.x, 0, b.eyes.p.z};
            if (!leaned_ || now - leaned_ > 0.3) mid_ = p;
            leaned_ = now; const V d = p - mid_, f = Front(b), side = Cross(f, {0, 1, 0});
            if (may && now > next_ && Len(d) > 0.17f && Dot(d, f) < 0.6f * Len(d) && std::sqrt(r.lx * r.lx + r.ly * r.ly) < 0.3f) { const float l = Len(d); mx_ = Dot(d, side) / l; my_ = Dot(d, f) / l; next_ = now + 1.0; dodge_ = now + 0.25; a_ = now + 0.12; tick[0] = tick[1] = true; said = "head to the side: dodge"; }
            mid_ = mid_ + d * std::min(1.0f, dt / 0.35f);
        }
        if (now < dodge_) { o.dodge = true; o.mx = mx_; o.my = my_; }
    }
    V mid_; double leaned_ = 0, next_ = 0, dodge_ = 0; float mx_ = 0, my_ = 0;
    // The left finger on the right wrist, where our display is: the cuff links (Start), so map, cargo and mail.
    void Tap(const Body& b, const VrRaw& r, double now, const World& w) {
        if (w.armed || !b.head || !b.hand[0] || !b.hand[1]) { touch_ = 0; away_ = false; return; }
        const V out = b.grip[1].Turn({1, 0, 0}), wrist = b.grip[1].p + out * 0.05f + b.grip[1].Turn({0, 1, 0}) * 0.03f, tip = b.grip[0].p + b.grip[0].Turn({0, -0.10f, -0.03f}), to = b.eyes.p - wrist;
        const float gap = Len(tip - wrist);
        if (gap >= 0.14f) away_ = true;
        if (!away_ || gap > 0.075f || Dot(out, to) < 0.5f * Len(to) || r.lg > 0.35f || r.rg > 0.35f || r.lt > 0.2f || r.rt > 0.2f) { touch_ = 0; return; }
        if (!touch_) touch_ = now;
        if (now - touch_ >= 0.1) { away_ = false; touch_ = 0; start_ = now + 0.15; tick[0] = tick[1] = true; said = "finger on the right wrist: cuff links"; }
    }
    // Sam has the BB in his arms: both hands rocked up and down press R2 once a rock (the game's setting for soothing must be R2).
    double bbAt_ = 0; bool lou_ = false;
    bool steady_ = false, jumped_ = false, sign_[2] = {}; double x_ = 0, xFrom_ = 0, a_ = 0, l3_ = 0, back_ = 0, quiet_ = 0, fight_ = 0, liked_ = -9, hit_ = -9;
    int side_ = 0, swings_ = 0; double turned_ = 0; float far_ = 0;
    // Where a hand goes, from the head (so walking and turning with the stick are nothing). Metres and seconds.
    void Path(const Body& b, int h, float dt, double now) {
        Hand& s = h_[h];
        if (!b.head || !b.hand[h]) { s.have = false; s.way = s.ahead = 0; return; }
        const V at = b.grip[h].p - b.eyes.p;
        if (s.have && dt > 0.001f) {
            const V v = (at - s.at) * (1 / dt); s.v = s.v + (v - s.v) * std::min(1.0f, dt / 0.03f);
            const float speed = Len(s.v), on = Dot(s.v, Front(b));
            s.way = speed > 1.2f && speed < 20 ? s.way + Len(at - s.at) : 0;
            s.ahead = on > 0.9f ? s.ahead + Dot(at - s.at, Front(b)) : 0;
        } else s.v = V{};
        s.at = at; s.have = true;
        if (at.y < -0.50f) s.low = now;
    }
    bool belt_[2] = {}, idle_[2] = {}, carried_[2] = {}; double beltAt_[2] = {}, strapAt_[2] = {};  // idle_: still closed, but what it was used for is over
    static bool AtStrap(const Body& b, int h) {
        if (!b.head || !b.hand[h]) return false;
        V f = b.turned ? V{std::sin(b.torso), 0, -std::cos(b.torso)} : Front(b); if (Len(f) < 0.5f) return false;
        const V d = b.grip[h].p - b.eyes.p; const float out = Dot(d, Cross(f, {0, 1, 0})) * (h ? 1.f : -1.f), ahead = Dot(d, f), up = d.y + b.drop;
        return out >= 0.03f && out <= 0.27f && ahead >= -0.06f && ahead <= 0.27f && up >= -0.24f && up <= 0.10f;
    }
    static bool NearGun(const Body& b) {
        if (!b.hand[0] || !b.hand[1]) return false;
        const V d = b.grip[0].p - b.grip[1].p, a = b.grip[1].Turn({0, -0.5f, -0.866f}); const float along = Dot(d, a);
        return along > -0.05f && along < 0.75f && Len(d - a * along) < 0.30f;
    }
    void Punch(const Body& b, const VrRaw& r, double now) {
        for (int h = 0; h < 2; ++h) {
            Hand& s = h_[h]; const bool fist = (h ? r.rg : r.lg) > 0.6f && (h ? r.rt : r.lt) > 0.5f && !spent_[h];
            if (!fist) { s.fist = 0; continue; }
            if (!s.fist) s.fist = now;
            if (now - s.fist < 0.05 || now < s.next || now < x_ || !s.have) continue;
            if (Dot(s.v, Front(b)) > 1.7f && s.ahead > 0.20f && s.at.y > -0.60f && s.at.y < 0.25f) {
                s.next = now + 0.45; quiet_ = now + 0.30; fight_ = now + 2.5; xFrom_ = now + 0.03; x_ = now + 0.15; tick[h] = true; said = h ? "punch, right" : "punch, left";
            }
        }
    }
    // A package swung hard: the game's own swing (X). Let go of in it: held until the game's swing is at its height, then it flies.
    void Swing(int h, float grip, float trigger, const World& w, double now) {
        Hand& s = h_[h]; const bool closed = std::max(grip, trigger) > 0.4f;
        if (!w.holds[h]) { s.keep = 0; s.swung = -9; s.fast = s.shut = false; return; }
        if (w.toss) {  // FP84: it leaves the hand when the hand opens, as fast as the hand is. Only a swing that stays closed is the game's own blow with it
            if (s.shut && !closed && !w.over[h]) let[h] = true;
            s.shut = closed; if (!s.have) return;
            const bool quick = s.way >= 0.40f && Len(s.v) >= 3.5f;
            if (quick && !s.fast && now >= s.next) { s.next = now + 0.9; s.swung = now; }
            s.fast = quick;
            if (!closed) s.swung = -9;
            else if (s.swung > 0 && now - s.swung >= 0.25) { s.swung = -9; xFrom_ = now; x_ = now + 0.12; tick[h] = true; said = h ? "swing with the package, right" : "swing with the package, left"; }
            return;
        }
        if (!s.have) return;
        const bool fast = s.way >= 0.40f && Len(s.v) >= 3.5f;
        if (fast && !s.fast && now >= s.next) { s.next = now + 0.9; s.swung = now; xFrom_ = now; x_ = now + 0.12; tick[h] = true; said = h ? "swing with the package, right" : "swing with the package, left"; }
        s.fast = fast;
        if (!closed && now - s.swung < 0.35 && !s.keep) { s.keep = s.swung + 0.40; said = "let go in the swing: throw"; }
    }
    void Jump(const Body& b, double now, bool may) {
        const bool both = h_[0].have && h_[1].have, up = both && h_[0].at.y > 0.05f && h_[1].at.y > 0.05f;
        if (!up && both && h_[0].at.y < -0.1f && h_[1].at.y < -0.1f) jumped_ = false;
        if (up && may && !jumped_ && now - h_[0].low < 0.35 && now - h_[1].low < 0.35) { jumped_ = true; a_ = now + 0.15; tick[0] = tick[1] = true; said = "both arms up: jump"; }
        (void)b;
    }
    // The hands go forward and up against each other, as in a run: three strokes in a row press the stick for him, once.
    void Run(const Body& b, double now, bool may) {
        if (!may || !h_[0].have || !h_[1].have || now - turned_ > 0.9) { swings_ = 0; far_ = 0; turned_ = now; side_ = 0; if (!may) { l3_ = 0; return; } if (!h_[0].have || !h_[1].have) return; }
        const V f = Front(b); const float apart = 0.7071f * (Dot(h_[1].at - h_[0].at, f) + h_[1].at.y - h_[0].at.y);
        const bool low = std::min(h_[0].at.y, h_[1].at.y) < -0.35f && std::max(h_[0].at.y, h_[1].at.y) < -0.05f && std::max(h_[0].at.y, h_[1].at.y) > -0.50f;  // the one in front comes up on a bent elbow
        const int side = apart > 0.20f ? 1 : apart < -0.20f ? -1 : 0;
        if (side && side != side_ && low) { const double took = now - turned_; if (side_ && took > 0.12) ++swings_; side_ = side; turned_ = now; }
        if (swings_ >= 3) { if (now >= l3_) said = "arms swing: run"; l3_ = now + 0.9; swings_ = 2; }  // held: sprint is a hold in this game, each stroke keeps it
    }
    // A closed hand held out with its thumb up.
    bool Thumb(const Body& b, const VrRaw& r, double now, const World& w) {
        for (int h = 0; h < 2; ++h) {
            Hand& s = h_[h]; bool ok = b.head && b.hand[h] && thumbOff[h] && !grab_[h].on && !w.holds[h] && !(w.armed && (h || steady_ || cock_ || out_ || NearGun(b))) && !shut_[1 - h] && !w.tips && (h ? r.rg : r.lg) >= 0.7f && b.grip[h].Turn({0, 0, -1}).y >= 0.8f;
            if (ok) { const At a = Place(b, h); ok = a.up >= -0.45f && a.up <= 0.15f && a.ahead >= 0.22f && a.ahead <= 0.80f && !(a.up <= -0.12f && a.ahead <= 0.29f && a.out >= 0.06f && a.out <= 0.34f); }
            sign_[h] = ok; if (ok && s.thumb) spent_[h] = true;
            if (!ok) { s.up = 0; s.thumb = false; continue; }
            if (!s.up || Len(b.grip[h].p - s.rest) > 0.06f) { s.up = now; s.rest = b.grip[h].p; }
            if (s.thumb || now - s.up < 0.35 || now - liked_ < 1.0) continue;
            s.thumb = true; liked_ = now; tick[h] = true; said = "thumb up: like"; return true;
        }
        return false;
    }
};
}
namespace ds2 {
// FP73: an open wheel is picked from with the right hand: where it rests in front of him is the middle, from there it goes towards the item. The stick wins.
struct Pointer {
    bool on = false, out = false, tick = false; int sector = -1;
    void Step(bool open, const Body& b, double now, VrPad& o) {
        const float dt = float(std::clamp(now - last_, 0.0, 0.1)); last_ = now;
        if (!open || !b.head || !b.hand[1]) { on = out = thumb_ = false; sector = -1; calm_ = 0; have_ = false; return; }
        thumb_ = thumb_ || o.rx * o.rx + o.ry * o.ry > 0.09f; if (thumb_) return;  // picked with the stick: a hand that drifts changes nothing any more
        const V at = b.grip[1].p - b.eyes.p; V f = b.eyes.Turn({0, 0, -1}); f.y = 0; const float l = Len(f); if (l < 0.2f) return; f = f * (1 / l);
        const float speed = have_ && dt > 0.001f ? Len(at - was_) / dt : 9; was_ = at; have_ = true;
        if (!on) {  // the hand may come from behind his back
            calm_ = speed < 0.25f && Dot(at, f) > 0.12f ? calm_ + dt : 0;
            if (calm_ < 0.12f) return;
            on = true; mid_ = at; front_ = f;
        }
        const V d = at - mid_; const float x = Dot(d, Cross(front_, {0, 1, 0})), y = d.y, m = std::sqrt(x * x + y * y);
        out = m > (out ? 0.035f : 0.055f);
        if (!out) return;
        o.rx = x / m; o.ry = y / m;
        const int s = int(std::floor(std::atan2(y, x) / 0.7854f + 0.5f)) & 7; if (s != sector) { tick = true; sector = s; }
    }
private:
    V mid_, was_, front_; float calm_ = 0; bool have_ = false, thumb_ = false; double last_ = 0;
};
// The hand that opened the wheel behind his back may come forward to pick: its grip is the wheel's until it opens, no other move gets it.
static inline Add WheelGrip(const VrPadMap& map, const VrRaw& raw, VrRaw& r, const Add& a) {
    bool any = false; for (int h = 0; h < 2; ++h) if (map.Racked(h)) { any = true; (h ? r.rg : r.lg) = h ? raw.rg : raw.lg; }
    return any ? Add{} : a;
}
static inline VrPad Join(VrPad o, const Add& a) {
    o.buttons |= a.buttons;
    if ((a.strap && o.lt < 0.25f) || a.fist) o.gripOnly = true;
    o.lt = std::max(o.lt, a.lt); o.rt = std::max(o.rt, a.rt);
    if (a.steady) { o.lt = 1; o.gripOnly = false; }
    if (a.dodge || a.lull) { o.lx = a.mx; o.ly = a.my; }
    return o;
}
}
