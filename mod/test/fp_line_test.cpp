// Dashes into an eye picture: checked against projecting the points directly.
#include <cstdio>
#include "../src/fp_lines.h"
static int g_bad = 0;
static void Check(bool ok, const char* what, float v = 0) { printf("%s  %s (%.3f)\n", ok ? "ok  " : "FAIL", what, v); if (!ok) ++g_bad; }
int main() {
    const int W = 2112, H = 2304;
    float worst = 0, worstStereo = 0; int seen = 0;
    for (int yaw = -180; yaw < 180; yaw += 7) for (int pitch = -60; pitch <= 60; pitch += 20) {
        const float y = yaw / 57.29578f, p = pitch / 57.29578f;
        const float F[3] = {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)}, R[3] = {std::sin(y), -std::cos(y), 0};
        const float U[3] = {-std::sin(p) * std::cos(y), -std::sin(p) * std::sin(y), std::cos(p)};
        const float e[6] = {0.1f, 5000, 0.11f, -0.12f, -0.13f, 0.09f};
        for (int i = 0; i < 40; ++i) {
            // a dash ahead, up to 60 m away
            const float d = 1.0f + i * 1.5f, s = (i % 9 - 4) * 0.12f * d, h = (i % 5 - 2) * 0.12f * d;
            float a[3], b[3];
            for (int k = 0; k < 3; ++k) { a[k] = F[k] * d + R[k] * s + U[k] * h; b[k] = a[k] + F[k] * 0.8f + R[k] * 0.5f; }
            FpDash o;
            if (!FpDashInEye(a, b, R, F, U, e, 0.075f, W, H, o)) continue;
            ++seen;
            const float X = (s / d + 1.3f) / 2.2f * W, Y = (1.1f - h / d) / 2.3f * H;
            worst = std::max(worst, std::max(std::fabs(o.x0 - X), std::fabs(o.y0 - Y)));
            // the other eye, 6.4 cm to the right: moved left by its share, level the same
            float a2[3], b2[3]; for (int k = 0; k < 3; ++k) { a2[k] = a[k] - R[k] * 0.064f; b2[k] = b[k] - R[k] * 0.064f; }
            FpDash q; if (!FpDashInEye(a2, b2, R, F, U, e, 0.075f, W, H, q)) continue;
            worstStereo = std::max(worstStereo, std::max(std::fabs(o.x0 - q.x0 - 0.064f / d / 2.2f * W), std::fabs(o.y0 - q.y0)));
        }
    }
    Check(seen > 5000, "dashes seen", float(seen));
    Check(worst < 0.1f, "in the right place in every direction, pixels off", worst);
    Check(worstStereo < 0.1f, "the eyes agree, pixels off", worstStereo);
    const float R[3] = {1, 0, 0}, F[3] = {0, 1, 0}, U[3] = {0, 0, 1}, e[6] = {0.1f, 5000, 0.1f, -0.1f, -0.1f, 0.1f};
    { FpDash o; const float a[3] = {0, -5, 0}, b[3] = {0, -2, 0}; Check(!FpDashInEye(a, b, R, F, U, e, 0.075f, W, H, o), "behind the eye: not drawn"); }
    { FpDash o; const float a[3] = {0, -2, -1}, b[3] = {0, 4, -1}; const bool k = FpDashInEye(a, b, R, F, U, e, 0.075f, W, H, o); Check(k && o.z0 > 0.29f && o.z1 > 3.9f && o.bx >= 0 && o.by >= 0 && o.bx + o.bw <= W && o.by + o.bh <= H, "passing under the feet: cut at the eye", k ? o.z0 : -1); }
    { FpDash o; const float a[3] = {50, 5, 0}, b[3] = {52, 5, 0}; Check(!FpDashInEye(a, b, R, F, U, e, 0.075f, W, H, o), "far to the side: not drawn"); }
    { FpDash o; const float a[3] = {0, 300, 0}, b[3] = {3, 300, 0}; Check(FpDashInEye(a, b, R, F, U, e, 0.075f, W, H, o) && o.w0 >= 0.8f, "far away: still visible", o.w0); }
    const float c[3][3] = {{0, 0, 1}, {1, 1, 0}, {1, 0, 0}}; float q[3];
    FpDashColour(1, 20, 5, 35, 5, c, q); Check(q[2] > 0.99f, "flat is plain", q[2]);
    FpDashColour(std::cos(28 / 57.29578f), 20, 5, 35, 5, c, q); Check(q[0] > 0.99f && q[1] > 0.99f, "middle slope", q[1]);
    FpDashColour(std::cos(50 / 57.29578f), 20, 5, 35, 5, c, q); Check(q[0] > 0.99f && q[1] < 0.01f, "steep slope", q[1]);
    {   // the fan: a point put on it is found there, whatever way the eye looks
        float off = 0, along = 0; int bad = 0;
        for (int yaw = 0; yaw < 360; yaw += 15) {
            const float y = yaw / 57.29578f, F2[3] = {std::cos(y) * 0.8f, std::sin(y) * 0.8f, 0.6f}, R2[3] = {std::sin(y), -std::cos(y), 0}, U2[3] = {-0.6f * std::cos(y), -0.6f * std::sin(y), 0.8f};
            const float g[3] = {0.2f, 0.3f, -0.4f}, a[3] = {6, 10, 1}, b[3] = {9, 8, 1.5f}; FpFan f;
            if (!FpFanInEye(g, a, b, R2, F2, U2, f)) { ++bad; continue; }
            const float s = 0.6f, t = 0.3f; float p[3], q[3], N2 = 0, G0 = 0, G1 = 0;
            for (int k = 0; k < 3; ++k) p[k] = g[k] + s * (a[k] - g[k]) + t * (b[k] - g[k]);
            q[0] = q[1] = q[2] = 0; for (int k = 0; k < 3; ++k) { q[0] += p[k] * R2[k]; q[1] += p[k] * U2[k]; q[2] += p[k] * F2[k]; }
            for (int k = 0; k < 3; ++k) { const float d = q[k] - f.a[k]; N2 += d * f.n[k]; G0 += d * f.g0[k]; G1 += d * f.g1[k]; }
            off = std::max(off, std::fabs(N2)); along = std::max(along, std::max(std::fabs(G0 - s), std::fabs(G1 - t)));
        }
        Check(!bad && off < 1e-4f && along < 1e-3f, "gun line: right place in every direction", off + along);
        const float g[3] = {0, 0, 0}, a[3] = {5, 0, 0}, b[3] = {5, 0, 0}; FpFan f; Check(!FpFanInEye(g, a, b, R, F, U, f), "gun line closed to a point: left to the game");
    }
    {   // the part of the picture a ball can touch holds every point of it
        int out = 0, no = 0, in = 0;
        for (int yaw = 0; yaw < 360; yaw += 10) for (int i = 0; i < 40; ++i) {
            const float y = yaw / 57.29578f, F2[3] = {std::cos(y) * 0.8f, std::sin(y) * 0.8f, 0.6f}, R2[3] = {std::sin(y), -std::cos(y), 0}, U2[3] = {-0.6f * std::cos(y), -0.6f * std::sin(y), 0.8f};
            const float q[3] = {float(i % 7) * 3 - 9, float(i % 5) * 4 - 8, float(i % 3) - 1.5f}, r = 0.3f + (i % 4) * 0.8f; int bx[4];
            const bool k = FpBallBox(q, r, R2, F2, U2, e, W, H, bx);
            for (int a = 0; a < 200; ++a) {
                const float u = a * 0.7f, v = std::asin((a % 21) / 10.0f - 1), p[3] = {q[0] + r * std::cos(u) * std::cos(v), q[1] + r * std::sin(u) * std::cos(v), q[2] + r * std::sin(v)};
                const float x = p[0] * R2[0] + p[1] * R2[1] + p[2] * R2[2], z = p[0] * F2[0] + p[1] * F2[1] + p[2] * F2[2], up = p[0] * U2[0] + p[1] * U2[1] + p[2] * U2[2];
                if (z < 0.1f) continue;
                const float sx = (x / z + 1) / 2 * W, sy = (1 - up / z) / 2 * H;
                if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                if (!k) ++no; else if (sx < bx[0] || sy < bx[1] || sx > bx[0] + bx[2] || sy > bx[1] + bx[3]) ++out; else ++in;
            }
        }
        Check(!out && !no && in > 5000, "circles: nothing cut off", float(out + no));
    }
    printf("%d failed\n", g_bad);
    return g_bad;
}