// First person from Sam's head (personal test version on top of Death Stranding VR by scubasteve2365, MIT licence).
// The view's own heading, the stick mapping, the head's place and the body's turn, without any game code, so they can be tested on
// their own (test/fp_math_test.cpp).
//
// Yaw is atan2(forward.y, forward.x), z up. hand = +1 when the camera's right is (forward.y, -forward.x), else -1.
// Offsets are hand * (wanted yaw - game camera yaw): positive when the wanted direction is to the left of the game camera.
#pragma once
#include <algorithm>
#include <cmath>

static constexpr float kFpPi = 3.14159265f;
// A head pose (quaternion x y z w, place x y z) seen from a front that is turned by yaw and stands at x, z.
static inline void FpFaceFrom(float yaw, float x, float z, float* q, float* p) {
    const float s = std::sin(-yaw * 0.5f), c = std::cos(-yaw * 0.5f), a[4] = {q[0], q[1], q[2], q[3]}, dx = p[0] - x, dz = p[2] - z, S = std::sin(-yaw), C = std::cos(-yaw);
    q[0] = c * a[0] + s * a[2]; q[1] = c * a[1] + s * a[3]; q[2] = c * a[2] - s * a[0]; q[3] = c * a[3] - s * a[1];
    p[0] = C * dx + S * dz; p[2] = -S * dx + C * dz;
}
static inline float FpWrap(float a) {
    if (a > -kFpPi && a <= kFpPi) return a;  // untouched, so a heading at rest does not drift by rounding
    a = std::fmod(a + kFpPi, 2.0f * kFpPi);
    if (a < 0) a += 2.0f * kFpPi;
    return a - kFpPi;
}
// Where a direction meets the HUD panel, from the middle (0) to its edges (-1..1, y up). v: x right, y up, z back, from the head at o,
// both in the room; for a panel held in front of the face v is in the head's own axes and o is 0. False: behind the player.
struct FpPanel { float w = 1.6f, x = 0, y = 0, d = 1.8f; };
static inline bool FpOnPanel(const float v[3], const float o[3], const FpPanel& p, float out[2]) {
    const float ahead = -v[2], far_ = p.d + o[2];
    if (ahead < 1e-3f || far_ < 0.05f || p.w < 0.05f) return false;
    const float k = far_ / ahead;
    out[0] = (o[0] + v[0] * k - p.x) / (p.w * 0.5f);
    out[1] = (o[1] + v[1] * k - p.y) / (p.w * 9.0f / 32.0f);
    return true;
}
static inline float FpDead(float v, float dead) {
    const float m = std::fabs(v);
    return m <= dead ? 0.0f : (v < 0 ? -1.0f : 1.0f) * std::min((m - dead) / (1.0f - dead), 1.0f);
}

