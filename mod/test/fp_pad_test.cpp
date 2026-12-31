// The stick change inside DualSense reports, on the real dualsense.inc functions.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/fp_math.h"
#include "../src/vrpad.h"
static float g_off = 0, g_corr = 0, g_up = 9; static bool g_act = true;
static float s_rx; static bool s_trig, s_dpad, s_blk;
static bool FpPad(bool blocked, bool trigger, bool dpad, float& lx, float& ly, float& rx, float& ry) {
    s_rx = rx; s_trig = trigger; s_dpad = dpad; s_blk = blocked;
    if (blocked || dpad || !g_act) return false;
    FpRotateStick(g_off, lx, ly); rx = std::clamp(rx + g_corr, -1.0f, 1.0f); if (g_up != 9) ry = g_up; return true;
}
#define DS_TEST_ONLY
#include "../src/dualsense.inc"
static int bad = 0;
static void Check(bool ok, const char* w) { printf("%s  %s\n", ok ? "ok  " : "FAIL", w); if (!ok) ++bad; }
int main() {
    struct K { uint8_t id; uint32_t n; int o; bool simple; const char* name; } ks[] = {{1, 64, 1, false, "cable"}, {0x31, 78, 2, false, "Bluetooth"}, {1, 10, 1, true, "Bluetooth simple"}};
    for (const K& k : ks) {
        printf("-- %s\n", k.name);
        uint8_t r[78], q[78];
        for (int i = 0; i < 78; ++i) r[i] = uint8_t(i * 37 + 11);
        r[0] = k.id; r[k.o] = 128; r[k.o + 1] = 1; r[k.o + 2] = 128; r[k.o + 3] = 200;  // left stick full up
        const int hat = k.simple ? 5 : k.o + 7, l2 = k.simple ? 8 : k.o + 4;
        r[hat] = 0x28; r[l2] = 0;
        if (k.id == 0x31) { const uint32_t c = DsCrc(r, 74); memcpy(r + 74, &c, 4); }
        memcpy(q, r, 78); g_act = false; DsFirstPerson(q, k.n, false); Check(!memcmp(q, r, 78), "not in first person: report untouched");
        g_act = true; g_off = 0; g_corr = 0; memcpy(q, r, 78); DsFirstPerson(q, k.n, false); Check(!memcmp(q, r, 78), "no correction: same bytes, same checksum");
        g_off = kFpPi / 2; g_corr = 0.5f; memcpy(q, r, 78); DsFirstPerson(q, k.n, false);
        Check(q[k.o] <= 2 && abs(q[k.o + 1] - 128) <= 1, "view 90 degrees left: forward becomes left"); Check(abs(q[k.o + 2] - 192) <= 1, "right stick correction added"); Check(q[k.o + 3] == r[k.o + 3], "up/down untouched when not asked");
        int diff = 0; for (uint32_t i = 0; i < k.n; ++i) if (q[i] != r[i] && !(int(i) >= k.o && int(i) <= k.o + 2) && !(k.id == 0x31 && i >= 74)) ++diff;
        Check(diff == 0, "buttons and everything else unchanged");
        if (k.id == 0x31) { const uint32_t c = DsCrc(q, 74); Check(!memcmp(q + 74, &c, 4), "checksum right"); }
        g_up = 0.5f; memcpy(q, r, 78); DsFirstPerson(q, k.n, false); Check(abs(q[k.o + 3] - 64) <= 1, "looking up pushes the right stick up"); g_up = 9;
        memcpy(q, r, 78); q[hat] = 0x20; q[l2] = 255; DsFirstPerson(q, k.n, false); Check(s_dpad && s_trig && q[k.o + 1] == 1, "D-pad and left trigger seen, sticks left alone");
    }
    for (const K& k : ks) {
        printf("-- VR controllers into the PS5 pad: %s\n", k.name);
        uint8_t r[78] = {}; r[0] = k.id; for (int i = 0; i < 4; ++i) r[k.o + i] = 128; r[k.simple ? 5 : k.o + 7] = 8;
        if (k.id == 0x31) { const uint32_t c = DsCrc(r, 74); memcpy(r + 74, &c, 4); }
        uint8_t q[78]; memcpy(q, r, 78); DsAddVr(q, k.n, VrPad{}); Check(!memcmp(q, r, 78), "nothing pressed: report untouched");
        VrPad v; v.buttons = 0x1000 | 0x0100 | 0x0001 | 0x0010 | 0x0020; v.lt = 1; v.ly = 1; v.rx = -1; DsAddVr(q, k.n, v);
        uint16_t b = 0; int16_t x = 0, y = 0; DsDecode(q, k.n, &b, &x, &y);
        Check(b == (0x1000 | 0x0100 | 0x0001 | 0x0010) && y > 32000 && abs(x) < 300 && q[k.o + 2] <= 1, "A, LB, up, Start and both sticks arrive");
        Check((q[k.simple ? 7 : k.o + 9] & 2) && q[k.simple ? 8 : k.o + 4] == 255 && (q[k.simple ? 6 : k.o + 8] & 4), "  held menu button is the touch pad, left trigger full");
        if (k.id == 0x31) { const uint32_t c = DsCrc(q, 74); Check(!memcmp(q + 74, &c, 4), "  checksum right"); }
        memcpy(q, r, 78); q[k.o + 1] = 1; v = VrPad{}; v.ly = 0.05f; DsAddVr(q, k.n, v); Check(q[k.o + 1] == 1, "  the PS5 stick stays when the VR stick rests");
    }
    {
        printf("-- VR controllers as an Xbox pad\n");
        uint16_t w[8]; memset(w, 0xAB, 16); VrPad v; v.buttons = 0x2000; v.rt = 1; v.lx = -1; VrIntoXInput(w, v, false);
        Check(w[2] == 0x2000 && w[3] == 0xFF00 && int16_t(w[4]) == -32767 && w[5] == 0 && w[6] == 0 && w[7] == 0, "no real pad: only the VR state");
        VrPacket p; p.Put(w); uint32_t n1, n2; memcpy(&n1, w, 4); p.Put(w); memcpy(&n2, w, 4); Check(n1 == n2, "same state: same number, so the game stops asking"); w[5] = 5; p.Put(w); memcpy(&n2, w, 4); Check(n2 == n1 + 1, "changed state: new number");
        uint16_t e[8] = {7, 0, 0x1000, 0x0040, 20000, 0, 0, 0}; VrIntoXInput(e, VrPad{}, true); Check(e[2] == 0x1000 && e[3] == 0x0040 && e[4] == 20000, "a real pad beside resting VR controllers: untouched");
    }
    {
        {   // a terminal
            printf("-- at a terminal\n"); VrPadMap q; VrRaw a; double s = 5; auto st = [&](int n = 1) { VrPad o; for (int i = 0; i < n; ++i) { s += 0.014; o = q.Step(a, s, 4); } return o; };
            a.ly = -1; VrPad o = st(20); Check(o.buttons == 0x0002 && o.ly == 0, "left stick down is the D-pad down, for as long as it is held");
            a.ly = 0; o = st(); Check(o.buttons == 0, "let go: nothing"); a.lx = 0.8f; a.ly = 0.7f; o = st(); Check(o.buttons == 0x0008, "mostly right: right"); a.ly = 0.85f; o = st(); Check(o.buttons == 0x0008, "a little past the diagonal: no jump to up"); a.ly = 1; a.lx = 0.2f; o = st(); Check(o.buttons == 0x0001, "then up: up");
            a = {}; a.lg = 1; o = st(); Check(o.buttons == 0x0100, "left grip: LB at once"); a.ly = -1; o = st(); Check(o.buttons == 0x0102, "  and the stick still picks"); a = {}; o = st(30); Check(o.buttons == 0, "  nothing after it");
            a.rg = 1; o = st(); Check(o.buttons == 0x0200, "right grip: RB"); a = {}; a.l3 = true; a.lx = 1; o = st(); Check(o.buttons == 0 && o.lx == 1, "stick pressed in: moves the map"); a = {}; a.rx = 0.5f; o = st(); Check(o.rx == 0.5f, "right stick as it is");
            a = {}; a.ly = -1; st(3); a.lg = 1; st(3); a = {}; o = q.Step(a, s + 0.014, 1); Check(o.buttons == 0, "back to playing: nothing left over");
        }
        printf("-- the layout\n");
        VrPadMap m; double t = 10; VrRaw r; auto go = [&](double secs) { VrPad o; uint32_t any = 0; for (int i = 0; i < int(secs / 0.014 + 0.5); ++i) { t += 0.014; o = m.Step(r, t); any |= o.buttons; } o.lt = float(any); return o; };
        r.lg = 1; Check(uint32_t(go(0.1).lt) == 0, "left grip: waits a moment"); Check(go(0.4).buttons == 0x0100, "  then LB"); r.ly = 1; { const VrPad o = go(0.2); Check(o.buttons == 0x0001 && o.ly == 0, "  stick up with it: D-pad up, no walking"); }
        r.lg = 0; Check(go(0.5).buttons == 0x0001, "  stays while the stick stays"); r.ly = 0; Check(go(0.1).buttons == 0, "  over when it is let go"); go(0.5);
        r.lg = 1; go(0.1); r.lg = 0; Check(uint32_t(go(0.2).lt) == 0x0100 && go(0.1).buttons == 0, "short press: one short LB");
        r.lg = 1; go(0.05); r.lx = 1; Check(uint32_t(go(0.5).lt) == 0x0008, "grip and stick right at once: D-pad right, LB never pressed"); r = VrRaw{}; Check(uint32_t(go(0.5).lt) == 0x0008 || go(0.1).buttons == 0, "  and nothing left over");
        r.ly = 1; go(0.2); r.lg = 1; { const VrPad o = go(0.3); Check(o.buttons == 0x0100 && o.ly == 1, "pressed while walking: LB, still walking"); } r = VrRaw{}; go(0.5);
        r.rg = 1; Check(go(0.05).buttons == 0x0200, "right grip: RB at once"); r = VrRaw{}; go(0.1);
        r.menu = true; Check(uint32_t(go(0.1).lt) == 0, "menu button down: nothing yet"); r.menu = false; Check(uint32_t(go(0.3).lt) == 0x0010 && go(0.1).buttons == 0, "  let go: Start, short"); r.menu = true; Check(uint32_t(go(0.7).lt) == 0x0020, "  held: Back"); r.menu = false; Check(go(0.2).buttons == 0, "  without a Start after it");
    }
    {
        printf("-- playing\n");
        VrPadMap m; VrRaw r; VrPad o; double t = 5; uint32_t any = 0; auto go = [&](double secs) { any = 0; for (int i = 0; i < int(secs / 0.014 + 0.5); ++i) { o = m.Step(r, t += 0.014, true); any |= o.buttons; } };
        r.lt = r.rt = 1; go(0.3); Check(o.lt == 1 && o.rt == 1 && any == 0 && !o.gripOnly, "triggers: L2 and R2, aiming"); r = VrRaw{}; go(0.3);
        r.lg = r.rg = 1; go(0.5); Check(o.lt == 1 && o.rt == 1 && any == 0 && o.gripOnly, "grips: L2 and R2, holding on"); r.lx = 1; go(0.5); Check(o.lx == 1 && any == 0, "  walking while holding on, no wheel"); r = VrRaw{}; go(0.3);
        r.rx = 0.9f; r.ry = 0.6f; go(0.3); Check(any == 0 && o.rx == 0.9f && o.ry == 0, "turning with the stick a bit up: only turning"); r = VrRaw{}; go(0.1);
        r.ry = 1; r.rx = 0.2f; go(0.1); Check(o.buttons == 0x0200 && o.rx == 0, "right stick up: R1, no turning"); r = VrRaw{}; go(0.1); Check(o.buttons == 0, "  over when let go");
        r.ry = -1; go(0.2); Check(any == 0, "right stick down: waits a moment"); go(0.3); Check(o.buttons == 0x0100, "  then L1"); r.lx = 1; go(0.1); Check(o.buttons == 0x0008 && o.ry == 0 && o.lx == 0, "  left stick right with it: D-pad right, the wheel sees no stick yet");
        r.ry = 0; go(0.1); r.rx = -1; go(0.2); Check(o.buttons == 0x0008 && o.rx == -1, "  let go and push: picks from the wheel"); r.ry = -1; r.rx = 0; go(0.2); Check(any == 0x0008 && o.ry == -1, "  downwards too, without L1");
        r.lx = 0; go(0.5); Check(o.buttons == 0 && o.rx == 0, "  wheel closed: no L1 from the stick still held"); r = VrRaw{}; go(0.1); r.ry = 1; go(0.1); Check(o.buttons == 0x0200, "  and R1 works again");
    }
    {   // a package let go of over the shoulder
        VrPadMap m; VrRaw r; VrPad p; double t = 50; auto run = [&](double s) { for (int i = 0; i < int(s / 0.01 + 0.5); ++i) p = m.Step(r, t += 0.01, 1); };
        r.rg = 1; m.holds[1] = true; run(0.3); r.rg = 0; run(0.02); Check(p.rt == 0 && !m.asked[1], "package let go in front: dropped as before");
        r.rg = 1; run(0.3); m.over[1] = true; run(0.1); Check(!m.asked[1], "over the shoulder, still held: nothing yet"); r.rg = 0; run(0.02); Check(p.rt == 1 && m.asked[1] && !m.asked[0] && p.lt == 0, "  let go there: asked for once, R2 stays pulled");
        m.asked[1] = false; run(0.5); Check(p.rt == 1 && !m.asked[1], "  until it has left the hand"); m.over[1] = false; run(0.1); Check(p.rt == 1, "  also when the hand moves away"); m.holds[1] = false; run(0.02); Check(p.rt == 0, "  then R2 is let go");
        m.holds[1] = m.over[1] = true; r.rg = 1; run(0.2); r.rg = 0; run(2.2); Check(p.rt == 0, "never longer than 2 seconds");
        m = VrPadMap{}; m.holds[0] = m.holds[1] = true; r = VrRaw{}; r.lg = r.rg = 1; run(0.2); m.over[0] = true; r.lg = 0; run(0.02); Check(p.lt == 1 && p.gripOnly && p.rt == 1 && m.asked[0] && !m.asked[1], "both hands full: only the left one's goes"); m.holds[0] = false; run(0.02); Check(p.lt == 0 && p.rt == 1, "  the right one keeps its own");
        for (int i = 0; i < 100; ++i) p = m.Step(VrRaw{}, t += 0.01, 0); Check(p.lt == 0 && p.rt == 0, "in menus: nothing held");
    }
    {   // the tool rack behind the lower back
        VrPadMap m; VrRaw r; VrPad p; double t = 50; uint16_t all = 0; float l2 = 0, r2 = 0; auto run = [&](double s) { all = 0; l2 = r2 = 0; for (int i = 0; i < int(s / 0.01 + 0.5); ++i) { p = m.Step(r, t += 0.01, 1); all |= p.buttons; l2 = std::max(l2, p.lt); r2 = std::max(r2, p.rt); } };
        m.back[1] = true; r.ly = 1; r.rg = 1; run(0.2); Check(all == 0 && r2 == 0 && p.ly == 1, "grip behind the back: waits, no R2, he walks on"); r.rg = 0; run(0.05); Check(all == 0x0008 && r2 == 0 && m.drew[1] == 1, "  let go: D-pad right"); run(0.3); Check(p.buttons == 0, "  short");
        r.rg = 1; run(0.15); m.back[1] = false; run(0.1); Check(all == 0x0008 && r2 == 0, "pulled out with the grip closed: the same"); run(0.6); Check(p.buttons == 0 && r2 == 0, "  no wheel and no R2 from that grip"); r.rt = 1; run(0.1); Check(p.rt == 1, "  the trigger shoots"); r.rt = 0; r.rg = 0; run(0.1); r.rg = 1; run(0.1); Check(p.rt == 1, "  closed again in front: R2"); r.rg = 0; run(0.1);
        m.back[1] = true; r.rg = 1; run(0.6); Check(p.buttons == 0x0008 && m.drew[1] == 2 && p.ly == 1, "held there: the wheel, he walks on"); m.back[1] = false; r.ry = -1; run(0.3); Check(p.buttons == 0x0008 && p.ry == -1 && r2 == 0, "  hand moved: stays, the right stick picks"); r.rg = 0; run(0.1); Check(p.buttons == 0 && p.ry == 0, "  let go: closed, the stick still held does nothing"); r = VrRaw{}; run(0.1); r.rx = 1; run(0.1); Check(p.rx == 1, "  then it turns again"); r = VrRaw{}; run(0.1);
        r.rg = 1; run(0.2); m.back[1] = true; run(0.6); Check(all == 0 && p.rt == 1, "grip closed before (balance): stays R2, no wheel"); r.rg = 0; run(0.1); m.holds[1] = true; r.rg = 1; run(0.6); Check(all == 0, "a package in that hand: nothing"); m.holds[1] = false; r.rg = 0; run(0.1);
        m.back[1] = false; m.back[0] = true; r.lg = r.rg = 1; run(0.6); Check(p.buttons == 0x0008 && l2 == 0 && p.rt == 1 && !p.gripOnly, "left hand works too, the right one keeps its R2"); r = VrRaw{}; run(0.1);
        r.lg = 1; for (int i = 0; i < 60; ++i) p = m.Step(r, t += 0.01, 0); Check(p.buttons == 0x0100, "in menus: LB as always"); r = VrRaw{}; for (int i = 0; i < 30; ++i) p = m.Step(r, t += 0.01, 0); { bool lb = false; r.lg = 1; for (int i = 0; i < 35; ++i) { p = m.Step(r, t += 0.01, 0); lb = lb || (p.buttons & 0x0100); } r.ly = -1; for (int i = 0; i < 10; ++i) { p = m.Step(r, t += 0.01, 0); lb = lb || (p.buttons & 0x0100); } Check(p.buttons == 0x0002 && !lb, "in menus: grip, then the stick 0.35 s later: only the D-pad, the page stays"); } r = VrRaw{}; for (int i = 0; i < 30; ++i) p = m.Step(r, t += 0.01, 0);
    }
    {   // hanging on a zipline
        VrPadMap m; VrRaw r; double t = 100; VrPad p; auto run = [&](double s) { uint16_t all = 0; for (int i = 0; i < int(s / 0.01); ++i) { p = m.Step(r, t += 0.01, 2); all |= p.buttons; } return all; };
        run(0.2); r.ry = -1; const uint16_t only = run(0.5); r.lx = -1; run(0.1); const uint16_t left = p.buttons; const float lx = p.lx; r.lx = 0; run(0.1); r.lx = 1; run(0.1); const uint16_t right = p.buttons; r = VrRaw{}; const uint16_t after = run(0.4);
        Check(only == 0, "zipline: right stick down alone presses nothing"); Check(left == 0x0004 && lx == 0 && right == 0x0008, "  with the left stick: D-pad left, then right"); Check(after == 0, "  nothing left over");
        r.ry = -0.6f; run(0.1); Check(p.ry < -0.5f && p.buttons == 0, "  the camera still looks up and down"); r = VrRaw{}; run(0.2);
        r.lg = 1; run(0.1); r.lx = -1; run(0.1); Check(p.buttons == 0x0004, "  left grip and left stick still work"); r = VrRaw{}; run(0.3); r.lg = 1; run(0.4); Check(p.buttons == 0x0100, "  left grip alone is LB");
    }
    {   // vibration
        float o[2]; VrBuzz(0, 0, 0.3f, false, 1, o); Check(o[0] == 0 && o[1] == 0, "no rumble: still, also when he tips");
        VrBuzz(0.4f, 0, 0, false, 1, o); Check(o[0] == o[1] && o[0] > 0.4f, "plain rumble: both hands alike");
        VrBuzz(0.4f, 0, 0.25f, false, 1, o); Check(o[0] > o[1] * 4, "tipping right: the left hand, whose trigger holds him");
        VrBuzz(0.4f, 0, -0.25f, false, 1, o); Check(o[1] > o[0] * 4, "tipping left: the right hand");
        VrBuzz(1, 1, 0, true, 1, o); Check(o[1] == 1 && o[0] < 0.4f, "a shot: in the gun hand");
        VrBuzz(1, 1, 0, false, 0, o); Check(o[0] == 0 && o[1] == 0, "Vibration=0: off");
    }
    printf("%d failed\n", bad); return bad != 0;
}
