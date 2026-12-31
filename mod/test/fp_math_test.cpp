// Runs FpTurn against a made-up game camera: late, eased, with its own dead zone, its own swing behind Sam, and inverted.
#include <cstdio>
#include <cstring>
#include <vector>
#include "../src/fp_math.h"
#include "../src/fp_body.h"
#include "../src/fp_odr.h"

static int g_bad = 0;
static void Check(bool ok, const char* what, float v = 0) { printf("%s  %s (%.3f)\n", ok ? "ok  " : "FAIL", what, v); if (!ok) ++g_bad; }
static const float D = 180.0f / kFpPi;
struct Axis {
    float v = 0, vel = 0, swing = 0, speed = 2.4f, dir = 1; bool deaf = false;
    std::vector<float> lag = std::vector<float>(4, 0.0f);  // frames until a stick reaches the camera
    void Step(float dt, float stick) {
        lag.push_back(std::clamp(stick, -1.0f, 1.0f)); const float s = lag.front(); lag.erase(lag.begin());
        vel += ((deaf ? 0.0f : dir * speed * FpDead(s, 0.2f)) - vel) * (1 - std::exp(-dt / 0.12f));
        v += (vel + swing) * dt;
    }
};
struct Run {
    FpTurn t; Axis y, p; float hand = 1, hz = 48, maxErr = 0;
    FpInput in;
    Run(float h, float z) : hand(h), hz(z) { y.v = 0.7f; y.dir = -h; p.v = 0.1f; p.speed = 1.6f; in.hand = h; in.padFresh = true; t.Reset(y.v, p.v); }
    float Err() { return FpWrap(t.gazeYaw + (in.aim ? in.aimYaw : 0) - y.v) * D; }
    void Go(float secs, float rx = 0) {
        maxErr = 0;
        for (int i = 0, n = int(secs * hz); i < n; ++i) {
            in.dt = 1 / hz; in.gameYaw = FpWrap(y.v); in.gamePitch = p.v; in.rx = rx; t.Step(in);
            maxErr = std::max(maxErr, std::fabs(Err()));
            y.Step(1 / hz, in.wheel ? rx : rx + t.yaw.corr); p.Step(1 / hz, t.pitch.corr);
        }
    }
};
int main() {
    for (float hand : {1.0f, -1.0f}) for (float hz : {30.0f, 48.0f, 72.0f}) {
        printf("-- hand %.0f, %.0f fps\n", hand, hz);
        Run r(hand, hz); const float y0 = r.t.viewYaw;
        r.Go(2); Check(r.t.viewYaw == y0, "stick at rest: view still");
        r.y.swing = 0.5f; r.Go(6); Check(r.t.viewYaw == y0, "game camera swings by itself: view still"); Check(r.maxErr < 25, "  game camera held near the view, degrees", r.maxErr);
        r.y.swing = 0; r.Go(2); const float y1 = r.t.viewYaw; r.Go(1, 1);
        Check(std::fabs(-hand * FpWrap(r.t.viewYaw - y1) * D - 120) < 6, "full right for 1 s turns right, degrees", -hand * FpWrap(r.t.viewYaw - y1) * D);
        r.Go(1.5f); Check(std::fabs(r.Err()) < 4, "  game camera caught up", r.Err()); r.Go(3); Check(r.maxErr < 5, "  no hunting", r.maxErr);
        r.in.headRight = 0.9f; const float y2 = r.t.viewYaw; r.Go(2); Check(r.t.viewYaw == y2 && std::fabs(r.Err()) < 4, "head turned right: game camera comes along, view heading still", r.Err());
        Check(r.t.yaw.flips == 0 && r.t.pitch.flips == 0, "  not taken for an inverted camera", float(r.t.yaw.flips));
        r.in.padFresh = false; r.Go(0.2f); r.in.padFresh = true; Check(r.t.viewYaw == y2, "game froze with the head turned: view still", FpWrap(r.t.viewYaw - y2) * D); r.Go(1);
        for (int k = 0; k < 40; ++k) { r.in.headRight = 0.8f * std::sin(k * 0.6f); r.in.headPitch = 0.5f * std::sin(k * 0.9f); r.in.aim = k & 8; r.Go(0.25f); }
        Check(r.t.yaw.flips == 0 && r.t.pitch.flips == 0, "looking around for 10 s: steering never confused", float(r.t.yaw.flips + r.t.pitch.flips));
        r.in.aim = true; r.in.headRight = 0.2f; r.in.headPitch = -0.3f; r.in.aimYaw = 0.05f; r.Go(2); r.Go(2);
        Check(r.maxErr < 1.6f, "aiming: sideways off by at most, degrees", r.maxErr); Check(std::fabs(r.p.v + 0.3f) * D < 1.6f, "aiming: up/down off, degrees", (r.p.v + 0.3f) * D);
        const float y3 = r.t.viewYaw; r.Go(0.8f, -0.6f); Check(r.maxErr < 3, "aiming while turning with the stick: shot off by at most, degrees", r.maxErr); Check(hand * FpWrap(r.t.viewYaw - y3) * D > 25, "trigger held, stick left turns left", hand * FpWrap(r.t.viewYaw - y3) * D);
        r.in.aim = false; r.in.wheel = true; const float y4 = r.t.viewYaw; r.Go(1, 1); Check(r.t.viewYaw == y4 && r.t.yaw.corr == 0, "wheel open: right stick does not turn");
        Run v(hand, hz); v.y.dir = hand; v.p.dir = -1; v.in.headRight = 0.4f; v.in.headPitch = -0.5f; v.Go(6);
        Check(v.t.yaw.flips == 1 && v.t.pitch.flips == 1 && std::fabs(v.Err()) < 5, "both axes inverted: found out by itself, degrees off", v.Err());
        // a slow camera while aiming, as in the game (FP4's log: up to 48 degrees behind)
        for (float speed : {1.1f, 1.6f, 2.4f}) {
            Run a(hand, hz); a.y.speed = speed; a.in.aim = true; a.Go(1); float worst = 0, sum = 0; int n = 0;
            auto look = [&](float secs, float rx, float turnTo) { const float from = a.in.headRight; const int k = int(secs * hz); for (int i = 0; i < k; ++i) { a.in.headRight = from + (turnTo - from) * (i + 1) / k; a.Go(1.01f / hz, rx); const float e = std::fabs(a.Err()); worst = std::max(worst, e); sum += e; ++n; } };
            look(1.5f, 1.0f, 0.7f); look(0.3f, 0, 0.7f); Check(worst < 10, "slow aim camera, full stick and head the same way: behind by at most", worst); printf("      speed %.1f, mean %.1f\n", speed, sum / n);
            worst = sum = 0; n = 0; look(1.0f, 0, 0.7f); worst = 0; look(0.6f, 0, 0.0f); look(0.5f, 0, 0.0f); Check(std::fabs(a.Err()) < 4, "  head back 40 degrees in 0.6 s: half a second later off by", a.Err());
            a.Go(1); a.Go(2); Check(a.maxErr < 2, "  then steady, no hunting", a.maxErr);
        }
        Run d(hand, hz); d.y.deaf = d.p.deaf = true; d.y.swing = 0.3f; d.Go(20); Check(d.t.viewYaw == 0.7f, "camera that does not listen: view still fine");
    }
    float worst = 0;
    for (float hand : {1.0f, -1.0f}) for (float g = -3; g < 3; g += 0.37f) for (float v = -3; v < 3; v += 0.41f) for (float s = -3; s < 3; s += 0.5f) {
        const float x = std::sin(s) * 0.7f, y = std::cos(s) * 0.7f; float nx = x, ny = y; FpRotateStick(hand * FpWrap(v - g), nx, ny);
        const float wx = std::cos(v) * y + hand * std::sin(v) * x, wy = std::sin(v) * y - hand * std::cos(v) * x;
        const float gx = std::cos(g) * ny + hand * std::sin(g) * nx, gy = std::sin(g) * ny - hand * std::cos(g) * nx;
        worst = std::max(worst, std::max(std::fabs(wx - gx), std::fabs(wy - gy)));
    }
    Check(worst < 1e-4f, "left stick walks where the head looks, worst error", worst);
    printf("-- neck\n");
    FpNeck n; auto place = [&](float bx, float bz, float a, float secs) { for (int i = 0; i < int(secs * 50); ++i) { const float gx = std::sin(a), gz = -std::cos(a); n.Step(bx + gx * 0.10f, 0, bz + gz * 0.10f, gx, gz, 0.02f); } const float ex = bx + std::sin(a) * 0.10f - n.ox, ez = bz - std::cos(a) * 0.10f - n.oz; return std::sqrt(ex * ex + ez * ez); };
    Check(place(0.6f, 0.4f, 0, 0.02f) < 0.001f, "starts centred wherever the player sits", place(0.6f, 0.4f, 0, 0.02f));
    Check(place(0.6f, 0.4f, 1.5f, 0.02f) < 0.001f, "turning the head stays centred", place(0.6f, 0.4f, 1.5f, 0.02f));
    const float lean = place(0.70f, 0.4f, 0, 0.02f); Check(std::fabs(lean - 0.10f) < 0.005f, "a 10 cm lean is a 10 cm lean", lean);
    const float far_ = place(1.6f, 0.4f, 0, 0.02f); Check(far_ < 0.221f, "a step away: never more than 22 cm beside the body", far_);
    const float later = place(1.6f, 0.4f, 0, 12); Check(later < 0.02f, "and centred again after a while", later);
    printf("-- the body stays under the player\n");
    {
        FpTwist t; float by = 0; auto run = [&](float game, float gaze, float zone, bool ok, float secs) { for (int i = 0; i < int(secs * 72); ++i) by = t.Step(game, gaze, 1 / 72.0f, ok, zone); return FpWrap(game + by - gaze); };
        run(0.2f, 0, 0.35f, true, 2); Check(std::fabs(by) < 0.01f, "walking ahead: the game's own", by);
        const float d = run(1.57f, 0, 0.35f, true, 2); Check(std::fabs(d - 0.35f) < 0.02f && t.Apart() < FpTwist::kAll, "sideways: the chest 20 degrees towards it, legs 90, the view stays", d);
        run(3.0f, 0, 0.35f, true, 2); Check(std::fabs(by + 1.4f) < 0.01f && std::fabs(t.Apart() - 3.0f) < 0.01f, "backwards: twisted 80 degrees, the view has to come round", t.Apart());
        run(-3.1f, 0, 0.35f, true, 0.05f); Check(by < -1.3f && t.Apart() > 3.0f, "  no flip when he passes straight behind", by);
        run(1.57f, 0, 0.35f, false, 1); Check(by == 0, "not wanted: the game's body", by);
        // the stick moved on without letting go: the view must come to rest (FP33 went round and round)
        for (float next : {kFpPi, -2.4f, 1.9f, 0.0f}) for (float first : {2.2f, -2.3f, kFpPi}) {
            FpTwist u; FpSwing s; float view = 0, sam = 0, all = 0, late = 0;
            for (int i = 0; i < 52 * 12; ++i) {
                const float dir = i < 78 ? first : next, g = FpWrap(FpWrap(view - s.swung - dir) - sam); sam = FpWrap(sam + std::clamp(g, -0.12f, 0.12f));
                u.Step(sam, view, 1 / 52.0f, true, 0.35f); const float c = s.Step(u.Apart(), 1, dir, true, 1 / 52.0f); view = FpWrap(view + c); all += std::fabs(c); if (i > 52 * 8) late += std::fabs(c); }
            Check(late < 0.02f && all < 5.5f, "stick moved on while held: the view comes to rest", all); if (next != 0) Check(std::fabs(FpWrap(sam - view)) < (std::fabs(FpWrap(next - first)) > 0.35f ? 0.1f : 0.36f), "  on his front", FpWrap(sam - view));
        }
        // stick held back: the view comes round, his course stays; the stick means the view again once let go
        FpTwist u; FpSwing s; float view = 0, sam = 0; const float back = kFpPi; float course = 0, worst = 0;
        for (int i = 0; i < 72 * 4; ++i) {
            course = FpWrap(view - s.swung - back); if (i > 72) worst = std::max(worst, std::fabs(FpWrap(course - kFpPi)));
            const float g = FpWrap(course - sam); sam = FpWrap(sam + std::clamp(g, -0.12f, 0.12f)); u.Step(sam, view, 1 / 72.0f, true, 0.35f); view = FpWrap(view + s.Step(u.Apart(), 1, back, true, 1 / 72.0f)); }
        const float apart = std::fabs(FpWrap(sam - view)); Check(worst < 0.01f, "stick held back: he keeps his course", worst); Check(apart < 0.08f && std::fabs(view) > 3.0f, "  and the view comes round to his front", apart);
        {   // there: the head turns, the view does not pull against it; he goes along
            FpTwist u2 = u; FpSwing s2 = s; float sam2 = sam, pull = 0, all2 = 0; const float look = view + 0.8f;
            for (int i = 0; i < 72 * 2; ++i) { const float g = FpWrap(FpWrap(look - s2.swung - back) - sam2); sam2 = FpWrap(sam2 + std::clamp(g, -0.06f, 0.06f)); u2.Step(sam2, look, 1 / 72.0f, true, 0.35f); const float c = s2.Step(u2.Apart(), 1, back, true, 1 / 72.0f); pull += std::fabs(c); }
            Check(pull < 0.05f && std::fabs(FpWrap(sam2 - look)) < 0.1f, "  looking aside then: no pull, he goes there", pull);
            // the stick from back to ahead without letting go: he just goes on
            s2 = s; u2 = u; sam2 = sam; float v2 = view; for (int i = 0; i < 72 * 2; ++i) { const float g = FpWrap(FpWrap(v2 - s2.swung) - sam2), t = std::clamp(g, -0.12f, 0.12f); sam2 = FpWrap(sam2 + t); all2 += std::fabs(t); u2.Step(sam2, v2, 1 / 72.0f, true, 0.35f); v2 = FpWrap(v2 + s2.Step(u2.Apart(), 1, 0, true, 1 / 72.0f)); }
            Check(all2 < 0.4f && s2.swung == 0, "  from back to ahead: he walks on without a turn", all2);
        }
        {   // walking ahead and turning fast: the view is never pulled back
            FpTwist u2; FpSwing s2; float pull = 0; for (int i = 0; i < 72; ++i) { u2.Step(0, i < 30 ? 0.0f : 2.6f, 1 / 72.0f, true, 0.35f); pull += std::fabs(s2.Step(u2.Apart(), 1, 0, true, 1 / 72.0f)); }
            Check(pull == 0, "  a fast turn while walking ahead: left alone", pull);
        }
        for (int i = 0; i < 20; ++i) s.Step(0, 0, 0, true, 1 / 72.0f); Check(s.swung == 0, "  let go: the stick is as you see it again");
        s = FpSwing{}; for (int i = 0; i < 60; ++i) s.Step(3.0f, 1, back, true, 1 / 72.0f); const float w0 = s.swung; for (int i = 0; i < 90; ++i) s.Step(0, 1, 0, true, 1 / 72.0f); Check(w0 > 0.8f && std::fabs(s.swung) < 0.02f, "  pushed ahead without letting go: ahead soon is ahead", s.swung);
        s = FpSwing{}; for (int i = 0; i < 60; ++i) s.Step(3.0f, 1, back, false, 1 / 72.0f); Check(s.swung == 0, "  not while aiming");
        Check(FpEase(0.0f) > 0.15f && FpEase(0.10f) < 0.031f, "eyes: soft for steps, quick for real moves");
        FpLean l; float v = 0; for (int i = 0; i < 400; ++i) v = l.Step(0.05f, 0.6f, 0.0139f); Check(std::fabs(v) < 0.001f, "standing on one leg is not tipping", v);
        for (int i = 0; i < 40; ++i) v = l.Step(0.25f, 0.55f, 0.0139f); Check(v > 0.25f, "tipping to the right is seen", v);
    }
    printf("-- labels on the panel\n");
    {
        FpPanel p; p.y = -0.1f; float s[2]; const float o0[3] = {0, 0, 0}, o1[3] = {0.1f, 0.05f, 0.2f};
        const float mid[3] = {0, -0.1f, -1.8f}; Check(FpOnPanel(mid, o0, p, s) && std::fabs(s[0]) < 1e-4f && std::fabs(s[1]) < 1e-4f, "straight at the panel's middle", s[0]);
        const float edge[3] = {0.8f, 0.35f, -1.8f}; Check(FpOnPanel(edge, o0, p, s) && std::fabs(s[0] - 1) < 1e-3f && std::fabs(s[1] - 1) < 1e-3f, "its upper right corner", s[0]);
        // a thing 40 m away, the head moved and turned: the spot on the panel lies on the line from the eye to the thing
        const float v[3] = {-9, 4, -38}; FpOnPanel(v, o1, p, s); const float q[3] = {s[0] * 0.8f + p.x - o1[0], s[1] * 0.45f + p.y - o1[1], -p.d - o1[2]};
        const float c = (q[0] * v[0] + q[1] * v[1] + q[2] * v[2]) / std::sqrt((q[0] * q[0] + q[1] * q[1] + q[2] * q[2]) * (v[0] * v[0] + v[1] * v[1] + v[2] * v[2])); Check(c > 0.99999f, "head moved: still in line with the thing", c);
        const float back[3] = {1, 0, 5}; Check(!FpOnPanel(back, o0, p, s), "behind the player: not on the panel");
    }
    printf("-- body\n");
    FpBody b; float yaw = 3.0f; bool deaf = false; float asked = 0;
    auto turn = [&](float gaze, float secs, bool ok, bool walks) { asked = 0; for (int i = 0; i < int(secs * 50); ++i) { const float m = b.Step(yaw, gaze, 0.02f, ok, walks); asked += m != 0 ? 0.02f : 0; if (!deaf) yaw = FpWrap(yaw + m); } return std::fabs(FpWrap(gaze - yaw)) * D; };
    Check(turn(3.0f - 0.4f, 2, true, false) > 20 && asked == 0, "small look aside: body stays"); const float offA = turn(-2.0f, 1.5f, true, false); Check(offA < 6, "looking 74 degrees away (across the back): body faces it within 1.5 s, degrees off", offA);
    turn(-2.0f, 1, true, false); Check(asked == 0, "then it rests"); const float yb = yaw;
    turn(0.5f, 1, false, false); Check(yaw == yb, "not allowed: untouched"); turn(0.5f, 1, true, true); Check(yaw == yb, "player walks: left to the game");
    deaf = true; turn(0.5f, 5, true, false); Check(asked < 0.7f, "game refuses: given up after, seconds", asked); turn(0.5f, 5, true, false); Check(asked == 0, "  and left alone"); deaf = false;
    turn(0.5f, 0.1f, true, true); Check(turn(0.5f, 3, true, false) < 6, "  until the player walked again");
    printf("-- riding\n");
    for (float h : {1.0f, -1.0f}) {
    {   // FP65: a map opened right at the start swings the game's camera 45 degrees down in 0.8 s, known as a menu after 0.5 to 0.8 s; up is still up
        bool good = true; float worst = 1;
        for (int seen = 25; seen <= 40; seen += 5) {
            FpTurn m; FpInput q; q.padFresh = true; q.dt = 0.02f; m.Reset(0, -0.16f); q.gamePitch = -0.16f;
            for (int k = 0; k < 150; ++k) { if (k < 40) q.gamePitch -= 0.02f; if (k >= seen) { q.wheel = true; m.Rest(); } m.Step(q); }
            good = good && m.pitch.sign > 0 && m.yaw.sign > 0 && m.pitch.corr == 0 && m.pitch.late == 0; worst = std::min(worst, m.pitch.sign);
        }
        Check(good, "map open: the camera's own swing is not taken for an inverted stick", worst);
    }
        FpTurn v; FpRide r; FpInput q; q.hand = h; q.padFresh = q.ride = true; q.dt = 0.02f; float veh = 3.0f, seat = 1.5f, worst = 0; v.Reset(veh - 1.2f);
        auto go = [&](float secs, float turn, float rx) { worst = 0; for (int i = 0; i < int(secs * 50 + 0.5f); ++i) { veh = FpWrap(veh + turn * 0.02f); if (seat > 0) seat = std::max(seat - 0.04f, 0.0f); q.rx = rx; q.gameYaw = veh + 0.4f; q.carry = r.Step(true, veh, FpWrap(veh + seat), true, v.viewYaw, std::fabs(rx) > 0.3f, 0.02f); v.Step(q); worst = std::max(worst, std::fabs(FpWrap(v.viewYaw - veh)) * D); } };
        go(0.4f, 0, 0); Check(std::fabs(worst - 1.2f * D) < 0.5f, "getting on: the view stays where it was", worst);
        go(3, 0, 0); Check(std::fabs(FpWrap(v.viewYaw - veh)) * D < 3, "seated: the view has come round to the front", FpWrap(v.viewYaw - veh) * D);
        go(8, 1.0f, 0); Check(worst < 3, "turning 460 degrees: the view goes with the vehicle", worst);
        Check(v.offset == 0 && v.yaw.corr == 0 && v.pitch.corr == 0, "the game's sticks are left alone");
        go(0.5f, 0, 1); const float side = FpWrap(v.viewYaw - veh) * D; Check(side * h < -30, "the right stick still turns the view", side);
        go(3, 0.5f, 0); Check(std::fabs(FpWrap(v.viewYaw - veh) * D - side) < 0.5f, "  and it stays there, it is not pulled back", FpWrap(v.viewYaw - veh) * D);
        const float before = v.viewYaw; veh = FpWrap(veh + 2); go(0.02f, 0, 0); Check(std::fabs(FpWrap(v.viewYaw - before)) < 0.01f, "put somewhere else: no jump");
        Check(r.Step(false, 0, 0, true, 0, false, 0.02f) == 0 && !r.on, "getting off: nothing carried");
    }
    printf("-- aiming by hand\n");
    for (float h : {1.0f, -1.0f}) for (float hz : {48.0f, 72.0f}) {
        Run r(h, hz); r.Go(2); r.in.aim = r.in.byHand = true; r.in.pointRight = 0.7f; r.in.pointPitch = 0.25f; r.Go(2.5f);
        const float want = FpWrap(r.t.viewYaw - h * 0.7f); Check(std::fabs(FpWrap(r.y.v - want)) * D < 1.5f && std::fabs(r.p.v - 0.25f) * D < 1.5f, "the game camera goes to the hand's direction, degrees off", FpWrap(r.y.v - want) * D);
    }
    printf("-- slope\n");
    {
        const float y = 2.3f, p = 0.5f, r = -0.2f, c = std::cos(y), s = std::sin(y), sp = std::sin(p), cp = std::cos(p), sr = std::sin(r), cr = std::cos(r);
        const float f[3] = {c * cp, s * cp, sp}, u0[3] = {-c * sp, -s * sp, cp}, rt[3] = {s, -c, 0}; float u[3]; for (int k = 0; k < 3; ++k) u[k] = cr * u0[k] + sr * rt[k];
        auto off = [](const float* a, const float* b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); };
        FpTilt t; for (int i = 0; i < 100; ++i) t.Step(true, f, u, 2, true, 0.02f);
        float a[3] = {c, s, 0}, b[3] = {0, 0, 1}; t.Apply(a); t.Apply(b); Check(off(a, f) < 1e-3f && off(b, u) < 1e-3f, "uphill and leaning: ahead and up are the vehicle's own", off(a, f) + off(b, u));
        float back[3] = {-c, -s, 0}; t.Apply(back); Check(back[2] < -0.4f, "  looking back on a climb: down the hill", back[2]);
        FpTilt h; for (int i = 0; i < 100; ++i) h.Step(true, f, u, 1, true, 0.02f); Check(std::fabs(h.pitch - p) < 1e-3f && h.roll == 0, "up and down only: no leaning", h.pitch);
        FpTilt q; int n = 0; while (q.pitch < 0.9f * p && n < 100) { q.Step(true, f, u, 2, true, 0.014f); ++n; } Check(n * 0.014f < 0.12f, "a bump comes through within, seconds", n * 0.014f);
        for (int i = 0; i < 200; ++i) t.Step(false, f, u, 2, false, 0.02f); Check(!t.on && t.pitch == 0, "off the vehicle: level again");
        FpTilt z; for (int i = 0; i < 50; ++i) z.Step(true, f, u, 0, true, 0.02f); Check(!z.on, "tilt off: level"); const float down[3] = {0, 0, -1}; FpTilt o; for (int i = 0; i < 50; ++i) o.Step(true, f, down, 2, true, 0.02f); Check(!o.on, "overturned: level");
    }
    {
        printf("-- packages by hand\n");
        const double l[3] = {100, 50.25, 11}, r[3] = {100, 49.75, 11}; float f = 0;  // hands 50 cm apart, 1 m up, facing +x
        const float n = std::sqrt(0.5f), down[3] = {n, 0, -n}; const double pl[3] = {100.9, 50.3, 10.1}, pr[3] = {100.9, 49.7, 10.1}, away[3] = {103, 50, 10};
        Check(FpReach(l, down, pl, false, &f) >= 0 && FpReach(r, down, pr, false, &f) >= 0, "two packages on the ground, a hand pointing at each: both in reach", f);
        const float a = FpReach(l, down, pl, false, &f), b = FpReach(l, down, pr, false, &f), c = FpReach(r, down, pr, false, &f), d = FpReach(r, down, pl, false, &f);
        Check((b < 0 || a < b) && (d < 0 || c < d), "  each hand gets its own", a - b);
        Check(FpReach(l, down, away, false, &f) < 0, "3 m away: no", f); const float up[3] = {0, 0, 1}; Check(FpReach(l, up, pl, false, &f) < 0, "pointing up: no"); const double at[3] = {100.1, 50.3, 11}; Check(FpReach(l, up, at, false, &f) >= 0, "hand on the package: yes, wherever it points", f);
        const double mid[3] = {100.9, 50.0, 10.1}; Check(FpReach(l, down, mid, true, &f) < FpReach(l, down, mid, false, &f), "the one it had a moment ago is kept");
        const float look[3] = {1, 0, -0.2f}, bk[3] = {-0.12f, -0.2f, -0.12f}, fr[3] = {0.3f, -0.2f, -0.3f}, hip[3] = {-0.1f, -0.25f, -0.7f}, edge[3] = {0.02f, -0.2f, -0.15f};
        Check(FpOverShoulder(bk, look, false) && !FpOverShoulder(fr, look, false) && !FpOverShoulder(hip, look, false), "over the shoulder: behind the head, not in front, not at the hip"); Check(!FpOverShoulder(edge, look, false) && FpOverShoulder(edge, look, true), "  no flicker at the edge");
        const float dn[3] = {0.1f, 0, -0.99f}; Check(!FpOverShoulder(bk, dn, false), "  looking straight down: no");
    }
    {
        printf("-- the tool rack\n");
        Check(FpLowBack(0.12f, -0.6f, 0.32f, 0, false), "right hand behind the lower back"); Check(FpLowBack(-0.12f, -0.6f, 0.32f, 0, false), "left hand"); Check(!FpLowBack(0.28f, -0.75f, 0.08f, 0, false), "arms hanging at the sides: no");
        Check(!FpLowBack(0.25f, -0.4f, -0.3f, 0, false) && !FpLowBack(0.15f, -0.1f, 0.3f, 0, false), "in front, over the shoulder: no"); Check(FpLowBack(0.1f, -0.5f, 0.2f, 0, true) && !FpLowBack(0.1f, -0.5f, 0.2f, 0, false), "no flicker at the edge");
        Check(FpLowBack(-0.32f, -0.6f, 0.12f, kFpPi / 2, false), "the same when the player faces right in the room");
        FpTorso b; b.Step(0, 0.01f); for (int i = 0; i < 50; ++i) b.Step(-0.8f, 0.01f); Check(!FpLowBack(0.28f, -0.75f, 0.08f, b.yaw, false), "a half second glance aside, arms hanging: no", b.yaw);
        for (int i = 0; i < 1000; ++i) b.Step(-2.0f, 0.01f); Check(std::fabs(b.yaw + 2.0f) < 0.05f, "turned round for good: the body too", b.yaw);
    }
    {
        float q[4] = {0, std::sin(0.77f), 0, std::cos(0.77f)}, p[3] = {0.3f, 1.6f, -0.2f}; FpFaceFrom(1.54f, 0.3f, -0.2f, q, p);  // FP66: the page's front is where he faced
        Check(std::fabs(q[1]) < 1e-5f && std::fabs(q[3]) > 0.9999f && std::fabs(p[0]) < 1e-5f && std::fabs(p[2]) < 1e-5f && p[1] == 1.6f, "a page away from Sam: straight ahead when it opens");
        float r[4] = {0, std::sin(0.77f), 0, std::cos(0.77f)}, s[3] = {0.3f - std::sin(1.54f), 1.6f, -0.2f - std::cos(1.54f)}; FpFaceFrom(1.54f, 0.3f, -0.2f, r, s); Check(std::fabs(s[0]) < 1e-5f && std::fabs(s[2] + 1) < 1e-5f, "  a step to where he looks is a step into it");
    }
    {
        printf("-- the view to Sam's front\n");
        auto run = [](float gaze, float s0, float s1, bool cut, float* most) { FpFront f; f.Start(gaze); float v = 0, big = 0; for (int i = 0; i < 400; ++i) { const float sam = s0 + (s1 - s0) * std::min(1.0f, i / 80.0f); const float d = f.Step(FpWrap(sam), cut, false, 0.0125f); v += d; big = std::max(big, std::fabs(d)); } *most = big; return f.on ? 99.0f : v; };
        float m; Check(std::fabs(run(0.07f, 3.14f, 3.14f, true, &m) - 3.07f) < 0.02f && m > 3.0f, "private room, his back to the view: round at once", m);
        Check(std::fabs(run(0, 0.2f, 1.2f, false, &m) - 1.2f) < 0.05f && m < 0.1f, "ladder, he turns to it: comes round smoothly", m);
        Check(std::fabs(std::fabs(run(3.0f, 3.0f, 6.2f, false, &m)) - 3.2f) < 0.06f && m < 0.2f, "down from the top, half a turn: one way round", m);
        Check(run(1.0f, 1.1f, 1.1f, false, &m) == 0, "nearly right already: nothing moves");
        FpFront f; f.Start(0); f.Step(1, false, false, 0.01f); Check(f.Step(1, false, true, 0.01f) == 0 && !f.on, "the player turns with the stick: his choice");
        auto turns = [](float sam, float gaze, float stick, int n, FpRound& r) { int k = 0; for (int i = 0; i < n; ++i) k += r.Step(sam, gaze, stick, 0.0125f); return k; };
        FpRound a, b, c, e; Check(turns(1.55f, -1.3f, 0, 200, a) == 1 && turns(1.55f, -1.3f, 0, 200, a) == 0, "rope, he hangs facing the wall: the view comes round once");
        Check(turns(1.55f, -1.3f, 1, 200, b) == 0 && turns(1.55f, -1.3f, 0, 60, b) == 1, "  not while the stick is pushed, after it"); Check(turns(1.55f, 1.0f, 0, 200, c) == 0, "  he faces where the player looks: nothing");
        int k = 0; for (int i = 0; i < 200; ++i) k += e.Step(FpWrap(i * 0.05f), -1.3f, 0, 0.0125f); Check(k == 0, "  not while he still spins");
    }
    { FpRide r; float view = 0.0f; auto go = [&](float sam, float secs) { for (int i = 0; i < int(secs * 72); ++i) view = FpWrap(view + r.Step(true, 1.57f, sam, true, view, false, 1 / 72.0f)); };
      go(0.0f, 2); go(1.57f, 3); Check(r.settled && std::fabs(FpWrap(view - 1.57f)) < 0.05f, "truck: he pauses sideways, then sits: the view ends up ahead", view);
      go(0.9f, 0.1f); r.since = 60; r.settled = true; r.rel = 0; view = 0.5f; go(0.9f, 3); Check(std::fabs(view - 0.5f) < 0.01f, "  later he may lean: the view is the player's", view); }
    printf("-- FP69: the shoulders\n");
    {
        using namespace fpbody; const Size z; const float eye[3] = {0, 1.6f, 0}; auto at = [&](float hd, float lx, float ly, float lz, float rx, float ry, float rz) { const float h[2][3] = {{lx, ly, lz}, {rx, ry, rz}}; float y = hd; for (int i = 0; i < 40; ++i) y = Shoulders(z, eye, hd, h, y); return y * 57.2958f; };
        float v = at(0, -0.75f, 1.35f, 0.08f, 0.75f, 1.35f, 0.08f); Check(std::fabs(v) < 3, "arms out: straight ahead", v);
        v = at(0, -0.65f, 1.35f, -0.30f, 0.65f, 1.35f, 0.45f); Check(v > 15 && v < 45, "arms out, turned right, the head still ahead: right", v);
        v = at(0.8f, -0.25f, 0.85f, 0.05f, 0.25f, 0.85f, 0.05f); Check(std::fabs(v) < 20, "head turned 46 to the right, arms hanging: the shoulders stay nearly ahead", v);
        v = at(0, -0.25f, 0.85f, 0, 0.20f, 1.35f, -0.60f); Check(v < -8 && v > -60, "right hand reaches ahead: the right shoulder comes along", v);
        v = at(0, 0.10f, 1.3f, -0.25f, -0.10f, 1.3f, -0.25f); Check(std::fabs(v) < 25, "hands crossed: not turned round", v);
        Chest c; const float h[2][3] = {{-0.25f, 0.85f, 0.05f}, {0.25f, 0.85f, 0.05f}}; c.Step(z, eye, 0, h, 0.014f); float big = 0, was = c.yaw; for (int i = 0; i < 200; ++i) { c.Step(z, eye, 0.8f, h, 0.014f); big = std::max(big, std::fabs(c.yaw - was)); was = c.yaw; } Check(c.yaw > 0.3f && c.yaw < 0.62f && big < 0.06f, "the chest: half way between, smoothly", c.yaw);
        Learn l; l.Start(10); int is = 0; double t = 10; const float r[2][3] = {{-0.25f, 0.9f, 0}, {0.25f, 0.9f, 0}}, p[2][3] = {{-0.80f, 1.38f, 0.1f}, {0.82f, 1.36f, 0.1f}}; for (int i = 0; i < 100; ++i) is = std::max(is, l.Step(t += 0.014, true, eye, 0, r)); Check(is == 0 && l.on, "calibration: arms down, waits", is);
        for (int i = 0; i < 200 && l.on; ++i) is = l.Step(t += 0.014, true, eye, 0, p); Check(is == 2 && std::fabs(l.got.span - 1.62f) < 0.01f && std::fabs(l.got.drop - 0.23f) < 0.01f, "  the T pose held: learnt", l.got.span);
        l.Start(100); is = 0; for (double s = 100; s < 130 && l.on; s += 0.1) is = l.Step(s, true, eye, 0, r); Check(is == 3, "  never: given up", is);
        FpTwist w; float by = 0; for (int i = 0; i < 200; ++i) by = w.Step(0, 0, 0.014f, true, 0.09f, 0.5f); Check(std::fabs(by - 0.41f) < 0.02f, "the drawn chest goes to the shoulders", by);
    }
    printf("-- FP70: the scanner\n");
    for (float side : {1.0f, -1.0f}) for (float gaze : {0.0f, 2.9f, -2.0f}) {
        FpOdr o; const float eye[3] = {0.02f, -0.03f, 1.70f}; float out[3];
        // places as the game has them (read live), on a body that faces `body`
        auto at = [&](float body, float ahead, float left, float up, float* r) { r[0] = std::cos(body) * ahead - side * std::sin(body) * left; r[1] = std::sin(body) * ahead + side * std::cos(body) * left; r[2] = up; };
        auto go = [&](float body, float ahead, float left, float up, bool view, float secs) { float b[3], a[3]; at(body, ahead, left, up, b); at(body, -0.02f, 0.22f, 1.32f, a); for (int i = 0; i < int(secs * 72); ++i) o.Step(b, a, eye, gaze, side, view, 34 / 57.2958f, 1 / 72.0f); o.Place(b, out); return side * FpWrap(std::atan2(out[1] - eye[1], out[0] - eye[0]) - gaze) * 57.2958f; };
        float b[3]; at(gaze, -0.11f, 0.26f, 1.24f, b); go(gaze, -0.11f, 0.26f, 1.24f, true, 1); Check(!o.works && std::fabs(out[0] - b[0]) + std::fabs(out[1] - b[1]) + std::fabs(out[2] - b[2]) < 0.001f, "folded: where the game has it", out[2]);
        float l = go(gaze, 0.05f, 0.30f, 1.68f, true, 1.5f); Check(o.works && std::fabs(l - 34) < 1.5f, "working: 34 degrees left of the look", l);
        const float far_ = std::sqrt((out[0] - eye[0]) * (out[0] - eye[0]) + (out[1] - eye[1]) * (out[1] - eye[1])); Check(far_ > 0.42f && out[2] > 1.58f && out[2] < 1.74f, "  an arm's length away, at eye height", far_);
        l = go(gaze - side * 1.2f, 0.05f, 0.30f, 1.68f, true, 1.5f); Check(l < 35, "  the look turned far to the left: not past the edge", l);
        l = go(gaze + side * 1.5f, -0.05f, 0.30f, 1.68f, true, 1.5f); Check(std::fabs(l - 34) < 1.5f, "  the look turned far to the right: still seen", l);
        l = go(gaze, 0.05f, 0.30f, 1.68f, false, 1.5f); at(gaze, 0.05f, 0.30f, 1.68f, b); Check(std::fabs(out[0] - b[0]) + std::fabs(out[1] - b[1]) < 0.003f && o.act > 0.99f, "choice on the shoulder: where the game has it", l);
        go(gaze, 0.05f, 0.30f, 1.68f, true, 1.5f); float big = 0, was[3]; memcpy(was, out, 12); for (int i = 0; i < 144; ++i) { const bool up = i > 20 && i < 90; go(gaze, 0.05f, 0.30f, up ? 1.24f : 1.68f, true, 1.01f / 72); if (i != 21 && i != 90 && i) for (int k = 0; k < 3; ++k) big = std::max(big, std::fabs(out[k] - was[k])); memcpy(was, out, 12); } Check(big < 0.10f, "  folds and unfolds without a jump", big);
    }
    printf("%d failed\n", g_bad);
    return g_bad != 0;
}