// Pushes one axis of the game's camera with its stick until it points where it should. err and moved (this frame, radians) are both
// in the direction the axis turns with a positive stick.
struct FpSteer {
    float corr = 0, sign = 1;  // sign -1 once the game turned out to turn the other way (inverted in its settings)
    int flips = 0, wrong = 0;  // wrong: times in a row it went against the stick; one alone can be the game swinging its camera (the map)
    bool off = false, pushing = false, sure = false;
    float watchT = 0, went = 0, late = 0, stuck = 0;  // late: the push as the camera feels it, some frames later
    void Stop() { corr = 0; stuck = 0; pushing = false; }
    void Step(float err, float moved, float dt, float start, float stop, float gain, float along = 0, float extra = 0) {  // along: the part of moved the view went too; extra: more push per radian beyond 6 degrees
        if (off) { Stop(); return; }
        // Does the axis go the way it was pushed? Compared with the late push, over time actually pushed; settled once seen.
        late += (corr - late) * (1.0f - std::exp(-dt / 0.15f));
        if (!sure && std::fabs(late) > 0.15f) {
            watchT += dt;
            went += late < 0 ? -moved : moved;  // positive: it turns the way of the stick
            if (watchT > 0.6f) {
                if (went * sign > 0.10f) sure = true;
                else if (went * sign < -0.10f && ++wrong >= 2) { wrong = 0; sign = -sign; Stop(); late = 0; if (++flips >= 4) off = true; }
                watchT = went = 0;
            }
        }
        // Where the game camera will be a moment later: it keeps turning after the stick is let go (eased, and some frames late).
        const float rate = dt > 0 ? (moved - along) / dt : 0.0f;
        const float ahead = std::fabs(err) > 0.35f ? err : err - std::clamp(rate * 0.12f, -0.3f, 0.3f);
        const float m = std::fabs(ahead);
        if (pushing ? m < stop : m > start) pushing = !pushing;
        if (!pushing) { Stop(); return; }
        const float dir = ahead < 0 ? -1.0f : 1.0f;
        // The game takes no notice of a small push while aiming (12-29: 0.27 and 0.32 for seconds, nothing moved): more until it goes.
        if (extra > 0) stuck = std::fabs(rate) < 0.02f ? std::min(stuck + dt * 0.8f, 0.35f) : std::max(stuck - dt * 1.5f, 0.0f);
        corr = sign * dir * std::min(0.22f + stuck + gain * m + extra * std::max(m - 0.10f, 0.0f), 1.0f);
    }
};

struct FpInput {
    float dt = 0;          // seconds
    float gameYaw = 0, gamePitch = 0;
    float hand = 1;
    float rx = 0;          // the player's right stick, right is positive
    float headRight = 0;   // how far the head is turned to the right of the view's heading
    float headPitch = 0;   // up is positive
    float aimYaw = 0, aimPitch = 0;  // added while aiming: the game camera stands elsewhere and must look at the same point
    bool byHand = false;   // aiming where the right hand points, not where the head looks
    float pointRight = 0, pointPitch = 0;  // the hand's direction, as headRight and headPitch
    bool padFresh = false; // a pad was read lately; without one the view follows the game camera (mouse)
    bool aim = false;      // left trigger held
    bool ride = false;     // in a vehicle: the game's camera and the left stick are left alone
    float carry = 0;       // what the vehicle turned this frame, added to the view
    bool wheel = false;    // D-pad held: the right stick picks from a wheel, it does not turn
};
struct FpTurn {
    float turnSpeed = 120.0f * kFpPi / 180.0f;  // full stick, radians per second
    float viewYaw = 0, lastGameYaw = 0, lastGamePitch = 0;
    float gazeYaw = 0;     // where the head looks
    float aimAt = 0;       // where the game's camera is sent: the head's direction, or the hand's while aiming by hand
    float offset = 0;      // gaze from the game camera: turns the left stick
    float quiet = 0;       // seconds without a pad, in frames that really ran (a freeze counts as one short frame)
    float lateRx = 0;      // the player's stick as the game's camera feels it, some frames later
    FpSteer yaw, pitch;

