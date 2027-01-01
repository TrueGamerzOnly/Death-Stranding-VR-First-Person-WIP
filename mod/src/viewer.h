// Death Stranding VR, first person build. Copyright (c) 2026 TrueGamerzOnly. MIT licence.
// FP89: the picture for people who watch on the PC screen: one eye, filling the window, held steadier than the head is.
// Where that picture looks, and where in the eyes' pictures each of its points is found. No Windows or D3D in here (see the test).
#pragma once
#include <algorithm>
#include <cmath>

namespace viewer {

struct Quat { float x, y, z, w; };
struct Eye { Quat q; float l, r, u, d; };  // facing (x right, y up, -z ahead) and the edges of its picture as tangents: l and d below 0

inline Quat Mul(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat Inv(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline void Rot(const Quat& q, const float v[3], float o[3]) {
    const float tx = 2 * (q.y * v[2] - q.z * v[1]), ty = 2 * (q.z * v[0] - q.x * v[2]), tz = 2 * (q.x * v[1] - q.y * v[0]);
    o[0] = v[0] + q.w * tx + (q.y * tz - q.z * ty);
    o[1] = v[1] + q.w * ty + (q.z * tx - q.x * tz);
    o[2] = v[2] + q.w * tz + (q.x * ty - q.y * tx);
}
// From a towards b by t, the short way round.
inline Quat Mix(const Quat& a, Quat b, float t) {
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
    Quat r{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
    const float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    if (!(n > 1e-6f)) return b;
    return {r.x / n, r.y / n, r.z / n, r.w / n};
}
inline float Apart(const Quat& a, const Quat& b) {  // degrees
    const float d = std::min(1.0f, std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w));
    return 2 * std::acos(d) * 57.29578f;
}

struct Frame {
    Quat q;              // where the picture looks
    float halfW, halfH;  // its half size as tangents
};

// The corners of a picture facing f.q all lie in the area l, r, u, d of a picture facing `eye` (then everything between them does).
inline bool Inside(const Frame& f, const Quat& eye, float l, float r, float u, float d) {
    const Quat to = Mul(Inv(eye), f.q);
    for (int i = 0; i < 4; ++i) {
        const float v[3] = {i & 1 ? f.halfW : -f.halfW, i & 2 ? f.halfH : -f.halfH, -1};
        float o[3];
        Rot(to, v, o);
        if (o[2] > -0.05f) return false;
        const float x = -o[0] / o[2], y = -o[1] / o[2];
        if (x < l - 1e-4f || x > r + 1e-4f || y > u + 1e-4f || y < d - 1e-4f) return false;
    }
    return true;
}

// The steadied facing, kept from frame to frame.
struct Steady {
    bool have = false;
    Quat q{0, 0, 0, 1};
};

// eye: the one shown; other: fills in what lies beside it. degrees: how wide the picture shall be; aspect: the window's width / height.
inline Frame Place(const Eye& eye, const Eye& other, float degrees, float aspect, bool steady, float dt, Steady& s) {
    const float l = std::min(eye.l, other.l), r = std::max(eye.r, other.r);
    Frame f{};
    f.q = eye.q;
    f.halfW = std::tan(std::clamp(degrees, 30.0f, 150.0f) * 0.5f / 57.29578f);
    f.halfW = std::min({f.halfW, -l, r, eye.u * aspect, -eye.d * aspect});
    f.halfH = f.halfW / aspect;
    if (!steady) { s.have = false; return f; }
    if (!s.have) { s.have = true; s.q = eye.q; }
    // small shakes are taken out, a real turn of the head is followed at once
    const float off = Apart(s.q, eye.q), tau = 0.30f / (1 + off * off / 4);
    Quat want = Mix(s.q, eye.q, 1 - std::exp(-std::clamp(dt, 0.0f, 0.5f) / tau));
    if (Apart(want, eye.q) > 30) want = eye.q;  // the view was put somewhere else
    f.q = want;
    if (!Inside(f, eye.q, l, r, eye.u, eye.d)) {  // never past the edge of what the eyes have
        float lo = 0, hi = 1;
        for (int i = 0; i < 12; ++i) {
            const float m = (lo + hi) * 0.5f;
            f.q = Mix(eye.q, want, m);
            if (Inside(f, eye.q, l, r, eye.u, eye.d)) lo = m; else hi = m;
        }
        f.q = Mix(eye.q, want, lo);
    }
    s.q = f.q;
    return f;
}

// Rows: a direction in the picture (tangent right, tangent up, -1) to the same direction as the eye sees it.
inline void Rows(const Frame& f, const Quat& eye, float m[3][4]) {
    const Quat to = Mul(Inv(eye), f.q);
    for (int c = 0; c < 3; ++c) {
        const float v[3] = {c == 0 ? 1.0f : 0.0f, c == 1 ? 1.0f : 0.0f, c == 2 ? 1.0f : 0.0f};
        float o[3];
        Rot(to, v, o);
        for (int r = 0; r < 3; ++r) m[r][c] = o[r];
    }
    for (int r = 0; r < 3; ++r) m[r][3] = 0;
}

}  // namespace viewer
