// FP63: a climbing rope led through the player's closed hands. The game's rope is a chain of bones (JNT_C_B_001_Rope ..., 25 cm apart, in the world), from the
// anchor through the hands of Sam's own animation down to its loose end. Where a hand holds it, it goes through that hand; up to the anchor it runs straight, below
// the hands it falls back to where the game has it. No game code (test/fp_rope_test.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
namespace fprope {
static inline float Dist(const float* a, const float* b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
struct Hold { bool on = false; float at[3] = {}, w = 1; };  // the middle of the fist; w: how far taken, 0..1
// Where on the chain p (n points) a hand takes hold: the nearest place, not further down than `last`. Returns bone + share of the way to the next, -1: none within `reach`.
static inline float Nearest(const float* p, int n, const float* at, int last, float reach) {
    float best = -1, d2 = reach * reach; last = std::min(last, n - 2);
    for (int i = 0; i <= last; ++i) {
        const float *a = p + i * 3, *b = a + 3; float ab = 0, t = 0; for (int k = 0; k < 3; ++k) { ab += (b[k] - a[k]) * (b[k] - a[k]); t += (at[k] - a[k]) * (b[k] - a[k]); }
        t = ab > 1e-8f ? std::clamp(t / ab, 0.0f, 1.0f) : 0.0f; float q = 0; for (int k = 0; k < 3; ++k) { const float d = a[k] + (b[k] - a[k]) * t - at[k]; q += d * d; }
        if (q < d2) { d2 = q; best = i + t; }
    }
    return best;
}
// FP68: the strand between two hands. m: matrices of its model, line: the bones of the taut part, tail: the loose ends. The end of the line that is nearest to `right` stays, the
// other one goes to `left`; with the hands close together it hangs through towards `down`. w: how far, 0..1. All in the model's space. Returns the line's own length, 0: nothing done.
static inline float Span(float* m, const std::vector<int>& line, const std::vector<int>& tail, const float* right, const float* left, const float* down, float w) {
    if (line.size() < 3 || w <= 0) return 0;
    int a = line[0], z = line[0]; float near_ = 1e9f, far_ = -1;
    for (int b : line) { const float d = Dist(m + b * 16 + 12, right); if (!std::isfinite(d)) return 0; if (d < near_) { near_ = d; a = b; } }
    for (int b : line) { const float d = Dist(m + b * 16 + 12, m + a * 16 + 12); if (d > far_) { far_ = d; z = b; } }
    if (far_ < 0.15f || far_ > 4) return 0;  // it is wound up in the hand
    float A[3], Z[3], u[3], v[3]; memcpy(A, m + a * 16 + 12, 12); memcpy(Z, m + z * 16 + 12, 12); float gap = 0;
    for (int k = 0; k < 3; ++k) { u[k] = (Z[k] - A[k]) / far_; v[k] = left[k] - A[k]; gap += v[k] * v[k]; } gap = std::sqrt(gap); if (gap < 0.02f) return 0;
    const float len = std::min(far_, std::max(gap * 1.012f, 0.35f)), sag = gap < len ? std::min(std::sqrt(0.375f * len * (len - gap)), 0.45f * len) : 0.0f;  // the hands take up the slack: tight from 35 cm on
    const auto place = [&](int b, bool end) {
        float* x = m + b * 16; float t = 0, side[3]; for (int k = 0; k < 3; ++k) t += (x[12 + k] - A[k]) * u[k]; for (int k = 0; k < 3; ++k) side[k] = x[12 + k] - A[k] - u[k] * t; t /= far_;
        const float s = std::clamp(t, 0.0f, 1.0f); float to[3], dir[3], l = 0;
        if (end) { if (s < 0.5f) return; for (int k = 0; k < 3; ++k) x[12 + k] += (left[k] - Z[k]) * w; return; }
        for (int k = 0; k < 3; ++k) { to[k] = A[k] + v[k] * t + side[k] * 0.2f + down[k] * sag * 4 * s * (1 - s); dir[k] = v[k] + down[k] * sag * 4 * (1 - 2 * s); l += dir[k] * dir[k]; } l = std::sqrt(l);
        for (int k = 0; k < 3; ++k) { x[12 + k] += (to[k] - x[12 + k]) * w; dir[k] = u[k] + (dir[k] / l - u[k]) * w; } l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]); if (l < 1e-3f) return;
        for (float& d : dir) d /= l; const float e[3] = {u[1] * dir[2] - u[2] * dir[1], u[2] * dir[0] - u[0] * dir[2], u[0] * dir[1] - u[1] * dir[0]}, co = u[0] * dir[0] + u[1] * dir[1] + u[2] * dir[2]; if (co < -0.99f) return;
        for (int r = 0; r < 3; ++r) { float* q = x + r * 4; const float k = (e[0] * q[0] + e[1] * q[1] + e[2] * q[2]) / (1 + co), g[3] = {q[0] * co + e[1] * q[2] - e[2] * q[1] + e[0] * k, q[1] * co + e[2] * q[0] - e[0] * q[2] + e[1] * k, q[2] * co + e[0] * q[1] - e[1] * q[0] + e[2] * k}; memcpy(q, g, 12); }
    };
    for (int b : tail) place(b, true); for (int b : line) place(b, false);
    return far_;
}
// m: the bones' matrices (16 floats, row vectors, place at 12), y along the rope. first: the bone at the anchor, n: how many from there. last: how far down the hands
// may take it, counted from first. at: out, where each hand has it (-1 not). Returns how many bones moved.
static inline int Bend(float* m, int first, int n, const Hold h[2], int last, float at[2]) {
    at[0] = at[1] = -1; if (n < 4) return 0;
    std::vector<float> p(size_t(n) * 3), q, off(size_t(n) * 3, 0.0f), len(size_t(n), 0.0f);
    for (int i = 0; i < n; ++i) { memcpy(&p[i * 3], m + (first + i) * 16 + 12, 12); for (int k = 0; k < 3; ++k) if (!std::isfinite(p[i * 3 + k])) return 0; if (i) len[i] = len[i - 1] + Dist(&p[i * 3], &p[i * 3 - 3]); }
    struct Pin { float s, d[3], l; } pin[2]; int pins = 0;
    for (int k = 0; k < 2; ++k) if (h[k].on && h[k].w > 0) {
        const float s = Nearest(p.data(), n, h[k].at, last, 0.9f); if (s < 0) continue; at[k] = s;
        const int i = std::min(int(s), n - 2); const float t = s - i; Pin& a = pin[pins++]; a.s = s; a.l = len[i] + (len[i + 1] - len[i]) * t;
        for (int c = 0; c < 3; ++c) a.d[c] = (h[k].at[c] - p[i * 3 + c] - (p[i * 3 + 3 + c] - p[i * 3 + c]) * t) * h[k].w;
    }
    if (!pins) return 0;
    if (pins == 2 && pin[0].l > pin[1].l) std::swap(pin[0], pin[1]);
    if (pins == 2 && pin[1].l - pin[0].l < 0.04f) { for (int c = 0; c < 3; ++c) pin[0].d[c] = pin[1].d[c] = (pin[0].d[c] + pin[1].d[c]) * 0.5f; }  // both fists on one spot
    const Pin &a = pin[0], &z = pin[pins - 1]; const float down = 1.2f, flat = 0.10f;
    for (int i = 0; i < n; ++i) {
        const float l = len[i]; float w; const float* d; float mix[3];
        if (l <= a.l) { w = a.l > 0.01f ? l / a.l : 1.0f; d = a.d; }  // a straight rope stays straight
        else if (l >= z.l) { const float x = std::clamp((l - z.l - flat) / down, 0.0f, 1.0f); w = 1 - x * x * (3 - 2 * x); d = z.d; }
        else { const float x = (l - a.l) / (z.l - a.l); for (int c = 0; c < 3; ++c) mix[c] = a.d[c] + (z.d[c] - a.d[c]) * x; w = 1; d = mix; }
        for (int c = 0; c < 3; ++c) off[i * 3 + c] = d[c] * w;
    }
    for (int turn = 0; turn < 24; ++turn) for (int k = 0; k < pins; ++k) {  // exactly through the fists, though those are between two bones
        const int i = std::min(int(pin[k].s), n - 2); const float t = pin[k].s - i, u = 1 - t, s = u * u + t * t;
        for (int c = 0; c < 3; ++c) { const float e = pin[k].d[c] - off[i * 3 + c] * u - off[i * 3 + 3 + c] * t; if (i) off[i * 3 + c] += e * u / s; off[i * 3 + 3 + c] += e * (i ? t / s : t > 0.05f ? 1 / t : 0.0f); }
    }
    q = p; for (size_t i = 0; i < p.size(); ++i) q[i] += off[i];
    int moved = 0;
    for (int i = 0; i < n; ++i) {
        const float o = std::sqrt(off[i * 3] * off[i * 3] + off[i * 3 + 1] * off[i * 3 + 1] + off[i * 3 + 2] * off[i * 3 + 2]); const int j = std::min(i, n - 2);
        float *x = m + (first + i) * 16, a0[3], b0[3]; for (int c = 0; c < 3; ++c) { a0[c] = p[j * 3 + 3 + c] - p[j * 3 + c]; b0[c] = q[j * 3 + 3 + c] - q[j * 3 + c]; }
        const float la = std::sqrt(a0[0] * a0[0] + a0[1] * a0[1] + a0[2] * a0[2]), lb = std::sqrt(b0[0] * b0[0] + b0[1] * b0[1] + b0[2] * b0[2]);
        if (o > 1e-5f) { memcpy(x + 12, &q[i * 3], 12); ++moved; }
        if (la < 1e-4f || lb < 1e-4f) continue;
        const float e[3] = {(a0[1] * b0[2] - a0[2] * b0[1]) / la / lb, (a0[2] * b0[0] - a0[0] * b0[2]) / la / lb, (a0[0] * b0[1] - a0[1] * b0[0]) / la / lb}, co = (a0[0] * b0[0] + a0[1] * b0[1] + a0[2] * b0[2]) / la / lb;
        if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 1e-10f || co < -0.99f) continue;
        for (int r = 0; r < 3; ++r) {  // turned the shortest way from the old direction to the new one
            float* v = x + r * 4; const float k = (e[0] * v[0] + e[1] * v[1] + e[2] * v[2]) / (1 + co), u[3] = {e[1] * v[2] - e[2] * v[1], e[2] * v[0] - e[0] * v[2], e[0] * v[1] - e[1] * v[0]};
            const float g[3] = {v[0] * co + u[0] + e[0] * k, v[1] * co + u[1] + e[1] * k, v[2] * co + u[2] + e[2] * k}; memcpy(v, g, 12);
        }
    }
    return moved;
}
}