    void Reset(float gameYaw, float gamePitch = 0) {
        viewYaw = lastGameYaw = gazeYaw = gameYaw;
        lastGamePitch = gamePitch;
        offset = 0;
        yaw.Stop(); pitch.Stop();
    }
    void Rest() { yaw.Stop(); pitch.Stop(); yaw.late = pitch.late = lateRx = 0; yaw.watchT = yaw.went = pitch.watchT = pitch.went = 0; yaw.wrong = pitch.wrong = 0; }  // a menu is open: what the camera does now is not ours
    void Step(const FpInput& in) {
        const float dt = std::clamp(in.dt, 0.0f, 0.1f);
        const float gy = FpWrap(in.gameYaw - lastGameYaw), gp = in.gamePitch - lastGamePitch;
        lastGameYaw = in.gameYaw; lastGamePitch = in.gamePitch;
        viewYaw = FpWrap(viewYaw + in.carry);
        quiet = in.padFresh ? 0.0f : quiet + dt;
        if (!in.padFresh && quiet < 1.0f) {  // the game stood still for a moment: the view stays. The game camera looks where the head looks, its heading would add the head's turn (FP51)
            gazeYaw = FpWrap(viewYaw - in.hand * in.headRight);
            offset = in.ride ? 0.0f : in.hand * FpWrap(gazeYaw - in.gameYaw);
            yaw.Stop(); pitch.Stop();
            return;
        }
        if (!in.padFresh) { viewYaw = in.gameYaw; gazeYaw = FpWrap(viewYaw - in.hand * in.headRight); offset = 0; yaw.Stop(); pitch.Stop(); return; }
        const float rx = in.wheel ? 0.0f : FpDead(in.rx, 0.12f);
        // Aiming: the stick turns the game's camera and the view goes exactly as far as the stick turned that, so the shot stays where
        // the player looks. Of the camera's movement only the stick's share counts, the rest is the steering after the head.
        lateRx += (rx - lateRx) * (1.0f - std::exp(-dt / 0.15f));
        float along = 0;
        if (in.aim) {
            const float all = lateRx + yaw.late;
            // Together they may ask for more than a full stick. The head comes first then: the view only gets what is left, so the
            // game's camera can catch up instead of staying behind for as long as the stick is held.
            const float felt = std::clamp(all, -1.0f, 1.0f), mine = lateRx > 0 ? std::clamp(felt - std::max(yaw.late, 0.0f), 0.0f, lateRx) : std::clamp(felt - std::min(yaw.late, 0.0f), lateRx, 0.0f);
            if (std::fabs(lateRx) > 0.03f && lateRx * all > 0) { along = gy * std::clamp(std::fabs(yaw.late) > 0.02f && yaw.late * lateRx > 0 ? mine / felt : lateRx / all, 0.0f, 1.0f); viewYaw = FpWrap(viewYaw + along); }
        } else viewYaw = FpWrap(viewYaw - in.hand * turnSpeed * rx * (0.4f + 0.6f * std::fabs(rx)) * dt);
        gazeYaw = FpWrap(viewYaw - in.hand * in.headRight);
        offset = in.hand * FpWrap(gazeYaw - in.gameYaw);
        const bool byHand = in.aim && in.byHand;
        aimAt = byHand ? FpWrap(viewYaw - in.hand * in.pointRight) : gazeYaw;
        if (in.ride) offset = 0;
        if (in.wheel || in.ride) { yaw.Stop(); pitch.Stop(); return; }
        // Positive stick turns right: yaw goes against hand.
        const float ey = -in.hand * FpWrap(aimAt + (in.aim ? in.aimYaw : 0.0f) - in.gameYaw);
        yaw.Step(ey, -in.hand * gy, dt, in.aim ? 0.020f : 0.06f, in.aim ? 0.008f : 0.025f, 1.6f, -in.hand * along, in.aim ? 1.8f : 0.0f);
        const float wantP = in.aim ? std::clamp((byHand ? in.pointPitch : in.headPitch) + in.aimPitch, -1.0f, 1.0f) : std::clamp(in.headPitch, -0.6f, 0.3f);
        pitch.Step(wantP - in.gamePitch, gp, dt, in.aim ? 0.020f : 0.14f, in.aim ? 0.008f : 0.05f, 1.6f, 0, in.aim ? 1.8f : 0.0f);
    }
};

// The left stick in the wanted directions -> in the game camera's directions.
static inline void FpRotateStick(float offset, float& x, float& y) {
    const float c = std::cos(offset), s = std::sin(offset);
    const float nx = x * c - y * s, ny = y * c + x * s;
    x = std::clamp(nx, -1.0f, 1.0f);
    y = std::clamp(ny, -1.0f, 1.0f);
}

