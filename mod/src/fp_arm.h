// Sam's arms to the player's hands (personal test version on top of Death Stranding VR by scubasteve2365, MIT licence).
// Works on finished bone matrices (4x4, rows: three axes, then the place) in the model's space, without game code
// (test/fp_arm_test.cpp). Directions are rows: v turned by d is v * d.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace fparm {
static inline float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void Cross(const float* a, const float* b, float* o) { const float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; memcpy(o, r, 12); }
static inline bool Norm(float* v) { const float l = std::sqrt(Dot(v, v)); if (!(l > 1e-5f)) return false; for (int k = 0; k < 3; ++k) v[k] /= l; return true; }
static inline void Mul(const float* a, const float* b, float* o) { float r[9]; for (int i = 0; i < 3; ++i) for (int c = 0; c < 3; ++c) r[i * 3 + c] = a[i * 3] * b[c] + a[i * 3 + 1] * b[3 + c] + a[i * 3 + 2] * b[6 + c]; memcpy(o, r, 36); }
static inline void MulT(const float* a, const float* b, float* o) { float r[9]; for (int i = 0; i < 3; ++i) for (int c = 0; c < 3; ++c) r[i * 3 + c] = a[i] * b[c] + a[3 + i] * b[3 + c] + a[6 + i] * b[6 + c]; memcpy(o, r, 36); }  // a turned over, times b
static inline void Turn(const float* v, const float* d, float* o) { float r[3]; for (int c = 0; c < 3; ++c) r[c] = v[0] * d[c] + v[1] * d[3 + c] + v[2] * d[6 + c]; memcpy(o, r, 12); }
// Three axes from a first direction and a second one that is made square to it.
static inline bool Axes(const float* a, const float* b, float* o) {
    float r[9]; memcpy(r, a, 12);
    if (!Norm(r)) return false;
    const float k = Dot(b, r);
    for (int i = 0; i < 3; ++i) r[3 + i] = b[i] - r[i] * k;
    if (!Norm(r + 3)) return false;
    Cross(r, r + 3, r + 6); memcpy(o, r, 36);
    return true;
}
// How fast something turns, rad/s about the world's axes: its axes before and dt seconds later.
static inline void Spin(const float* a, const float* b, float dt, float* w) {
    float R[9]; for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) R[r * 3 + c] = a[r] * b[c] + a[3 + r] * b[3 + c] + a[6 + r] * b[6 + c];
    w[0] = (R[5] - R[7]) / 2; w[1] = (R[6] - R[2]) / 2; w[2] = (R[1] - R[3]) / 2;
    const float s = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]), c = (R[0] + R[4] + R[8] - 1) / 2, f = s > 1e-4f ? std::atan2(s, c) / s : 1;
    for (int k = 0; k < 3; ++k) w[k] *= dt > 0 ? f / dt : 0;
}
static inline void About(const float* e, float ang, float* o) {  // the turn about axis e
    const float c = std::cos(ang), s = std::sin(ang), q = 1 - c, x = e[0], y = e[1], z = e[2];
    const float r[9] = {c + x * x * q, x * y * q + z * s, x * z * q - y * s, x * y * q - z * s, c + y * y * q, y * z * q + x * s, x * z * q + y * s, y * z * q - x * s, c + z * z * q};
    memcpy(o, r, 36);
}
// Part of the way from turn a to turn b.
static inline void Mix(const float* a, const float* b, float t, float* o) {
    float d[9], r[9]; MulT(a, b, d);  // b = a * d
    const float ang = std::acos(std::clamp((d[0] + d[4] + d[8] - 1) * 0.5f, -1.0f, 1.0f));
    float e[3] = {d[5] - d[7], d[6] - d[2], d[1] - d[3]};
    if (ang < 1e-4f || !Norm(e)) { memcpy(r, t < 0.5f ? a : b, 36); memcpy(o, r, 36); return; }
    About(e, ang * t, r);
    Mul(a, r, o);
}
}

