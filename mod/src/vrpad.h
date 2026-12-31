// VR controllers as the game's pad (personal test version on top of Death Stranding VR by scubasteve2365, MIT licence).
// The button layout and how it goes into an Xbox pad's state, without OpenXR or game code (test/fp_pad_test.cpp).
//   A B X Y, sticks, stick clicks and triggers as on an Xbox pad
//   playing in first person: the grips are LT and RT (L2, R2) as well, Sam's hands; right stick up is RB (R1), down is LB (L1)
//   anywhere else (menus, third person): right grip RB, left grip LB
//   LB held, then the left stick pushed: the D-pad, for as long as the stick stays pushed (the right stick picks from a wheel)
//   playing, a hand behind the lower back: its grip is the D-pad to the right, short = last tool or weapon, held = the wheel
//   hanging on a zipline: as in menus, and right stick down with the left stick pushed is the D-pad there too
//   at a terminal: the left stick is the D-pad by itself (the game's lists there know no stick), the grips LB and RB at once, the left stick pressed in and pushed moves the map
//   menu button: a short press is Start (Options), held is Back (the touch pad)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>

struct VrRaw { float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0, lg = 0, rg = 0; bool a = false, b = false, x = false, y = false, menu = false, l3 = false, r3 = false; };
struct VrPad { uint16_t buttons = 0; float lt = 0, rt = 0, lx = 0, ly = 0, rx = 0, ry = 0; bool gripOnly = false; };  // gripOnly: LT comes from the grip, not from the trigger
struct VrPadMap {
    bool up = false, down = false, rest = true, gl = false, gr = false;  // rest: the right stick was let go since the wheel
    bool lg = false, rg = false, free_ = false, menuWas = false, menuLong = false;
    uint16_t dpad = 0;
    double lgAt = 0, menuAt = 0, lbTap = 0, startTap = 0, drawTap = 0;
    bool items = false;  // in: the item wheel is asked for (a hand held at the left hip): D-pad left, the right stick picks
    bool back[2] = {}; int drew[2] = {};  // in: the hand is behind the lower back; out: 1 the last tool or weapon asked for there, 2 the wheel
    bool over[2] = {}, holds[2] = {}, asked[2] = {};  // in: the hand is over the shoulder with a package, holds one; out: it was let go there
    bool Racked(int h) const { return draw[h] == 2; }  // that hand opened the wheel behind the back and holds it open
    bool Wheel() const { return picking; }  // a wheel is open on foot
    VrPad Step(VrRaw r, double now, int mode = 0) {  // 0 menus, third person; 1 first person; 2 Sam hangs on something (zipline); 4 a terminal
        if (mode == 4) return Terminal(r, now);
        const bool play = mode == 1, hang = mode == 2;
        VrPad o; const double lbWait = mode == 0 ? 0.45 : kLbWait;  // menus: more time to push the stick for the D-pad before LB turns the page
        const float side = std::fabs(r.rx);
        if (!play || r.ry > -0.5f) kept = false;  // LB stays with the D-pad for as long as the right stick is held down
        if (std::fabs(r.ry) < 0.3f && side < 0.3f) rest = true;
        up = play && rest && !dpad && !wheel && (up ? r.ry > 0.5f : r.ry > 0.8f && side < 0.5f); down = (play || hang) && rest && !dpad && !wheel && (down ? r.ry < -0.5f : r.ry < -0.8f && side < 0.5f);
        gl = r.lg > (gl ? 0.4f : 0.6f); gr = r.rg > (gr ? 0.4f : 0.6f);
        wheel = play && items && !dpad;
        bool g[2] = {gl, gr};
        for (int h = 0; h < 2; ++h) {  // behind the lower back: D-pad right, short = the last tool or weapon, held = the wheel. That grip is no L2, R2 then
            const bool rise = g[h] && !grip[h]; grip[h] = g[h];
            if (!play) { draw[h] = 0; continue; }
            if (rise && back[h] && !holds[h] && !dpad) { draw[h] = 1; drawAt[h] = now; }
            if (draw[h] == 1) {
                if (!g[h] || !back[h]) { drawTap = now + 0.12; drew[h] = 1; draw[h] = 3; }  // let go, or pulled out with it
                else if (now - drawAt[h] >= kWheelWait) { draw[h] = 2; drew[h] = 2; }
            }
            if (!g[h]) draw[h] = 0;
            if (draw[h]) g[h] = false;
            wheel = wheel || draw[h] == 2;
        }
        if (play) {
            o.gripOnly = g[0] && r.lt < 0.25f;
            if (g[0]) r.lt = 1;
            if (g[1]) r.rt = 1;
            for (int h = 0; h < 2; ++h) {
                float& t = h ? r.rt : r.lt; const bool on = t > 0.25f;
                if (had[h] && !on && over[h] && holds[h]) { keep[h] = now + 2.0; asked[h] = true; }
                had[h] = on; if (!holds[h]) keep[h] = 0;
                if (now < keep[h]) { t = 1; if (h == 0) o.gripOnly = true; }
            }
            r.lg = down ? 1.0f : 0.0f; r.rg = up ? 1.0f : 0.0f;
        } else for (int h = 0; h < 2; ++h) { had[h] = false; keep[h] = 0; }
        const bool byStick = hang && down && r.lg < 0.4f;  // there the right stick down only makes the left one a D-pad, it is no LB
        if (byStick) r.lg = 1;
        o.lt = r.lt < 0.05f ? 0 : r.lt; o.rt = r.rt < 0.05f ? 0 : r.rt; o.lx = r.lx; o.ly = r.ly; o.rx = r.rx; o.ry = r.ry;
        if (r.a) o.buttons |= 0x1000;
        if (r.b) o.buttons |= 0x2000;
        if (r.x) o.buttons |= 0x4000;
        if (r.y) o.buttons |= 0x8000;
        if (r.l3) o.buttons |= 0x0040;
        if (r.r3) o.buttons |= 0x0080;
        rg = r.rg > (rg ? 0.4f : 0.6f);
        if (rg) o.buttons |= 0x0200;
        const float m = std::sqrt(r.lx * r.lx + r.ly * r.ly);
        const bool was = lg; lg = r.lg > (lg ? 0.4f : 0.6f);
        if (lg && !was) { lgAt = now; free_ = m < 0.3f; used = false; quiet = byStick; }  // pressed while walking: only LB
        if (!lg && was && free_ && !used && !quiet && now - lgAt < lbWait) lbTap = now + 0.12;
        if (dpad && m < 0.35f) dpad = 0;
        if (((lg && free_) || kept) && !dpad && m > 0.6f) { dpad = std::fabs(r.ly) >= std::fabs(r.lx) ? (r.ly > 0 ? 0x0001 : 0x0002) : (r.lx < 0 ? 0x0004 : 0x0008); used = true; kept = dpad == 0x0002 && (kept || (play && !quiet && now - lgAt >= lbWait)); }  // compass + D-pad down is the BB; the other wheels get no LB
        const uint16_t dp = dpad ? dpad : wheel ? (items ? 0x0004 : 0x0008) : 0;
        if (play && now < drawTap) o.buttons |= 0x0008;
        if (dp) { o.buttons |= dp; if (play && !picking) { picking = true; rest = false; } }
        else if (picking) { picking = false; rest = false; }  // the wheel closed: the right stick must be let go first
        if (play && (!rest || up || down)) o.rx = o.ry = 0;
        else if (play && !dp) o.ry = 0;
        if (dpad || kept || (lg && free_)) o.lx = o.ly = 0;
        if (kept || (lg && !used && !quiet && (!free_ || now - lgAt >= lbWait)) || now < lbTap) o.buttons |= 0x0100;
        Menu(r.menu, now, o);
        return o;
    }
private:
    void Menu(bool on, double now, VrPad& o) {
        if (on && !menuWas) { menuAt = now; menuLong = false; }
        if (on && now - menuAt >= 0.45) menuLong = true;
        if (!on && menuWas && !menuLong) startTap = now + 0.12;
        menuWas = on;
        if (on && menuLong) o.buttons |= 0x0020;
        if (now < startTap) o.buttons |= 0x0010;
    }
    VrPad Terminal(const VrRaw& r, double now) {
        VrPad o; lg = r.lg > (lg ? 0.4f : 0.6f); rg = r.rg > (rg ? 0.4f : 0.6f); used = true; kept = wheel = picking = up = down = false; rest = true; lbTap = drawTap = 0; keep[0] = keep[1] = 0; draw[0] = draw[1] = 0; had[0] = had[1] = false;
        o.lt = r.lt < 0.05f ? 0 : r.lt; o.rt = r.rt < 0.05f ? 0 : r.rt; o.rx = r.rx; o.ry = r.ry;
        o.buttons = uint16_t((r.a ? 0x1000 : 0) | (r.b ? 0x2000 : 0) | (r.x ? 0x4000 : 0) | (r.y ? 0x8000 : 0) | (r.r3 ? 0x0080 : 0) | (lg ? 0x0100 : 0) | (rg ? 0x0200 : 0));
        const float x = std::fabs(r.lx), y = std::fabs(r.ly), m = std::max(x, y);
        if (r.l3) { dpad = 0; o.lx = r.lx; o.ly = r.ly; }
        else if (m < 0.35f) dpad = 0;
        else if (m > 0.6f) { const bool tall = dpad & 0x0003, wide = dpad & 0x000C; dpad = y >= x * (tall ? 0.7f : wide ? 1.4f : 1.0f) ? (r.ly > 0 ? 0x0001 : 0x0002) : (r.lx < 0 ? 0x0004 : 0x0008); }
        o.buttons |= dpad; Menu(r.menu, now, o);
        return o;
    }
    static constexpr double kLbWait = 0.25;
    static constexpr double kWheelWait = 0.4;
    bool used = false, kept = false, picking = false, quiet = false, had[2] = {}, grip[2] = {}, wheel = false; double keep[2] = {}, drawAt[2] = {}; int draw[2] = {};  // draw: 1 waiting, 2 wheel open, 3 done, grip still closed
};
// The game's two motors (0..1) as the strength for the left and the right hand. tip: how far Sam tips over (radians, positive to his right). When he
// does, the hand whose trigger holds him (the other side: tipping right needs L2) buzzes more, the other one less. aim: a gun is in the right hand.
static inline void VrBuzz(float low, float high, float tip, bool aim, float pct, float out[2]) {
    const float m = std::max(std::clamp(low, 0.0f, 1.0f), 0.75f * std::clamp(high, 0.0f, 1.0f));
    const float base = m <= 0.004f ? 0.0f : std::pow(m, 0.7f) * pct;
    const float t = std::clamp((std::fabs(tip) - 0.06f) / 0.14f, 0.0f, 1.0f);
    out[0] = out[1] = base;
    if (t > 0) { const int press = tip > 0 ? 0 : 1; out[press] *= 1 + 0.6f * t; out[1 - press] *= 1 - 0.85f * t; }
    else if (aim) out[0] *= 0.35f;
    for (int h = 0; h < 2; ++h) out[h] = std::clamp(out[h], 0.0f, 1.0f);
}
// The stronger of two sticks; the VR one only counts outside its dead zone.
static inline bool VrStick(float& x, float& y, float vx, float vy) {
    const float v = vx * vx + vy * vy;
    if (v < 0.12f * 0.12f || v <= x * x + y * y) return false;
    x = std::clamp(vx, -1.0f, 1.0f); y = std::clamp(vy, -1.0f, 1.0f);
    return true;
}
// XINPUT_STATE as words: packet (2), buttons, triggers, LX, LY, RX, RY. there: a real pad's state is in it already.
static inline void VrIntoXInput(uint16_t* w, const VrPad& v, bool there) {
    if (!there) memset(w, 0, 16);
    w[2] |= v.buttons;
    const int lt = std::max(int(w[3] & 0xFF), int(v.lt * 255 + 0.5f)), rt = std::max(int(w[3] >> 8), int(v.rt * 255 + 0.5f));
    w[3] = uint16_t(std::min(lt, 255) | std::min(rt, 255) << 8);
    for (int i = 0; i < 2; ++i) {
        float x = int16_t(w[4 + i * 2]) / 32767.0f, y = int16_t(w[5 + i * 2]) / 32767.0f;
        if (VrStick(x, y, i ? v.rx : v.lx, i ? v.ry : v.ly)) { w[4 + i * 2] = uint16_t(int16_t(std::lround(x * 32767))); w[5 + i * 2] = uint16_t(int16_t(std::lround(y * 32767))); }
    }
}
// The game asks again until the packet number stays the same and ignores a state with an old number: a new number exactly when the
// state it gets differs from the last one.
struct VrPacket {
    uint16_t last[6] = {}; uint32_t n = 1;
    void Put(uint16_t* w) { if (memcmp(last, w + 2, 12)) { memcpy(last, w + 2, 12); ++n; } memcpy(w, &n, 4); }
};