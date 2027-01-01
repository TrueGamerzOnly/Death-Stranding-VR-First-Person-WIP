// The picture for the PC screen (viewer.h): never past the eyes' edges, right places, steady.
#include <cstdio>
#include <cstdlib>
#include "../src/viewer.h"
using namespace viewer;
static int g_bad = 0;
static void Check(bool ok, const char* what, float v = 0) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", what, v); if (!ok) ++g_bad; }
static Quat Turn(float yaw, float pitch, float roll) {
    const float k = 0.5f / 57.29578f;
    return Mul(Mul(Quat{0, std::sin(yaw * k), 0, std::cos(yaw * k)}, Quat{std::sin(pitch * k), 0, 0, std::cos(pitch * k)}), Quat{0, 0, std::sin(roll * k), std::cos(roll * k)});
}
static float Rand() { return std::rand() / float(RAND_MAX) * 2 - 1; }
int main() {
    // a shaking, turning head; centred eyes and the headset's own off-centre ones; 16:9, 21:9, 4:3
    int out = 0, outOne = 0, n = 0;
    for (int kind = 0; kind < 2; ++kind) for (float aspect : {16 / 9.0f, 21 / 9.0f, 4 / 3.0f}) for (float deg : {60.0f, 95.0f, 110.0f, 150.0f}) {
        Steady s;
        float yaw = 0, pitch = 0, roll = 0;
        for (int i = 0; i < 4000; ++i) {
            const float w = i % 1000 > 800 ? 4.0f : 0.15f;  // now and then a fast turn
            yaw += w * (i / 1000 % 2 ? 1 : -1) * 0.5f + Rand() * 0.3f; pitch = pitch * 0.99f + Rand() * w; roll = roll * 0.98f + Rand() * w;
            const Quat q = Turn(yaw, pitch, roll);
            Eye a{q, -1.376f, kind ? 0.84f : 1.376f, 0.97f, -1.43f}, b{q, kind ? -0.84f : -1.376f, 1.376f, 0.97f, -1.43f};
            const Frame f = Place(a, b, deg, aspect, true, 1 / 72.0f, s);
            ++n;
            if (!Inside(f, q, -1.376f, 1.376f, 0.97f, -1.43f)) ++out;
            if (std::fabs(f.halfW / f.halfH - aspect) > 1e-3f) ++outOne;
        }
    }
    Check(out == 0, "steadied pictures never leave the eyes' pictures", float(out));
    Check(outOne == 0, "the window's shape is kept", float(outOne));
    Check(n == 96000, "frames looked at", float(n));
    {   // the same direction in the world, found through Rows
        float worst = 0;
        for (int i = 0; i < 2000; ++i) {
            Frame f{Turn(Rand() * 180, Rand() * 60, Rand() * 20), 1, 0.5f};
            const Quat eye = Mul(f.q, Turn(Rand() * 6, Rand() * 6, Rand() * 6));
            float m[3][4]; Rows(f, eye, m);
            const float v[3] = {Rand(), Rand() * 0.5f, -1}; float world[3], back[3];
            Rot(f.q, v, world); Rot(Inv(eye), world, back);
            for (int r = 0; r < 3; ++r) worst = std::max(worst, std::fabs(back[r] - (m[r][0] * v[0] + m[r][1] * v[1] + m[r][2] * v[2])));
        }
        Check(worst < 1e-5f, "a point of the window is found at its place in the eye", worst);
    }
    {   // shakes get smaller, a turn is not left behind
        Steady s; float in = 0, outSum = 0, before = 0, beforeIn = 0, lag = 0;
        for (int i = 0; i < 2000; ++i) {
            const float yaw = 0.4f * std::sin(i * 6.2832f * 5 / 72);  // 5 Hz
            Eye a{Turn(yaw, 0, 0), -1.376f, 1.376f, 0.97f, -1.43f};
            const Frame f = Place(a, a, 95, 16 / 9.0f, true, 1 / 72.0f, s);
            const float y = 2 * std::asin(f.q.y) * 57.29578f;
            if (i > 200) { in += std::fabs(yaw - beforeIn); outSum += std::fabs(y - before); }
            before = y; beforeIn = yaw;
        }
        Check(outSum < in * 0.25f, "a 5 Hz shake is cut to under a quarter", outSum / in);
        for (int i = 0; i < 72; ++i) { Eye a{Turn(i * 120 / 72.0f, 0, 0), -1.376f, 1.376f, 0.97f, -1.43f}; lag = Apart(Place(a, a, 95, 16 / 9.0f, true, 1 / 72.0f, s).q, a.q); }
        Check(lag < 7, "degrees behind in a 120 degrees a second turn", lag);
        Eye far{Turn(170, 0, 0), -1.376f, 1.376f, 0.97f, -1.43f};
        Check(Apart(Place(far, far, 95, 16 / 9.0f, true, 1 / 72.0f, s).q, far.q) < 8, "a recenter is followed at once", 0);
    }
    printf("%d failed\n", g_bad);
    return g_bad ? 1 : 0;
}
