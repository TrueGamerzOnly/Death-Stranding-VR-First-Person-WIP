// FP62: a weapon held with both hands. The barrel goes with the line from the right hand to the left one, the roll stays the right hand's; with the weapon at the
// shoulder a third point steadies it (a stock that is not there). No game code (test/fp_stock_test.cpp). Headset space: x right, y up, -z ahead; q = x y z w.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
namespace fpstock {
static inline void Rot(const float* q, const float* v, float* o) {
    const float t[3] = {2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])};
    const float r[3] = {v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1], v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2], v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]}; memcpy(o, r, 12);
}
static inline void Back(const float* q, const float* v, float* o) { const float c[4] = {-q[0], -q[1], -q[2], q[3]}; Rot(c, v, o); }
static inline void Mul(const float* a, const float* b, float* o) {  // first b, then a
    const float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    const float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]); for (int i = 0; i < 4; ++i) o[i] = r[i] / l;
}
static inline float Len(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
// The shortest turn that takes a to b, part w of it. Returns the whole angle.
static inline float Swing(const float* a, const float* b, float w, float* o) {
    const float la = Len(a), lb = Len(b); o[0] = o[1] = o[2] = 0; o[3] = 1; if (la < 0.03f || lb < 0.03f) return 0;
    float e[3] = {(a[1] * b[2] - a[2] * b[1]) / la / lb, (a[2] * b[0] - a[0] * b[2]) / la / lb, (a[0] * b[1] - a[1] * b[0]) / la / lb};
    const float s = Len(e), c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / la / lb, ang = std::atan2(s, c); if (s < 1e-6f) return ang;
    const float h = ang * w * 0.5f, k = std::sin(h) / s; for (int i = 0; i < 3; ++i) o[i] = e[i] * k; o[3] = std::cos(h); return ang;
}
struct Stock {
    // two: how much the line between the hands counts (a handgun's hands are together: nothing); at: the shoulder's part
    bool on = false, near_ = false; float two = 0, at = 0, line[3] = {}, butt[3] = {};
    // q: where the right hand points, in and out. R, L: the hands. S: the shoulder, null: not known. Taking hold never moves the barrel: the line as it is then is the weapon's.
    void Step(bool hold, float* q, const float* R, const float* L, const float* S, float dt) {
        if (!hold) { on = near_ = false; at = 0; return; }
        float d[3], p[3], r[4]; for (int k = 0; k < 3; ++k) d[k] = L[k] - R[k];
        if (!on) { on = true; near_ = false; at = 0; Back(q, d, line); two = std::clamp((-line[2] - 0.10f) / 0.10f, 0.0f, 1.0f); }
        if (two <= 0) return;
        Rot(q, line, p); const float off = Swing(p, d, two, r); if (off > 1.2f) { Back(q, d, line); return; }  // 70 degrees: that is no weapon in both hands any more
        Mul(r, q, q);
        const float reach = S ? std::sqrt((R[0] - S[0]) * (R[0] - S[0]) + (R[1] - S[1]) * (R[1] - S[1]) + (R[2] - S[2]) * (R[2] - S[2])) : 9.0f;
        const bool now = near_ ? reach < 0.42f : reach < 0.36f; at = std::clamp(at + (now ? dt : -dt) * 4.0f, 0.0f, 1.0f);
        if (!S) { near_ = false; return; }
        for (int k = 0; k < 3; ++k) d[k] = L[k] - S[k];
        float b[3]; Back(q, d, b); if (!near_) memcpy(butt, b, 12); near_ = now;
        const float e = 1.0f - std::exp(-dt / 0.8f); for (int k = 0; k < 3; ++k) butt[k] += (b[k] - butt[k]) * e;  // the shoulder steadies what is quick, it does not steer: it is only guessed from the head
        Rot(q, butt, p); Swing(p, d, 0.45f * at * two, r); Mul(r, q, q);
    }
};
}