// Keeps the player's neck over Sam's. Headset space: x right, z back (metres). Leaning works up to kLean; further away, or slowly
// over time, the centre comes along, so the player never stays beside the body.
struct FpNeck {
    static constexpr float kEye = 0.10f, kLean = 0.22f;  // eyes in front of the neck
    float cx = 0, cy = 0, cz = 0;
    bool have = false;
    float ox = 0, oy = 0, oz = 0;  // taken off the headset's position
    void Step(float px, float py, float pz, float gx, float gz, float dt) {  // gx, gz: where the head looks, level, length 1
        const float nx = px - gx * kEye, nz = pz - gz * kEye;
        if (!have) { cx = nx; cy = py; cz = nz; have = true; }
        float dx = nx - cx, dz = nz - cz;
        const float r = std::sqrt(dx * dx + dz * dz);
        if (r > kLean) { const float k = 1.0f - kLean / r; cx += dx * k; cz += dz * k; dx = nx - cx; dz = nz - cz; }
        const float slow = 1.0f - std::exp(-std::clamp(dt, 0.0f, 0.1f) / 4.0f);
        cx += dx * slow; cz += dz * slow;
        const float dy = py - cy;
        if (std::fabs(dy) > 0.45f) cy = py - (dy < 0 ? -0.45f : 0.45f);
        ox = cx + gx * kEye; oy = cy; oz = cz + gz * kEye;
    }
};

// In a vehicle: the view turns with it, and once Sam sits still in it (getting on is over) the view is brought round to where he faces,
// one time. Returns what to add to the view's heading this frame.
struct FpRide {
    bool on = false, settled = false;
    float last = 0, rel = 0, still = 0, left = 0, since = 0;
    float Step(bool ride, float vehYaw, float samYaw, bool haveSam, float viewYaw, bool stick, float dt) {
        if (!ride) { on = false; return 0; }
        dt = std::clamp(dt, 0.0f, 0.1f);
        if (!on) { on = true; settled = false; last = vehYaw; rel = FpWrap(samYaw - vehYaw); still = 0; left = 0; since = 0; return 0; }
        since += dt;
        float carry = FpWrap(vehYaw - last);
        last = vehYaw;
        if (std::fabs(carry) > 0.6f) carry = 0;  // put somewhere else, not driven
        // FP69: in a truck Sam pauses facing sideways on his way in, and only then turns to the wheel: look again
        if (settled && haveSam && since < 10 && std::fabs(FpWrap(FpWrap(samYaw - vehYaw) - rel)) > 0.35f) { settled = false; still = left = 0; }
        if (!settled && haveSam) {
            const float r = FpWrap(samYaw - vehYaw);
            if (std::fabs(FpWrap(r - rel)) > 0.10f) { rel = r; still = 0; }
            still += dt;
            if (still > 0.6f) { settled = true; left = 1.0f; }
        }
        if (left > 0 && haveSam) {
            left -= dt;
            const float d = FpWrap(samYaw - viewYaw - carry);
            if (stick || std::fabs(d) < 0.02f) left = 0; else carry += d * (1.0f - std::exp(-dt / 0.15f));
        }
        return carry;
    }
};

// The vehicle's slope and lean, put on the level view. mode 0 none, 1 up and down only, 2 leaning sideways too.
struct FpTilt {
    float pitch = 0, roll = 0, yaw = 0;
    bool on = false;
    void Step(bool ride, const float* f, const float* u, int mode, bool settled, float dt) {
        float wp = 0, wr = 0;
        if (ride && mode && u[2] > 0.2f && std::fabs(f[2]) < 0.95f) {
            yaw = std::atan2(f[1], f[0]);
            wp = std::asin(std::clamp(f[2], -1.0f, 1.0f));
            const float c = std::cos(yaw), s = std::sin(yaw), sp = std::sin(wp), cp = std::cos(wp);
            if (mode == 2) wr = std::clamp(std::atan2(u[0] * s - u[1] * c, -sp * (c * u[0] + s * u[1]) + cp * u[2]), -1.0f, 1.0f);
        }
        const float k = 1.0f - std::exp(-std::clamp(dt, 0.0f, 0.1f) / (ride && settled ? 0.04f : 0.20f));  // bumps come through, rattling does not
        pitch += (wp - pitch) * k; roll += (wr - roll) * k;
        on = std::fabs(pitch) > 0.001f || std::fabs(roll) > 0.001f;
        if (!on && !ride) pitch = roll = 0;
    }
    void Apply(float* v) const {  // a direction of the level view -> the same one on the slope
        const float c = std::cos(yaw), s = std::sin(yaw), sp = std::sin(pitch), cp = std::cos(pitch), sr = std::sin(roll), cr = std::cos(roll);
        const float a = c * v[0] + s * v[1], r = s * v[0] - c * v[1], z = v[2];  // along, right, up
        const float r2 = r * cr + z * sr, z2 = z * cr - r * sr, a2 = a * cp - z2 * sp;
        v[2] = a * sp + z2 * cp; v[0] = c * a2 + s * r2; v[1] = s * a2 - c * r2;
    }
};

