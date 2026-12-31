// FP69: which way the player's shoulders face, from the head and the two hands alone, and the player's own measures from a T pose (both arms straight out).
// The room's space: x right, y up, z back. Turns: 0 ahead, to the right positive.
#pragma once
#include <algorithm>
#include <cmath>
namespace fpbody {
struct Size { float span = 1.50f, drop = 0.25f, back = 0.08f; };  // metres: hand to hand, the hands under the eyes, the shoulders behind the eyes
static inline float Wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
constexpr float kHalf = 0.17f;  // the shoulder joint from the middle
// Where the shoulders face, before the look is mixed in. Arms that are stretched (also hanging down) show the line of the shoulders; bent ones only where the hands are.
static inline float Shoulders(const Size& z, const float* eye, float head, const float (*hand)[3], float now) {
    const float hx = std::sin(head), hz = -std::cos(head), cx = eye[0] - hx * z.back, cz = eye[2] - hz * z.back, arm = std::max(0.35f, z.span * 0.5f - kHalf);
    float far_ = 0; for (int h = 0; h < 2; ++h) {
        const float s = h ? kHalf : -kHalf, x = hand[h][0] - cx - std::cos(now) * s, y = hand[h][1] - (eye[1] - z.drop), w = hand[h][2] - cz - std::sin(now) * s;
        far_ = std::max(far_, std::sqrt(x * x + y * y + w * w) / arm);
    }
    const float a = std::clamp((far_ - 0.45f) / 0.50f, 0.0f, 1.0f), lx = hand[1][0] - hand[0][0], lz = hand[1][2] - hand[0][2];
    float px = lz * a, pz = -lx * a;  // a line from left to right faces a quarter turn to its left: (lz, -lx)
    const float along = px * hx + pz * hz;
    if (along < 0) { px -= along * hx; pz -= along * hz; }  // the hands are crossed: not turned round
    const float mx = (hand[0][0] + hand[1][0]) * 0.5f - cx, mz = (hand[0][2] + hand[1][2]) * 0.5f - cz, x = px + mx + hx * 0.15f, w = pz + mz + hz * 0.15f;
    if (x * x + w * w < 0.03f * 0.03f) return head;
    return Wrap(head + std::clamp(Wrap(std::atan2(x, -w) - head), -1.2f, 1.2f));
}
// The drawn chest: half way between where the player looks and where the shoulders face, eased.
struct Chest {
    bool have = false; float raw = 0, yaw = 0;
    float Step(const Size& z, const float* eye, float head, const float (*hand)[3], float dt) {
        if (!have) { have = true; raw = yaw = head; }
        raw = Shoulders(z, eye, head, hand, raw); const float want = Wrap(head + Wrap(raw - head) * 0.5f);
        return yaw = Wrap(yaw + Wrap(want - yaw) * (1.0f - std::exp(-std::clamp(dt, 0.0f, 0.1f) / 0.15f)));
    }
};
// The T pose: arms straight out, held still for two seconds. Step: 0 waiting, 1 holding, 2 learnt, 3 given up.
struct Learn {
    bool on = false; double from = 0, still = 0; float at[2][3] = {}, sum[3] = {}; int n = 0; Size got;
    void Start(double now) { *this = Learn{}; on = true; from = now; }
    float Left(double now) const { return still > 0 ? float(std::max(0.0, 2.0 - (now - still))) : 2.0f; }
    int Step(double now, bool ok, const float* eye, float head, const float (*hand)[3]) {
        if (!on) return 0;
        if (now - from > 25) { on = false; return 3; }
        const float hx = std::sin(head), hz = -std::cos(head), dx = hand[1][0] - hand[0][0], dz = hand[1][2] - hand[0][2], span = std::sqrt(dx * dx + dz * dz);
        const float right = (dx * -hz + dz * hx) / std::max(span, 0.01f), drop = eye[1] - (hand[0][1] + hand[1][1]) * 0.5f;
        const float back = -(((hand[0][0] + hand[1][0]) * 0.5f - eye[0]) * hx + ((hand[0][2] + hand[1][2]) * 0.5f - eye[2]) * hz);
        ok = ok && span > 1.05f && span < 2.30f && right > 0.85f && std::fabs(hand[0][1] - hand[1][1]) < 0.18f && drop > 0.02f && drop < 0.50f && std::fabs(back) < 0.35f;
        float moved = 0; for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) moved = std::max(moved, std::fabs(hand[h][k] - at[h][k]));
        if (!ok || still == 0 || moved > 0.06f) { for (int h = 0; h < 2; ++h) for (int k = 0; k < 3; ++k) at[h][k] = hand[h][k]; sum[0] = sum[1] = sum[2] = 0; n = 0; still = ok ? now : 0; return 0; }
        sum[0] += span; sum[1] += drop; sum[2] += back; ++n;
        if (now - still < 2 || n < 20) return 1;
        got.span = sum[0] / n; got.drop = sum[1] / n; got.back = std::clamp(sum[2] / n, 0.0f, 0.20f); on = false; return 2;
    }
};
}
