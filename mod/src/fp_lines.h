// The route line drawn by the mod (FP18): one dash of it into one eye's picture. No game or graphics code, tested in test/fp_line_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
struct FpDash { float x0, y0, z0, w0, x1, y1, z1, w1; int bx, by, bw, bh; };  // pixels; z in metres ahead; w = half width in pixels
// a, b: ends from this eye (metres); R, F, U: its axes; e: near, far, top, bottom, left, right (at near); half: half width in metres.
inline bool FpDashInEye(const float* a, const float* b, const float* R, const float* F, const float* U, const float* e, float half, int W, int H, FpDash& o) {
    const auto dot = [](const float* p, const float* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
    float p[2][3] = {{dot(a, R), dot(a, U), dot(a, F)}, {dot(b, R), dot(b, U), dot(b, F)}};
    const float zMin = 0.3f;
    if (p[0][2] < zMin && p[1][2] < zMin) return false;
    for (int i = 0; i < 2; ++i) if (p[i][2] < zMin) {  // the part behind the eye is cut off
        const float t = (zMin - p[i][2]) / (p[1 - i][2] - p[i][2]);
        for (int k = 0; k < 3; ++k) p[i][k] += (p[1 - i][k] - p[i][k]) * t;
        p[i][2] = zMin;
    }
    const float n = e[0], top = e[2] / n, bot = e[3] / n, lft = e[4] / n, rgt = e[5] / n;
    if (!(rgt - lft > 0.01f) || !(top - bot > 0.01f)) return false;
    float s[2][3];
    for (int i = 0; i < 2; ++i) {
        s[i][0] = (p[i][0] / p[i][2] - lft) / (rgt - lft) * W;
        s[i][1] = (top - p[i][1] / p[i][2]) / (top - bot) * H;
        s[i][2] = std::max(half / p[i][2] / (rgt - lft) * W, 0.8f);  // far away: still a thin line
    }
    const float m = std::max(s[0][2], s[1][2]) + 2;
    const float x0 = std::min(s[0][0], s[1][0]) - m, x1 = std::max(s[0][0], s[1][0]) + m, y0 = std::min(s[0][1], s[1][1]) - m, y1 = std::max(s[0][1], s[1][1]) + m;
    if (!(x1 > 0) || !(y1 > 0) || !(x0 < W) || !(y0 < H)) return false;
    if (std::fabs(s[0][0] - s[1][0]) + std::fabs(s[0][1] - s[1][1]) < 0.75f) return false;
    o = {s[0][0], s[0][1], p[0][2], s[0][2], s[1][0], s[1][1], p[1][2], s[1][2], int(std::max(x0, 0.0f)), int(std::max(y0, 0.0f)), 0, 0};
    o.bw = std::min(W, int(std::min(x1, float(W))) + 1) - o.bx;
    o.bh = std::min(H, int(std::min(y1, float(H))) + 1) - o.by;
    return o.bw > 0 && o.bh > 0;
}
// The game's colour rule: v = level part of the dash (1 flat, 0 straight up), t1/t2 the angles where the second and third colour begin, w1/w2 how wide they fade in (degrees).
inline void FpDashColour(float v, float t1, float w1, float t2, float w2, const float c[3][3], float out[3]) {
    const float ang = std::acos(std::clamp(v, 0.0f, 1.0f)) * 57.29578f;
    const float a = std::clamp((ang - t1) / std::max(w1, 0.5f) + 0.5f, 0.0f, 1.0f), b = std::clamp((ang - t2) / std::max(w2, 0.5f) + 0.5f, 0.0f, 1.0f);
    for (int k = 0; k < 3; ++k) { const float x = c[0][k] + (c[1][k] - c[0][k]) * a; out[k] = x + (c[2][k] - x) * b; }
}// The Bola gun's fan in the eye's own axes (x right, y up, z ahead): a seen point p is on it where dot(p - a, n) = 0 and both
// dot(p - a, g0) and dot(p - a, g1) are positive; g1 / (g0 + g1) runs 0..1 along the line.
struct FpFan { float a[3], n[3], g0[3], g1[3]; };
inline bool FpFanInEye(const float* from, const float* p0, const float* p1, const float* R, const float* F, const float* U, FpFan& o) {
    const auto dot = [](const float* p, const float* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
    const auto eye = [&](const float* p, float* q) { q[0] = dot(p, R); q[1] = dot(p, U); q[2] = dot(p, F); };
    float q0[3], q1[3], e0[3], e1[3];
    eye(from, o.a); eye(p0, q0); eye(p1, q1);
    for (int k = 0; k < 3; ++k) { e0[k] = q0[k] - o.a[k]; e1[k] = q1[k] - o.a[k]; }
    const float a = dot(e0, e0), b = dot(e0, e1), c = dot(e1, e1), det = a * c - b * b;
    if (!(a > 1e-4f) || !(c > 1e-4f) || !(det > 1e-8f * a * c)) return false;  // no length, or closed to a single ray
    for (int k = 0; k < 3; ++k) { o.g0[k] = (c * e0[k] - b * e1[k]) / det; o.g1[k] = (a * e1[k] - b * e0[k]) / det; }
    const float n[3] = {e0[1] * e1[2] - e0[2] * e1[1], e0[2] * e1[0] - e0[0] * e1[2], e0[0] * e1[1] - e0[1] * e1[0]}, l = std::sqrt(dot(n, n));
    for (int k = 0; k < 3; ++k) o.n[k] = n[k] / l;
    return true;
}
// The part of the picture a ball can touch: c = its centre from this eye (world axes), r = radius. False = not in view.
inline bool FpBallBox(const float* c, float r, const float* R, const float* F, const float* U, const float* e, int W, int H, int box[4]) {
    const auto dot = [](const float* p, const float* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
    const float x = dot(c, R), y = dot(c, U), z = dot(c, F), n = e[0], top = e[2] / n, bot = e[3] / n, lft = e[4] / n, rgt = e[5] / n;
    box[0] = box[1] = 0; box[2] = W; box[3] = H;
    if (!(rgt - lft > 0.01f) || !(top - bot > 0.01f) || !(z + r > 0.1f)) return false;
    if (z - r < 0.1f) return true;  // standing in it
    const float za = z - r, zb = z + r;
    const float x0 = std::min((x - r) / za, (x - r) / zb), x1 = std::max((x + r) / za, (x + r) / zb), y0 = std::min((y - r) / za, (y - r) / zb), y1 = std::max((y + r) / za, (y + r) / zb);
    const float px0 = (x0 - lft) / (rgt - lft) * W - 1, px1 = (x1 - lft) / (rgt - lft) * W + 2, py0 = (top - y1) / (top - bot) * H - 1, py1 = (top - y0) / (top - bot) * H + 2;
    if (!(px1 > 0) || !(py1 > 0) || !(px0 < W) || !(py0 < H)) return false;
    box[0] = int(std::max(px0, 0.0f)); box[1] = int(std::max(py0, 0.0f));
    box[2] = int(std::min(px1, float(W))) - box[0]; box[3] = int(std::min(py1, float(H))) - box[1];
    return box[2] > 0 && box[3] > 0;
}