// The upper body stays with the player (FP33). The game turns Sam to where he walks; his legs are left alone, the body above them is twisted back
// towards the player's front, up to kMost from the legs. Turn: how far the chest is turned from the game's. Apart: how far the legs point away from
// the view, signed the way the view has to go to come closer.
// FP74: where a hand points: f ahead of it, u up of it, in the room (y up, -z ahead). Steeper than 53 degrees down the back of the hand tells the direction more and
// more, so straight down at his own feet, and a little past it, the direction stays (seen 12-30: the aim went to the horizon at 90, Sam turned right round at 110).
static inline bool FpPoint(const float f[3], const float u[3], float* right, float* pitch) {
    float w = std::clamp((-f[1] - 0.80f) / 0.12f, 0.0f, 1.0f); w = w * w * (3 - 2 * w);
    const float x = f[0] * (1 - w) + u[0] * w, z = f[2] * (1 - w) + u[2] * w, h = std::sqrt(x * x + z * z);
    if (h < 0.10f) return false;
    *right = std::atan2(x, -z); *pitch = std::asin(std::clamp(f[1], -1.0f, 1.0f));
    if (w > 0 && f[0] * x + f[2] * z < 0) *pitch = -kFpPi / 2;  // past straight down
    return true;
}
struct FpTwist {
    static constexpr float kMost = 1.4f, kAll = 2.0f;  // 80 and 115 degrees
    float at = 0, w = 0, d = 0, tw = 0, last = 0; bool on = false;
    float Weight() const { return w * w * (3 - 2 * w); }
    float Apart() const { return on && w > 0 ? d : 0.0f; }
    float Step(float gameYaw, float gazeYaw, float dt, bool allowed, float zone, float lean = 0) {  // lean: the chest's own middle, off the look (FP69)
        dt = std::clamp(dt, 0.0f, 0.1f);
        const float now = FpWrap(gameYaw - gazeYaw);
        if (!on) { on = true; w = 0; last = gameYaw; d = now; }
        if (w == 0) { tw = 0; d = now; }
        w = std::clamp(w + (allowed ? dt : -dt) * 4.0f, 0.0f, 1.0f);
        d += FpWrap(now - d); if (std::fabs(d) > 4.0f) d = now;  // straight behind: he stays turned round the way he went
        const float want = std::clamp(std::clamp(d - lean, -zone, zone) - (d - lean), -kMost, kMost);
        tw -= FpWrap(gameYaw - last); last = gameYaw;  // the chest stays where it was while the legs turn
        tw = std::clamp(tw + (want - tw) * (1.0f - std::exp(-dt / 0.12f)), -kMost, kMost);
        at = FpWrap(gameYaw + tw);
        return tw * Weight();
    }
};
// Walking backwards: the view comes round all the way to Sam's front (FP35; up to FP34 it stopped 115 degrees short). He keeps his course meanwhile and
// as long as the stick stays back. Once there the view is the player's own again, until the stick is moved to another side behind.
struct FpSwing {
    float speed = 0, swung = 0, from = 0, rest = 0, there = 0; bool latched = false, follow = false;  // swung: what the left stick must not follow
    float Step(float apart, float stick, float dir, bool allowed, float dt) {
        dt = std::clamp(dt, 0.0f, 0.1f);
        rest = stick < 0.15f ? rest + dt : 0.0f;
        if (rest > 0.15f) { swung = speed = 0; latched = follow = false; return 0; }
        const float side = std::fabs(FpWrap(dir)), gap = std::fabs(apart);
        if (rest == 0 && latched && side < 1.3f) { swung = 0; latched = follow = false; }  // ahead or aside again: as the player sees it, at once
        if (rest == 0 && allowed && !follow && side > 1.8f && (latched ? gap > 0.2f && std::fabs(FpWrap(dir - from)) > 0.35f : gap > FpTwist::kAll)) { latched = follow = true; from = dir; there = 0; }
        there = follow && gap < 0.06f ? there + dt : 0.0f;  // he may only be turning past
        if (there > 0.2f) { follow = false; from = dir; }
        const float want = follow && allowed && rest == 0 ? std::clamp(apart * 4.0f, -1.9f, 1.9f) : 0.0f;
        speed += (want - speed) * (1.0f - std::exp(-dt / 0.12f));
        if (std::fabs(speed) < 0.002f) speed = 0;
        const float c = speed * dt;
        if (latched) swung += c;
        return c;
    }
};
// How fast the eyes go after Sam's head: steps and breathing are taken in softly, a real move (crouching, stumbling, starting to run) at once.
static inline float FpEase(float gap) { return 0.16f + (0.03f - 0.16f) * std::clamp((std::fabs(gap) - 0.01f) / 0.06f, 0.0f, 1.0f); }
// How far Sam tips over, in radians, positive to his right: the line from hips to neck, against how he usually holds himself.
struct FpLean {
    float usual = 0; bool have = false;
    float Step(float side, float up, float dt) {
        if (!(up > 0.15f)) { have = false; return 0; }
        const float a = std::atan2(side, up);
        if (!have) { have = true; usual = a; }
        const float d = a - usual;
        usual += d * (1.0f - std::exp(-std::clamp(dt, 0.0f, 0.1f) / (std::fabs(d) > 0.08f ? 12.0f : 2.0f)));
        return d;
    }
};

