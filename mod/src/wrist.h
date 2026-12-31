// FP39: parts of the game's flat HUD on the right wrist, like a picture from Sam's wrist projector, instead of on the panel ahead.
// Which parts (of the HUD picture, 0..1; from the snapshots of 12-28) and where they hang. No other headers needed, tested on its own.
#pragma once
#include <algorithm>
#include <cmath>
namespace wrist {
static const float kV0 = 0.74f, kV1 = 0.945f;                      // the rows both parts take
static const float kU[2][2] = {{0.04f, 0.17f}, {0.88f, 0.97f}};   // tools with stamina and battery; likes
struct Box { int x0, y0, x1, y1; };
static const float kRow = 0.25f;  // FP50: a row above the parts, of their height: the rounds in the weapon, drawn by us (the game's number floats by the gun)
static inline int RowPx(int h) { return int(std::lround(h * kRow)); }
// The number n as bars of seven-segment digits, in a row of row pixels over a first part of part pixels. A pixel of the HUD picture is wider than
// high (a 16:9 picture in any size): wide is how many times. Returns how many boxes.
static inline int Digits(int n, int part, int row, float wide, Box* out, int most) {
    static const unsigned char kSeg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};  // a top, b, c right, d bottom, e, f left, g middle
    if (n < 0 || part < 8 || row < 8) return 0;
    n = std::min(n, 9999); int d[4], c = 0; do { d[c++] = n % 10; n /= 10; } while (n);
    const int H = int(row * 0.76f), y0 = (row - H) / 2, th = std::max(2, int(H * 0.11f)), tw = std::max(2, int(th / wide + 0.5f)), w = std::max(3 * tw, int(H * 0.52f / wide)), gap = std::max(2, int(w * 0.36f));
    int x = (part - c * w - (c - 1) * gap) / 2, k = 0; if (x < 0) x = 0;
    for (int i = c - 1; i >= 0; --i, x += w + gap) {
        const int m = y0 + (H - th) / 2, x1 = x + w, y1 = y0 + H;
        const Box s[7] = {{x, y0, x1, y0 + th}, {x1 - tw, y0, x1, m + th}, {x1 - tw, m, x1, y1}, {x, y1 - th, x1, y1}, {x, m, x + tw, y1}, {x, y0, x + tw, m + th}, {x, m, x1, m + th}};
        for (int j = 0; j < 7; ++j) if (kSeg[d[i]] >> j & 1 && k < most) out[k++] = s[j];
    }
    return k;
}
static inline Box Part(int i, int w, int h) {
    return {int(std::lround(kU[i][0] * w)), int(std::lround(kV0 * h)), int(std::lround(kU[i][1] * w)), int(std::lround(kV1 * h))};
}
struct Place { float p[3], q[4], w, h, facing; };
static inline float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void Turn(const float* q, float x, float y, float z, float* o) {
    const float a = 2 * (q[1] * z - q[2] * y), b = 2 * (q[2] * x - q[0] * z), c = 2 * (q[0] * y - q[1] * x);
    o[0] = x + q[3] * a + q[1] * c - q[2] * b; o[1] = y + q[3] * b + q[2] * a - q[0] * c; o[2] = z + q[3] * c + q[0] * b - q[1] * a;
}
// hp, hq: the right hand's grip pose (x out of the back of the hand, y towards the elbow). ep, eq: the head. size: width of the first part
// in metres, back: from the grip's middle to the elbow, off: out of the back of the arm. The first part sits on the wrist, the second right of it.
static inline Place Put(const float* hp, const float* hq, const float* ep, const float* eq, float size, float back, float off, bool left = false) {
    Place o{}; float n[3], y[3], up[3], r[3], e[3];
    Turn(hq, left ? -1.0f : 1.0f, 0, 0, n); Turn(hq, 0, 1, 0, y); Turn(eq, 0, 1, 0, up);
    float d = Dot(up, n);
    if (std::fabs(d) > 0.97f) { Turn(eq, 0, 0, d > 0 ? -1.0f : 1.0f, up); d = Dot(up, n); }  // the arm lies flat under a level look: up is ahead
    for (int k = 0; k < 3; ++k) up[k] -= n[k] * d;
    const float l = std::sqrt(Dot(up, up));
    for (float& v : up) v /= l;
    r[0] = up[1] * n[2] - up[2] * n[1]; r[1] = up[2] * n[0] - up[0] * n[2]; r[2] = up[0] * n[1] - up[1] * n[0];
    const float a = kU[0][1] - kU[0][0], b = kU[1][1] - kU[1][0];
    o.w = size * (a + b) / a; o.h = size * (kV1 - kV0) * 9 / (a * 16);
    for (int k = 0; k < 3; ++k) { o.p[k] = hp[k] + y[k] * back + n[k] * off; e[k] = ep[k] - o.p[k]; }
    const float el = std::sqrt(Dot(e, e));
    o.facing = el > 1e-4f ? Dot(e, n) / el : 0.0f;
    for (int k = 0; k < 3; ++k) o.p[k] += r[k] * (o.w - size) * 0.5f + up[k] * o.h * kRow * 0.5f;  // the parts stay where they were, the row goes on top
    o.h *= 1 + kRow;
    const float m[3][3] = {{r[0], up[0], n[0]}, {r[1], up[1], n[1]}, {r[2], up[2], n[2]}};
    const float t = m[0][0] + m[1][1] + m[2][2];
    if (t > 0) { const float s = std::sqrt(t + 1) * 2; o.q[3] = s / 4; o.q[0] = (m[2][1] - m[1][2]) / s; o.q[1] = (m[0][2] - m[2][0]) / s; o.q[2] = (m[1][0] - m[0][1]) / s; }
    else {
        const int i = m[0][0] > m[1][1] ? (m[0][0] > m[2][2] ? 0 : 2) : (m[1][1] > m[2][2] ? 1 : 2), j = (i + 1) % 3, k = (i + 2) % 3;
        const float s = std::sqrt(std::max(0.0f, m[i][i] - m[j][j] - m[k][k] + 1)) * 2;
        o.q[i] = s / 4; o.q[3] = (m[k][j] - m[j][k]) / s; o.q[j] = (m[j][i] + m[i][j]) / s; o.q[k] = (m[k][i] + m[i][k]) / s;
    }
    return o;
}
// On the wrist or on the panel ahead: ahead while a wheel is open (a D-pad press longer than a tap) and when the hand is not seen for a while.
struct Pick {
    double hand = -9, pad = 0, front = 0; bool down = false, shown = false;
    bool Step(double now, bool want, bool seen, bool dpad) {
        if (seen) hand = now;
        if (dpad) { if (!down) pad = now; if (now - pad > 0.16) front = now + 0.4; }
        down = dpad;
        return want && now - hand < 0.7 && now >= front;
    }
    bool Shown(float facing) { return shown = facing > (shown ? 0.12f : 0.28f); }  // only while the back of the arm is turned to the eyes
};
}
