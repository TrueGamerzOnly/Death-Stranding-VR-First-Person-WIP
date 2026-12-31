// The arm solver on Sam's recorded arm: arg 1 = folder with d0_m00_bones.bin.
#include <cstdio>
#include <cstdint>
#include <string>
#include "../src/fp_arm.h"
static int bad = 0;
static void Check(bool ok, const char* w, double v = 0) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", w, v); if (!ok) ++bad; }
int main(int, char** arg) {
    using namespace fparm;
    std::vector<float> loc(181 * 12); FILE* f = nullptr;
    if (fopen_s(&f, (std::string(arg[1]) + "\\d0_m00_bones.bin").c_str(), "rb") || fread(loc.data(), 48, 181, f) != 181) { printf("no data\n"); return 1; }
    fclose(f);
    std::vector<float> m(181 * 16, 0.0f), rest;
    auto put = [&](int i, int p) {  // quaternion, place, scale -> matrix, on its parent
        const float* b = loc.data() + i * 12; const float x = b[0], y = b[1], z = b[2], w = b[3];
        float R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
        float* o = m.data() + i * 16; o[15] = 1; float t[3] = {b[4], b[5], b[6]};
        if (p >= 0) { const float* q = m.data() + p * 16; const float P[9] = {q[0], q[1], q[2], q[4], q[5], q[6], q[8], q[9], q[10]}; Mul(R, P, R); Turn(t, P, t); for (int k = 0; k < 3; ++k) t[k] += q[12 + k]; }
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) o[r * 4 + k] = R[r * 3 + k];
        for (int k = 0; k < 3; ++k) o[12 + k] = t[k];
    };
    put(0, -1); for (int i = 1; i <= 9; ++i) put(i, i - 1);
    put(35, 5); for (int i = 36; i <= 38; ++i) put(i, i - 1);
    for (int s = 0; s < 2; ++s) {
        const int H = s ? 9 : 38; FpArmSet a; a.upper = H - 2; a.fore = H - 1; a.hand = H; a.side = m[a.upper * 16 + 12] > 0 ? 1.0f : -1.0f;
        printf("-- arm %d: shoulder at %.2f %.2f %.2f, elbow %.2f %.2f %.2f, wrist %.2f %.2f %.2f\n", s, m[a.upper * 16 + 12], m[a.upper * 16 + 13], m[a.upper * 16 + 14], m[a.fore * 16 + 12], m[a.fore * 16 + 13], m[a.fore * 16 + 14], m[H * 16 + 12], m[H * 16 + 13], m[H * 16 + 14]);
        // three finger roots and two helpers on the forearm, placed for the test
        const float* w = m.data() + H * 16 + 12, *e = m.data() + (H - 1) * 16 + 12; float dir[3] = {w[0] - e[0], w[1] - e[1], w[2] - e[2]}; Norm(dir);
        float side_[9]; const float ah[3] = {0, 1, 0.2f}; Axes(dir, ah, side_);
        for (int i = 0; i < 5; ++i) {
            float* o = m.data() + (100 + i) * 16; memset(o, 0, 64); o[0] = o[5] = o[10] = o[15] = 1;
            for (int k = 0; k < 3; ++k) o[12 + k] = i < 3 ? w[k] + dir[k] * 0.09f + side_[3 + k] * (0.03f - 0.03f * i) : e[k] + (w[k] - e[k]) * (i == 4 ? 0.95f : 0.4f);
        }
        a.index = 100; a.middle = 101; a.pinky = 102;
        a.bones = {{H - 2, 0, false}, {H - 1, 1, false}, {H, 2, false}, {100, 2, false}, {101, 2, false}, {102, 2, false}, {103, 1, true}, {104, 1, true}};
        rest = m;
        const auto P = [&](const std::vector<float>& v, int b) { return v.data() + b * 16 + 12; };
        const auto gap = [](const float* x, const float* y) { return std::sqrt((x[0] - y[0]) * (x[0] - y[0]) + (x[1] - y[1]) * (x[1] - y[1]) + (x[2] - y[2]) * (x[2] - y[2])); };
        const float l1 = gap(P(rest, H - 2), P(rest, H - 1)), l2 = gap(P(rest, H - 1), P(rest, H));
        Check(l1 > 0.2 && l1 < 0.36 && l2 > 0.2 && l2 < 0.36, "arm lengths like a man's", l1 + l2);
        FpArmGoal g; const float* S = P(rest, H - 2); const float F[3] = {0, 1, 0}, T[3] = {0, 0, 1}; memcpy(g.fingers, F, 12); memcpy(g.thumb, T, 12);
        g.wrist[0] = S[0]; g.wrist[1] = S[1] + 0.35f; g.wrist[2] = S[2] - 0.15f; FpArmMove mv;
        const bool ok = FpArmSolve(m.data(), a, g, &mv);
        Check(ok && gap(P(m, H), g.wrist) < 1e-4, "hand held out in front: the wrist is there", gap(P(m, H), g.wrist));
        Check(std::fabs(gap(P(m, H - 2), P(m, H - 1)) - l1) < 1e-4 && std::fabs(gap(P(m, H - 1), P(m, H)) - l2) < 1e-4 && gap(P(m, H - 2), S) < 1e-6, "  arm as long as before, shoulder untouched");
        const float* E = P(m, H - 1); const float mid = (S[2] + g.wrist[2]) / 2; Check(E[2] < mid - 0.05f && (E[0] - S[0]) * a.side > 0, "  elbow down and outwards", E[2] - mid);
        float in[3], ac[3]; for (int k = 0; k < 3; ++k) { in[k] = P(m, 101)[k] - P(m, H)[k]; ac[k] = P(m, 100)[k] - P(m, 102)[k]; } Norm(in); Norm(ac);
        Check(Dot(in, F) > 0.999f && Dot(ac, T) > 0.999f, "  fingers ahead, thumb up", Dot(ac, T));
        bool square = true; for (const FpArmBone& b : a.bones) for (int r = 0; r < 3; ++r) { const float* v = m.data() + b.bone * 16 + r * 4; square = square && std::fabs(Dot(v, v) - 1) < 1e-2; } Check(square, "  no bone is squeezed");
        const float along = gap(P(m, 104), P(m, H)); Check(along < 0.02f, "  the helper by the wrist stays by the wrist", along);
        m = rest; g.wrist[1] = S[1] + l1 + l2 + 0.05f; g.wrist[2] = S[2]; FpArmSolve(m.data(), a, g, &mv); Check(gap(P(m, H), g.wrist) < 1e-3, "5 cm out of reach: stretched to it", gap(P(m, H), g.wrist));
        m = rest; g.wrist[1] = S[1] + 3; FpArmSolve(m.data(), a, g, &mv); Check(gap(P(m, H), S) < (l1 + l2) * 1.21f, "3 m away: no rubber arm", gap(P(m, H), S));
        m = rest; memcpy(g.wrist, S, 12); g.wrist[1] += 0.01f; Check(FpArmSolve(m.data(), a, g, &mv) && gap(P(m, H), S) > 0.03f, "hand at the shoulder: survived", gap(P(m, H), S));
        m = rest; g.weight = 0; g.wrist[1] = S[1] + 0.3f; FpArmSolve(m.data(), a, g, &mv); Check(gap(P(m, H), P(rest, H)) < 1e-3, "weight 0: the game's hand", gap(P(m, H), P(rest, H))); g.weight = 1;
        float worst = 0; std::vector<float> last;
        for (int i = 0; i <= 200; ++i) {
            m = rest; const float k = i / 200.0f; g.wrist[0] = S[0] - a.side * 0.35f * k; g.wrist[1] = S[1] + 0.25f + 0.2f * k; g.wrist[2] = S[2] - 0.45f + 0.75f * k; FpArmSolve(m.data(), a, g, &mv);
            if (!last.empty()) worst = std::max(worst, gap(P(m, H - 1), P(last, H - 1))); last = m;
        }
        Check(worst < 0.02f, "a slow sweep from hip to face: the elbow never jumps", worst);
        m = rest; const float q = 0.4f; const float turn[9] = {std::cos(q), std::sin(q), 0, -std::sin(q), std::cos(q), 0, 0, 0, 1}; memcpy(g.aim, turn, 36); g.aimW = 1; g.wrist[0] = S[0]; g.wrist[1] = S[1] + 0.35f; g.wrist[2] = S[2]; FpArmSolve(m.data(), a, g, &mv);
        float off = 0; for (int k = 0; k < 9; ++k) off = std::max(off, std::fabs(mv.d[k] - turn[k])); Check(off < 1e-3, "aiming: the hand keeps the game's hold, turned with the aim", off);
        m = rest;
    }
    {   // the grip: right hand held out like a fist round a stick, thumb up
        const float x[3] = {1, 0, 0}, y[3] = {0, -1, 0}, z[3] = {0, 0, -1}, p[3] = {0.2f, 0.5f, 1.2f}; float w[3], fi[3], t[3];
        FpArmFromGrip(1, x, y, z, p, 0.09f, 0.02f, w, fi, t); Check(fi[1] == 1 && t[2] == 1 && std::fabs(w[1] - 0.41f) < 1e-5 && w[0] > p[0], "right grip: fingers ahead, thumb up, wrist behind the palm");
        FpArmFromGrip(0, x, y, z, p, 0.09f, 0.02f, w, fi, t); Check(w[0] < p[0], "  left: the back of the hand is on the other side");
    }
    {   // held or only near
        FpHeld g, n; bool held = false, near_ = false; int first = -1;
        for (int i = 0; i < 100; ++i) {
            const float a = 0.01f * i, h[9] = {std::cos(a), std::sin(a), 0, -std::sin(a), std::cos(a), 0, 0, 0, 1}, b[3] = {0.3f, 0.002f * i, 1}, rel[3] = {0.05f, 0.1f, 0}; float p[3]; Turn(rel, h, p);
            const float still[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, q[3] = {0.35f - b[0], 0.1f - b[1], 0};
            held = g.Step(p, h, h, b, h); if (held && first < 0) first = i; near_ = near_ || n.Step(q, still, h, b, h);
        }
        Check(held && first < 40, "a gun in the hand is recognized, frames", first); Check(!near_, "a case on the hip next to it is not");
    }
    {   // FP58: a left hand closed like the right one: hands built as mirror images, each moved somewhere else, the left one open
        std::vector<float> h(20 * 16, 0.0f); FpArmSet L, R; L.hand = 0; L.middle = 1; L.index = 2; L.pinky = 3; R.hand = 10; R.middle = 11; R.index = 12; R.pinky = 13;
        const float at[6][3] = {{0, 0, 0}, {0, 0.09f, 0}, {0.01f, 0.088f, 0.03f}, {0, 0.08f, -0.04f}, {0.03f, 0.12f, 0.02f}, {0.05f, 0.10f, 0.02f}}; float e1[3] = {0.3f, 0.5f, 0.81f}; Norm(e1);
        for (int i = 0; i < 6; ++i) {
            float r[9], x[3] = {0.2f, 0.9f, 0.1f}, y[3] = {0.1f * i, 0.2f, 1}; Axes(x, y, r); if (i > 3) { float b[9]; About(e1, 0.5f * i, b); Mul(r, b, r); }
            float* q = h.data() + (10 + i) * 16, *l = h.data() + i * 16; q[15] = l[15] = 1;
            for (int a = 0; a < 3; ++a) for (int k = 0; k < 3; ++k) { q[a * 4 + k] = r[a * 3 + k]; l[a * 4 + k] = -(k == 0 ? -r[a * 3 + k] : r[a * 3 + k]); }
            for (int k = 0; k < 3; ++k) { q[12 + k] = at[i][k]; l[12 + k] = k == 0 ? -at[i][k] : at[i][k]; }
        }
        std::vector<float> want = h; float s[9]; const float e2[3] = {0.6f, 0, 0.8f}, e3[3] = {0, 0.6f, 0.8f}; About(e2, 1.1f, s);
        const auto put = [&](std::vector<float>& v, int from, const float* d, float dx) { for (int i = from; i < from + 6; ++i) { float* m_ = v.data() + i * 16; for (int a = 0; a < 4; ++a) Turn(m_ + a * 4, d, m_ + a * 4); m_[12] += dx; } };
        float s2[9]; About(e3, -0.7f, s2); put(want, 0, s, 0.4f); put(h, 0, s, 0.4f); put(h, 10, s2, -0.3f); put(want, 10, s2, -0.3f);
        for (int i = 4; i < 6; ++i) { float b[9]; About(e2, 0.9f, b); float* m_ = h.data() + i * 16; for (int a = 0; a < 3; ++a) Turn(m_ + a * 4, b, m_ + a * 4); m_[13] += 0.05f; }
        const std::vector<FpArmTwin> twins = {{4, 14}, {5, 15}}; std::vector<float> none = h, half = h;
        const bool ok = FpArmMirror(h.data(), L, R, twins, 1), ok0 = FpArmMirror(none.data(), L, R, twins, 0); FpArmMirror(half.data(), L, R, twins, 0.5f);
        float worst = 0; for (size_t i = 0; i < h.size(); ++i) worst = std::max(worst, std::fabs(h[i] - want[i]));
        Check(ok && worst < 1e-4f, "left hand closed like the right one", worst);
        Check(ok0 && std::fabs(none[4 * 16 + 13] - want[4 * 16 + 13]) > 0.02f && std::fabs(half[4 * 16 + 13] - (none[4 * 16 + 13] + want[4 * 16 + 13]) / 2) < 1e-4f, "  none of it, half of it");
        for (int k = 0; k < 3; ++k) h[k] = -h[k]; Check(!FpArmMirror(h.data(), L, R, twins, 1), "  not built as mirror images: left alone");
    }
    {   // spin: 0.3 rad in 0.05 s about an axis = 6 rad/s about it, whatever way the thing lay; and it moves a point the way the turn does
        const float e[3] = {0.6f, 0, 0.8f}, e0[3] = {0, 0.6f, 0.8f}, pt[3] = {0.2f, -0.1f, 0.3f}; float a[9], r[9], b[9], w[3], p0[3], p1[3], small_[9]; About(e0, 0.9f, a); About(e, 0.3f, r); Mul(a, r, b); Spin(a, b, 0.05f, w);
        Check(std::fabs(w[0] - 3.6f) < 1e-3f && std::fabs(w[1]) < 1e-3f && std::fabs(w[2] - 4.8f) < 1e-3f, "spin of a turning hand", w[2]);
        About(e, 0.01f, small_); Mul(a, small_, b); Spin(a, b, 0.01f, w); Turn(pt, a, p0); Turn(pt, b, p1); const float v[3] = {w[1] * p0[2] - w[2] * p0[1], w[2] * p0[0] - w[0] * p0[2], w[0] * p0[1] - w[1] * p0[0]}; float off = 0; for (int k = 0; k < 3; ++k) off = std::max(off, std::fabs((p1[k] - p0[k]) / 0.01f - v[k]));
        Check(off < 0.01f, "  a point on it goes where the turn takes it", off);
        Spin(a, a, 0.05f, w); Check(Dot(w, w) < 1e-6f, "  still hand: none", Dot(w, w));
    }
    printf("%d failed\n", bad); return bad != 0;
}