// How well a package fits a hand (smaller is better, below 0: not this one). The hand points along dir; standing up, a package on the ground is
// out of the arm's reach, so what the hand points at up to 1.6 m away counts too. kept: it was this hand's a moment ago.
static inline float FpReach(const double* hand, const float* dir, const double* at, bool kept, float* far_) {
    float v[3], a = 0, d = 0, s = 0;
    for (int k = 0; k < 3; ++k) { v[k] = float(at[k] - hand[k]); a += v[k] * dir[k]; d += v[k] * v[k]; }
    a = std::clamp(a, 0.0f, 1.6f);
    for (int k = 0; k < 3; ++k) { const float x = v[k] - dir[k] * a; s += x * x; }
    s = std::sqrt(s); *far_ = std::sqrt(d);
    if (!(s < 0.28f + 0.15f * a + (kept ? 0.06f : 0.0f))) return -1;
    return std::max(s + 0.15f * a - (kept ? 0.08f : 0.0f), 0.0f);
}
// Which way the player's body faces in the room, from the head alone: a glance aside does not turn it, looking there for longer does.
// FP68: he gets on a ladder or a rope, or sits down in a private room: the view comes round once, so that where the player looks is where Sam faces. After that
// the player looks round freely. cut: the picture changed anyway, all at once. Step gives what to add to the view's heading.
struct FpFront {
    bool on = false; float turned = 0, gaze0 = 0, want = 0, sam = 0; double t = 0, still = 0;
    void Start(float gaze) { *this = FpFront{}; on = true; gaze0 = gaze; }
    float Step(float samYaw, bool cut, bool stick, float dt) {
        if (!on) return 0;
        if (stick) { on = false; return 0; }
        still = t > 0 && std::fabs(FpWrap(samYaw - sam)) < 0.02f ? still + dt : 0; sam = samYaw;
        want = t > 0 ? want + FpWrap(samYaw - gaze0 - want) : FpWrap(samYaw - gaze0);  // never the long way round while he turns
        t += dt;
        float d = want - turned; if (std::fabs(want) < 0.20f && turned == 0) d = 0;  // near enough: nothing moves
        if (!cut) d *= 1.0f - std::exp(-dt / 0.10f);
        turned += d;
        if ((still > 0.35 && std::fabs(want - turned) < 0.03f) || (still > 0.35 && turned == 0) || t > 2.5) on = false;
        return d;
    }
};
// On a rope he takes it with his back to the wall and turns to face it once he hangs: the view comes round once more, when he stays like that and the left stick is let go.
struct FpRound {
    bool used = false; float sam = 0; double still = 0;
    bool Step(float samYaw, float gaze, float stick, float dt) {
        if (used) return false;
        if (still <= 0 || std::fabs(FpWrap(samYaw - sam)) > 0.25f || stick > 0.2f || std::fabs(FpWrap(samYaw - gaze)) < 1.3f) { sam = samYaw; still = 1e-6; return false; }
        still += dt; if (still < 0.5) return false;
        return used = true;
    }
};
struct FpTorso {
    float yaw = 0; bool have = false;
    float Step(float head, float dt) {
        if (!have) { have = true; yaw = head; }
        const float d = FpWrap(head - yaw);
        return yaw = FpWrap(yaw + d * (1 - std::exp(-std::clamp(dt, 0.0f, 0.1f) / (std::fabs(d) > 1.2f ? 0.4f : 1.5f))));
    }
};
// The hand is behind the lower back, where the tool rack is. x right, y up, z back in the room, from the eyes. Arms hanging at the sides must not
// count (grips are squeezed there for balance), so it has to be well behind. was: it was there already.
static inline bool FpLowBack(float x, float y, float z, float torso, bool was) {
    const float ahead = x * std::sin(torso) - z * std::cos(torso), side = x * std::cos(torso) + z * std::sin(torso);
    return ahead < (was ? -0.16f : -0.24f) && ahead > -0.75f && std::fabs(side) < 0.42f && y < (was ? -0.30f : -0.35f) && y > -1.0f;
}
// The hand is behind the head at about shoulder height. was: it was there already.
static inline bool FpOverShoulder(const float* fromEye, const float* look, bool was) {
    const float l = std::sqrt(look[0] * look[0] + look[1] * look[1]);
    if (l < 0.25f) return false;
    const float ahead = (fromEye[0] * look[0] + fromEye[1] * look[1]) / l, d = fromEye[0] * fromEye[0] + fromEye[1] * fromEye[1] + fromEye[2] * fromEye[2];
    return ahead < (was ? 0.05f : -0.02f) && fromEye[2] > (was ? -0.40f : -0.33f) && d < 0.75f * 0.75f;
}

// Sam faces the way he walks. When the player looks well away from his front while he stands, he is turned on the spot. Returns the
// angle for this frame (same direction as yaw), 0: leave him.
struct FpBody {
    bool turning = false, gaveUp = false;
    float t = 0, from = 0;
    float Step(float bodyYaw, float gazeYaw, float dt, bool allowed, bool playerMoves) {
        const float d = FpWrap(gazeYaw - bodyYaw), m = std::fabs(d);
        if (playerMoves) gaveUp = false;
        if (!allowed || playerMoves || gaveUp) { turning = false; return 0; }
        if (!turning) { if (m < 0.60f) return 0; turning = true; t = 0; from = bodyYaw; }
        else if (m < 0.10f) { turning = false; return 0; }
        dt = std::clamp(dt, 0.0f, 0.1f);
        t += dt;
        if (t > 0.6f) {  // the game does not let him turn here: leave him alone until the player walks again
            if (std::fabs(FpWrap(bodyYaw - from)) < 0.10f) { gaveUp = true; turning = false; return 0; }
            t = 0; from = bodyYaw;
        }
        const float step = std::min(m, std::clamp(m * 4.0f, 0.5f, 3.0f) * dt);
        return d < 0 ? -step : step;
    }
};
