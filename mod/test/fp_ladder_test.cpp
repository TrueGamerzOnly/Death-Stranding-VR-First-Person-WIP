// The rungs, with the places of Sam's own hands as recorded on a ladder in the game (12-30).
#include <cstdio>
#include "../src/fp_ladder.h"
using namespace fpladder;
static int bad = 0;
static void check(bool ok, const char* w, double v) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", w, v); bad += !ok; }
static double Gap(const double* a, const double* b) { double s = 0; for (int k = 0; k < 3; ++k) s += (a[k] - b[k]) * (a[k] - b[k]); return std::sqrt(s); }
int main() {
    // middle finger's joint and from the wrist to it, as logged
    const double L[3][3] = {{-1838.24, -765.408, 441.9}, {-1838.468, -765.132, 442.842}, {-1838.683, -764.853, 443.776}}, R[2][3] = {{-1838.285, -765.248, 442.378}, {-1838.508, -764.972, 443.315}};
    const float lw[3] = {-0.02f, 0.091f, -0.014f}, rw[3] = {-0.087f, 0.032f, 0.014f};
    // Sam looks along the ladder's lean: (-0.219, 0.267) level; his right is a quarter turn clockwise
    const float n = std::sqrt(0.219f * 0.219f + 0.267f * 0.267f), right[3] = {0.267f / n, 0.219f / n, 0};
    const auto pose = [&](const double* m, const float* w) { Pose p{}; for (int k = 0; k < 3; ++k) { p.wrist[k] = m[k] - w[k]; p.fingers[k] = w[k]; } p.thumb[2] = 1; return p; };
    Ladder l; double t = 10; Pose o; const auto rest = [&](int h, const Pose& p, double s) { for (const double e = t + s; t < e; t += 0.0139) l.See(h, p, right, t); };
    check(!l.Take(0, L[0], o), "nothing known: no rung", 0);
    rest(0, pose(L[0], lw), 0.2); check(!l.ok, "one hand is not enough", 0); rest(1, pose(R[0], rw), 0.2); check(l.ok, "both hands: the ladder is known", l.up[2]);
    const float want[3] = {-0.219f, 0.267f, 0.939f}; float c = 0; for (int k = 0; k < 3; ++k) c += want[k] * l.up[k]; check(c > 0.99f, "its lean, from the first two grips", c);
    // the next rungs, foretold before Sam's hands are there
    Pose p = pose(L[1], lw); double q[3]; memcpy(q, p.wrist, 24); q[2] += 0.12; q[0] += 0.05; check(l.Take(0, q, o) && Gap(o.wrist, p.wrist) < 0.14, "left hand reaching one step up", Gap(o.wrist, p.wrist));
    rest(0, p, 0.2); rest(1, pose(R[1], rw), 0.2); c = 0; for (int k = 0; k < 3; ++k) c += want[k] * l.up[k]; check(c > 0.9995f, "the lean after one step: exact", c);
    p = pose(L[2], lw); memcpy(q, p.wrist, 24); for (int k = 0; k < 3; ++k) q[k] += l.up[k] * 0.2f; check(l.Take(0, q, o) && Gap(o.wrist, p.wrist) < 0.02, "20 cm over a rung: on that rung", Gap(o.wrist, p.wrist));
    for (int k = 0; k < 3; ++k) q[k] = p.wrist[k] + l.up[k] * 0.3f; l.Take(0, q, o); check(std::fabs(Gap(o.wrist, p.wrist) - 0.5) < 0.02, "30 cm over it: on the next one", Gap(o.wrist, p.wrist));
    for (int k = 0; k < 3; ++k) q[k] = p.wrist[k] + l.side[k] * 0.07f; l.Take(0, q, o); check(std::fabs(Gap(o.wrist, p.wrist) - 0.07) < 0.02, "7 cm further in: there", Gap(o.wrist, p.wrist));
    for (int k = 0; k < 3; ++k) q[k] = p.wrist[k] - l.side[k] * 0.3f; l.Take(0, q, o); check(std::fabs(Gap(o.wrist, p.wrist) - 0.03) < 0.01, "30 cm to the left: at the end of the rung", Gap(o.wrist, p.wrist));
    memcpy(q, p.wrist, 24); q[0] += 0.5; q[1] -= 0.6; check(!l.Take(0, q, o), "far from the ladder: no hold", 0);
    Ladder was = l; p = pose(L[2], lw); p.wrist[2] += 0.23; rest(0, p, 0.3); l.Take(0, L[1], o); Pose o2; was.Take(0, L[1], o2); check(Gap(o.wrist, o2.wrist) < 1e-6, "a hand resting between rungs changes nothing", Gap(o.wrist, o2.wrist));
    t += 2; l.See(0, p, right, t); check(!l.ok, "off the ladder: forgotten", 0);
    Ladder b; t = 50; Pose x = pose(L[0], lw), y = x; y.wrist[0] += 0.3; for (int i = 0; i < 40; ++i, t += 0.0139) { b.See(0, x, right, t); b.See(1, y, right, t); } check(!b.ok, "both hands at one height: no ladder", 0);
    printf("%d failed\n", bad); return bad != 0;
}
