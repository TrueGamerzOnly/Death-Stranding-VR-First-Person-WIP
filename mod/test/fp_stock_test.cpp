#include <cstdio>
#include "../src/fp_stock.h"
using namespace fpstock;
static int bad = 0;
static void check(bool ok, const char* w, float v) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", w, v); bad += !ok; }
static void Ypr(float yaw, float pitch, float roll, float* q) {
    const float y[4] = {0, std::sin(yaw / 2), 0, std::cos(yaw / 2)}, x[4] = {std::sin(pitch / 2), 0, 0, std::cos(pitch / 2)}, z[4] = {0, 0, std::sin(roll / 2), std::cos(roll / 2)};
    float t[4]; Mul(x, z, t); Mul(y, t, q);
}
static float Gap(const float* a, const float* b) { const float f[3] = {0, 0, -1}; float p[3], q[3]; Rot(a, f, p); Rot(b, f, q); return std::acos(std::clamp(p[0] * q[0] + p[1] * q[1] + p[2] * q[2], -1.0f, 1.0f)) * 57.2958f; }
int main() {
    const float R[3] = {0.1f, 1.4f, -0.2f}, hold[3] = {-0.03f, -0.02f, -0.34f}; float q[4], was[4], L[3], o[3];
    {   // taking hold: nothing moves
        Stock s; Ypr(0.3f, 0.1f, 0.2f, q); memcpy(was, q, 16); Rot(q, hold, o); for (int k = 0; k < 3; ++k) L[k] = R[k] + o[k]; L[1] += 0.03f;
        s.Step(true, q, R, L, nullptr, 0.011f); check(Gap(q, was) < 0.05f, "taking hold does not move the barrel", Gap(q, was)); check(s.two == 1.0f, "a long weapon goes with both hands", s.two);
    }
    {   // the left hand moves, the right wrist stays: the barrel follows the line
        Stock s; float t[4]; Ypr(0, 0, 0, q); for (int k = 0; k < 3; ++k) L[k] = R[k] + hold[k]; s.Step(true, q, R, L, nullptr, 0.011f);
        Ypr(0.2f, 0.15f, 0, t); Rot(t, hold, o); for (int k = 0; k < 3; ++k) L[k] = R[k] + o[k];
        Ypr(0, 0, 0, q); s.Step(true, q, R, L, nullptr, 0.011f); check(Gap(q, t) < 0.6f, "the barrel goes with the left hand", Gap(q, t));
        Ypr(0.37f, 0.15f, 0, q); s.Step(true, q, R, L, nullptr, 0.011f); check(Gap(q, t) < 1.5f, "a bent right wrist does not turn it", Gap(q, t));
        const float u[3] = {0, 1, 0}; float a[3]; Ypr(0.2f, 0.15f, 0.5f, q); s.Step(true, q, R, L, nullptr, 0.011f); Rot(q, u, a); check(a[0] < -0.3f, "tilting it is the right hand's", a[0]);
    }
    {   // a handgun: hands together, the right hand points
        Stock s; const float cup[3] = {-0.04f, -0.03f, -0.03f}; Ypr(0, 0, 0, was); memcpy(q, was, 16); for (int k = 0; k < 3; ++k) L[k] = R[k] + cup[k];
        s.Step(true, q, R, L, nullptr, 0.011f); L[0] += 0.03f; s.Step(true, q, R, L, nullptr, 0.011f); check(Gap(q, was) < 0.05f, "hands together: only the right one", Gap(q, was));
    }
    {   // at the shoulder, both hands tremble: less than without
        const float S[3] = {0.12f, 1.42f, 0.05f}; float sum[2] = {}; Ypr(0, 0, 0, was);
        for (int m = 0; m < 2; ++m) {
            Stock s;
            for (int i = 0; i < 2000; ++i) {
                float r2[3], l2[3]; memcpy(q, was, 16);
                for (int k = 0; k < 3; ++k) { r2[k] = R[k] + 0.002f * std::sin(i * (0.9f + 0.31f * k)); l2[k] = R[k] + hold[k] + 0.002f * std::sin(i * (1.1f + 0.23f * k) + 1); }
                s.Step(true, q, r2, l2, m ? S : nullptr, 0.011f); if (i > 200) sum[m] += Gap(q, was);
            }
        }
        check(sum[1] < sum[0] * 0.85f, "the shoulder steadies: part of the shake left", sum[1] / sum[0]);
        Stock s; float S2[3]; memcpy(S2, S, 12); float worst = 0; for (int k = 0; k < 3; ++k) L[k] = R[k] + hold[k];  // the head leans 6 cm over
        for (int i = 0; i < 400; ++i) { S2[0] = S[0] - 0.06f * std::min(i / 60.0f, 1.0f); memcpy(q, was, 16); s.Step(true, q, R, L, S2, 0.011f); worst = std::max(worst, Gap(q, was)); }
        check(worst < 2.5f, "leaning the head hardly steers", worst); check(Gap(q, was) < 0.3f, "and wears off", Gap(q, was));
    }
    {   // let go and take hold elsewhere
        Stock s; Ypr(0, 0, 0, was); memcpy(q, was, 16); for (int k = 0; k < 3; ++k) L[k] = R[k] + hold[k]; s.Step(true, q, R, L, nullptr, 0.011f); s.Step(false, q, R, L, nullptr, 0.011f);
        L[1] -= 0.1f; memcpy(q, was, 16); s.Step(true, q, R, L, nullptr, 0.011f); check(Gap(q, was) < 0.05f, "a new hold is the new line", Gap(q, was));
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