struct FpArmBone { int bone, part; bool helper; };  // part 0 upper arm, 1 forearm, 2 hand; helper: shares the forearm's twist
struct FpArmSet { int upper = -1, fore = -1, hand = -1, index = -1, middle = -1, pinky = -1; float side = 1; std::vector<FpArmBone> bones; };
// fingers, thumb: where the straight fingers and the thumb's side point; aim: the turn from the game's aim to the player's
struct FpArmGoal { float wrist[3], fingers[3], thumb[3]; float weight = 1; float aimW = 0, aim[9]; };
struct FpArmMove { float from[3], to[3], d[9]; };  // the hand: from there to there, turned by d
static bool FpArmSolve(float* mats, const FpArmSet& a, const FpArmGoal& g, FpArmMove* out) {
    using namespace fparm;
    const auto at = [&](int b) { return mats + b * 16 + 12; };
    float S[3], E0[3], W0[3], u0[3], f0[3];
    memcpy(S, at(a.upper), 12); memcpy(E0, at(a.fore), 12); memcpy(W0, at(a.hand), 12);
    for (int k = 0; k < 3; ++k) { u0[k] = E0[k] - S[k]; f0[k] = W0[k] - E0[k]; }
    float l1 = std::sqrt(Dot(u0, u0)), l2 = std::sqrt(Dot(f0, f0));
    const float fore = l2;
    if (!(l1 > 0.1f && l1 < 0.6f && l2 > 0.1f && l2 < 0.6f) || !Norm(u0) || !Norm(f0)) return false;
    // the hand's turn
    float in[3], ac[3], h0[9], h1[9], dh[9];
    for (int k = 0; k < 3; ++k) { in[k] = at(a.middle)[k] - W0[k]; ac[k] = at(a.index)[k] - at(a.pinky)[k]; }
    if (!Axes(in, ac, h0) || !Axes(g.fingers, g.thumb, h1)) return false;
    MulT(h0, h1, dh);
    if (g.aimW > 0) Mix(dh, g.aim, std::min(g.aimW, 1.0f), dh);
    const float one[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (g.weight < 1) Mix(one, dh, std::max(g.weight, 0.0f), dh);
    // the wrist, within reach; an arm that is a little short is stretched
    float W1[3], dir[3];
    for (int k = 0; k < 3; ++k) { W1[k] = W0[k] + (g.wrist[k] - W0[k]) * std::clamp(g.weight, 0.0f, 1.0f); dir[k] = W1[k] - S[k]; }
    float D = std::sqrt(Dot(dir, dir));
    if (!std::isfinite(D) || !Norm(dir)) return false;
    const float reach = (l1 + l2) * 0.9999f, shortest = std::fabs(l1 - l2) + 0.06f;
    if (D > reach) { const float s = std::min(D / reach, 1.2f); l1 *= s; l2 *= s; D = std::min(D, reach * s); }
    D = std::max(D, shortest);
    for (int k = 0; k < 3; ++k) W1[k] = S[k] + dir[k] * D;
    // the elbow: down, outwards and back (model space: x right, y ahead, z up)
    const float pole[3] = {a.side * 0.55f, -0.45f, -1.0f};
    float perp[9];
    if (!Axes(dir, pole, perp)) return false;
    const float x = std::clamp((l1 * l1 - l2 * l2 + D * D) / (2 * D), -l1, l1), up = std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
    float E1[3], u1[3], f1[3];
    for (int k = 0; k < 3; ++k) { E1[k] = S[k] + dir[k] * x + perp[3 + k] * up; u1[k] = E1[k] - S[k]; f1[k] = W1[k] - E1[k]; }
    if (!Norm(u1) || !Norm(f1)) return false;
    // The hinge, square to both parts of the arm; an almost straight arm borrows it from where its elbow would go.
    const auto hinge = [&](const float* u, const float* f, float* n) { float c[3], p[3]; Cross(u, f, c); Cross(u, pole, p); for (int k = 0; k < 3; ++k) n[k] = c[k] - 0.12f * p[k]; return Norm(n); };
    float n0[3], n1[3], b0[9], b1[9], du[9], df[9];
    if (!hinge(u0, f0, n0) || !hinge(u1, f1, n1)) return false;
    if (!Axes(u0, n0, b0) || !Axes(u1, n1, b1)) return false;
    MulT(b0, b1, du);
    if (!Axes(f0, n0, b0) || !Axes(f1, n1, b1)) return false;
    MulT(b0, b1, df);
    // How much further the hand is rolled than the forearm: shared out along it.
    float rel[9], p[3], q[3]; MulT(df, dh, rel); Turn(b1 + 3, rel, p); Cross(b1 + 3, p, q);
    const float roll = std::atan2(Dot(f1, q), Dot(b1 + 3, p));
    for (const FpArmBone& b : a.bones) {
        float* m = mats + b.bone * 16;
        const float* d = b.part == 0 ? du : b.part == 1 ? df : dh, *from = b.part == 0 ? S : b.part == 1 ? E0 : W0, *to = b.part == 0 ? S : b.part == 1 ? E1 : W1;
        float t[9], v[3] = {m[12] - from[0], m[13] - from[1], m[14] - from[2]}, o[3];
        if (b.helper && b.part == 1) { float r[9]; About(f1, std::clamp(Dot(v, f0) / fore, 0.0f, 1.0f) * roll, r); Mul(df, r, t); d = t; }
        for (int r = 0; r < 3; ++r) Turn(m + r * 4, d, m + r * 4);
        Turn(v, d, o);
        for (int k = 0; k < 3; ++k) m[12 + k] = to[k] + o[k];
    }
    if (out) { memcpy(out->from, W0, 12); memcpy(out->to, W1, 12); memcpy(out->d, dh, 36); }
    return true;
}
// A hand closed like the other one: every finger bone of one gets the mirrored place and turn of its twin, in the axes of the hand itself (wrist to middle
// finger, little finger to index). w: how much of it. False: the two hands are not built as mirror images.
struct FpArmTwin { int bone, twin; };
static bool FpArmMirror(float* mats, const FpArmSet& to, const FpArmSet& from, const std::vector<FpArmTwin>& twins, float w) {
    using namespace fparm;
    const auto frame = [&](const FpArmSet& a, float* f) { float in[3], ac[3]; for (int k = 0; k < 3; ++k) { in[k] = mats[a.middle * 16 + 12 + k] - mats[a.hand * 16 + 12 + k]; ac[k] = mats[a.index * 16 + 12 + k] - mats[a.pinky * 16 + 12 + k]; } return Axes(in, ac, f); };
    float ft[9], ff[9], sign[3];
    if (!frame(to, ft) || !frame(from, ff)) return false;
    const auto over = [&](const float* v, float* o) { const float q[3] = {Dot(v, ff), Dot(v, ff + 3), -Dot(v, ff + 6)}; Turn(q, ft, o); };
    for (int r = 0; r < 3; ++r) { float o[3], n[3]; memcpy(n, mats + to.hand * 16 + r * 4, 12); over(mats + from.hand * 16 + r * 4, o); if (!Norm(o) || !Norm(n)) return false; const float d = Dot(o, n); if (std::fabs(d) < 0.8f) return false; sign[r] = d < 0 ? -1.0f : 1.0f; }
    if (sign[0] * sign[1] * sign[2] > 0) return false;
    for (const FpArmTwin& b : twins) {
        float* m = mats + b.bone * 16; const float* q = mats + b.twin * 16; float v[3], p[3], now[9], want[9], got[9], len[3];
        for (int k = 0; k < 3; ++k) v[k] = q[12 + k] - mats[from.hand * 16 + 12 + k];
        over(v, p);
        for (int r = 0; r < 3; ++r) { memcpy(now + r * 3, m + r * 4, 12); len[r] = std::sqrt(Dot(now + r * 3, now + r * 3)); over(q + r * 4, want + r * 3); for (int k = 0; k < 3; ++k) want[r * 3 + k] *= sign[r]; if (!Norm(now + r * 3) || !Norm(want + r * 3)) return false; }
        Mix(now, want, w, got);
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) m[r * 4 + k] = got[r * 3 + k] * len[r];
        for (int k = 0; k < 3; ++k) { const float to_ = mats[to.hand * 16 + 12 + k] + p[k]; m[12 + k] += (to_ - m[12 + k]) * w; }
    }
    return true;
}
// From the grip pose (OpenXR: the palm's middle, -z towards the thumb, x out of the back of the right hand, into the left palm) to the
// wrist and the hand's directions; hand 0 left, 1 right. x, y, z: the pose's axes, p its place.
static inline void FpArmFromGrip(int hand, const float* x, const float* y, const float* z, const float* p, float back, float out, float* wrist, float* fingers, float* thumb) {
    for (int k = 0; k < 3; ++k) { fingers[k] = -y[k]; thumb[k] = -z[k]; wrist[k] = p[k] + y[k] * back + (hand ? x[k] : -x[k]) * out; }
}
// Is a model held in a hand? Its place in the hand's own axes stays the same while the hand moves against the body.
struct FpHeld {
    float rel[3], rot[9], hand[3], ref[9];
    int ok = 0, bad = 0;
    bool held = false;
    // p, r: the model's place from the wrist and its axes, h: the hand's axes, all in the world; b, c_: the wrist and the hand's axes against the
    // chest (a hand resting on a strap does not hold what hangs on the chest)
    bool Step(const float* p, const float* r, const float* h, const float* b, const float* c_) {
        using namespace fparm;
        float q[3], t[9], gap = 0, turn = 0, gone = 0, turned = 0;
        for (int k = 0; k < 3; ++k) q[k] = Dot(p, h + k * 3);
        for (int i = 0; i < 3; ++i) for (int c = 0; c < 3; ++c) t[i * 3 + c] = Dot(r + i * 3, h + c * 3);
        if (ok) for (int k = 0; k < 3; ++k) { gap += (q[k] - rel[k]) * (q[k] - rel[k]); gone += (b[k] - hand[k]) * (b[k] - hand[k]); }
        if (ok) for (int k = 0; k < 9; ++k) { turn += (t[k] - rot[k]) * (t[k] - rot[k]); turned += (c_[k] - ref[k]) * (c_[k] - ref[k]); }
        const bool same = ok && gap < (held ? 0.05f * 0.05f : 0.015f * 0.015f) && turn < (held ? 0.10f : 0.006f);
        if (same) { ++ok; bad = 0; if (!held && ok > 8 && (gone > 0.04f * 0.04f || turned > 0.03f)) held = true; return held; }
        if (held && ++bad < 6) return true;
        held = false; bad = 0; ok = 1;
        memcpy(rel, q, 12); memcpy(rot, t, 36); memcpy(hand, b, 12); memcpy(ref, c_, 36);
        return false;
    }
};
