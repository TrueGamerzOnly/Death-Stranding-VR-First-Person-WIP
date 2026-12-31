// FP63: the rungs of a ladder. The game's own hands stand still on them, always in the same grip, and the rungs are 50 cm apart (measured 12-30: 0.501, 1.005, 1.504,
// 2.004, 2.503 ... along the ladder). So one resting hand of Sam's animation tells where all rungs are and how a hand sits there. No game code (test/fp_ladder_test.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
namespace fpladder {
constexpr float kStep = 0.5f;
struct Pose { double wrist[3]; float fingers[3], thumb[3]; };  // world; the directions are not scaled
struct Ladder {
    bool ok = false; float up[3] = {}, side[3] = {};  // along the ladder; to Sam's right
    // The game's own hand h in this frame. right: Sam's right. grip: false while his fingers may be on something else.
    void See(int h, const Pose& p, const float* right, double now) {
        if (now - seen_ > 1.0) *this = Ladder{};
        seen_ = now; Rest& r = r_[h];
        if (!r.since || Gap(p.wrist, r.from) > 0.012) { r.since = now; memcpy(r.from, p.wrist, 24); return; }
        if (now - r.since < 0.12) return;
        if (r.have && ok) {  // a new rest is whole rungs away from the last one; else it is no rung (stepping off at the top)
            float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(p.wrist[k] - r.p.wrist[k]); const float a = Dot(d, up), n = std::round(a / kStep); float off = 0;
            for (int k = 0; k < 3; ++k) { const float e = d[k] - up[k] * n * kStep; off += e * e; }
            if (off > 0.07f * 0.07f) return;
            if (n >= 2 || n <= -2) { const float l = std::sqrt(Dot(d, d)); for (int k = 0; k < 3; ++k) up[k] = d[k] / l * (n < 0 ? -1 : 1); }  // now exactly
        }
        r.p = p; r.have = true;
        if (!ok && r_[0].have && r_[1].have) {  // the two hands are on neighbouring rungs
            float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(r_[1].p.wrist[k] - r_[0].p.wrist[k]); const float s = Dot(d, right); for (int k = 0; k < 3; ++k) d[k] -= right[k] * s;
            if (d[2] < 0) for (float& x : d) x = -x;
            const float l = std::sqrt(Dot(d, d)); if (l < 0.40f || l > 0.62f || std::fabs(s) > 0.45f || d[2] < 0.3f * l) { r_[0].have = r_[1].have = false; return; }
            for (int k = 0; k < 3; ++k) { up[k] = d[k] / l; side[k] = right[k]; } ok = true;
        }
    }
    // Where the player's hand (its wrist) takes hold: the nearest rung, up to 10 cm further in than where Sam holds it, 3 further out (then comes the rail). False: too far from the ladder.
    bool Take(int h, const double* wrist, Pose& o) const {
        if (!ok || !r_[h].have) return false;
        const Pose& p = r_[h].p; float d[3]; for (int k = 0; k < 3; ++k) d[k] = float(wrist[k] - p.wrist[k]);
        const float n = std::round(Dot(d, up) / kStep), s = Dot(d, side), c = std::clamp(s, h ? -0.10f : -0.03f, h ? 0.03f : 0.10f); float away = 0; o = p;
        for (int k = 0; k < 3; ++k) { const float m = up[k] * n * kStep + side[k] * c; o.wrist[k] = p.wrist[k] + m; away += (d[k] - m) * (d[k] - m); }
        return away < 0.45f * 0.45f;
    }
private:
    struct Rest { bool have = false; double since = 0, from[3] = {}; Pose p{}; } r_[2]; double seen_ = -9;
    static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static double Gap(const double* a, const double* b) { double s = 0; for (int k = 0; k < 3; ++k) s += (a[k] - b[k]) * (a[k] - b[k]); return std::sqrt(s); }
};
}
