// The climbing rope through the hands: places as read in the running game (12-30): anchor above, Sam's own hands 6 m down, then slack to the ground.
#include <cstdio>
#include "../src/fp_rope.h"
using namespace fprope;
static int bad = 0;
static void check(bool ok, const char* w, float v) { printf("%s  %s (%.4f)\n", ok ? "ok  " : "FAIL", w, v); bad += !ok; }
static const int N = 60, F = 2;
static void Rope(std::vector<float>& m) {
    m.assign(size_t(N + F) * 16, 0.0f); float p[3] = {-1823.684f, -760.084f, 445.866f};
    for (int i = 0; i < N + F; ++i) {
        float* x = &m[i * 16]; const bool slack = i - F > 26; const float d[3] = {slack ? 0.0f : 0.02f, slack ? -0.2f : -0.75f, slack ? -0.98f : -0.66f}; float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        x[0] = 1; x[15] = 1; for (int k = 0; k < 3; ++k) x[4 + k] = d[k] / l; x[8] = 0; x[9] = -x[6]; x[10] = x[5]; memcpy(x + 12, p, 12); if (i >= F) for (int k = 0; k < 3; ++k) p[k] += d[k] / l * 0.25f;
    }
}
static float Gap(const std::vector<float>& m, const float* at) {  // from a place to the chain
    std::vector<float> p(N * 3); for (int i = 0; i < N; ++i) memcpy(&p[i * 3], &m[(F + i) * 16 + 12], 12); const float s = Nearest(p.data(), N, at, N, 5); const int i = std::min(int(s), N - 2); float q[3]; for (int k = 0; k < 3; ++k) q[k] = p[i * 3 + k] + (p[i * 3 + 3 + k] - p[i * 3 + k]) * (s - i); return Dist(q, at);
}
int main() {
    std::vector<float> m, w; Rope(m); w = m; float at[2]; Hold h[2];
    check(Bend(m.data(), F, N, h, 30, at) == 0 && m == w, "no hand: nothing changes", 0);
    const auto from = [&](float bone, float x, float y, float z, float* o) { const int i = int(bone); for (int k = 0; k < 3; ++k) o[k] = w[(F + i) * 16 + 12 + k] + (w[(F + i + 1) * 16 + 12 + k] - w[(F + i) * 16 + 12 + k]) * (bone - i); o[0] += x; o[1] += y; o[2] += z; };
    {   // one hand 30 cm beside it
        m = w; h[0].on = true; from(22.4f, 0.30f, 0, 0, h[0].at); const int c = Bend(m.data(), F, N, h, 30, at);
        check(c > 20, "one hand: the rope moves", float(c)); check(Gap(m, h[0].at) < 0.002f, "it goes through the hand", Gap(m, h[0].at)); check(Dist(&m[F * 16 + 12], &w[F * 16 + 12]) < 1e-3f, "the anchor stays", Dist(&m[F * 16 + 12], &w[F * 16 + 12]));
        float worst = 0, line = 0; const float* a = &m[F * 16 + 12]; for (int i = 1; i < 20; ++i) { const float* p = &m[(F + i) * 16 + 12]; float ab = 0, t = 0, d = 0; for (int k = 0; k < 3; ++k) { ab += (h[0].at[k] - a[k]) * (h[0].at[k] - a[k]); t += (p[k] - a[k]) * (h[0].at[k] - a[k]); } t /= ab; for (int k = 0; k < 3; ++k) { const float e = a[k] + (h[0].at[k] - a[k]) * t - p[k]; d += e * e; } line = std::max(line, std::sqrt(d)); }
        check(line < 0.02f, "straight from the anchor to the hand", line);
        for (int i = 34; i < N; ++i) worst = std::max(worst, Dist(&m[(F + i) * 16 + 12], &w[(F + i) * 16 + 12])); check(worst < 1e-3f, "further down it is the game's", worst);
        float turn = 0, unit = 0; for (int i = 0; i + 1 < N; ++i) { float d[3], dot = 0, l = Dist(&m[(F + i) * 16 + 12], &m[(F + i + 1) * 16 + 12]); for (int k = 0; k < 3; ++k) { d[k] = (m[(F + i + 1) * 16 + 12 + k] - m[(F + i) * 16 + 12 + k]) / l; dot += d[k] * m[(F + i) * 16 + 4 + k]; } turn = std::max(turn, 1 - dot); for (int r = 0; r < 3; ++r) { float s = 0; for (int k = 0; k < 3; ++k) s += m[(F + i) * 16 + r * 4 + k] * m[(F + i) * 16 + r * 4 + k]; if (r == 1) unit = std::max(unit, std::fabs(s - 1)); } }
        check(turn < 0.002f, "every bone points at the next", turn); check(unit < 0.002f, "no bone is stretched", unit);
    }
    {   // both hands, off to different sides, the lower one far out
        m = w; h[1].on = true; from(21.3f, -0.12f, 0.1f, 0.05f, h[0].at); from(24.7f, 0.35f, 0.05f, -0.1f, h[1].at); Bend(m.data(), F, N, h, 30, at);
        check(Gap(m, h[0].at) < 0.003f, "two hands: through the left one", Gap(m, h[0].at)); check(Gap(m, h[1].at) < 0.003f, "two hands: through the right one", Gap(m, h[1].at));
    }
    {   // fists touching, and right at one bone; nothing may blow up
        m = w; from(23.0f, 0.1f, 0, 0, h[0].at); memcpy(h[1].at, h[0].at, 12); h[1].at[2] += 0.02f; Bend(m.data(), F, N, h, 30, at); float far_ = 0; for (int i = 0; i < N; ++i) far_ = std::max(far_, Dist(&m[(F + i) * 16 + 12], &w[(F + i) * 16 + 12])); check(far_ < 0.2f, "both fists together: calm", far_);
        m = w; from(23.1f, 0.10f, 0, 0, h[0].at); from(23.8f, -0.12f, 0.02f, 0, h[1].at); Bend(m.data(), F, N, h, 30, at); far_ = 0; for (int i = 0; i < N; ++i) far_ = std::max(far_, Dist(&m[(F + i) * 16 + 12], &w[(F + i) * 16 + 12])); check(far_ < 0.45f, "two fists within one bone's length: calm", far_);
    }
    {   // the loose end on the ground is nearer than the held part, out of reach, half taken
        m = w; h[1].on = false; from(50.0f, 0.05f, 0, 0, h[0].at); Bend(m.data(), F, N, h, 30, at); check(at[0] < 0, "the loose end is not taken", at[0]);
        from(22.0f, 1.5f, 0, 0, h[0].at); m = w; check(Bend(m.data(), F, N, h, 30, at) == 0, "1.5 m away: not taken", at[0]);
        from(22.5f, 0.4f, 0, 0, h[0].at); h[0].w = 0.5f; m = w; Bend(m.data(), F, N, h, 30, at); check(std::fabs(Gap(m, h[0].at) - 0.2f) < 0.03f, "half taken: half way there", Gap(m, h[0].at));
    }
    {   // FP68: the strand between two hands
        std::vector<float> m(16 * 16, 0.0f); std::vector<int> line, tail; for (int i = 0; i < 16; ++i) { m[i * 16] = m[i * 16 + 5] = m[i * 16 + 10] = m[i * 16 + 15] = 1; if (i < 11) { m[i * 16 + 13] = i * 0.07f; line.push_back(i); } else { m[i * 16 + 13] = 0.7f; m[i * 16 + 14] = -0.05f * (i - 10); tail.push_back(i); } }
        const std::vector<float> was = m; const float right[3] = {0.01f, -0.02f, 0}, far_[3] = {-0.9f, 0, 0}, close_[3] = {-0.2f, 0, 0}, mid_[3] = {-0.5f, 0, 0}, down[3] = {0, 0, -1};
        check(std::fabs(fprope::Span(m.data(), line, tail, right, far_, down, 1) - 0.7f) < 1e-4f, "strand: its own length known", 0); check(fprope::Dist(&m[10 * 16 + 12], far_) < 1e-4f && fprope::Dist(&m[12], &was[12]) < 1e-5f, "  one end stays in the right hand, the other is in the left", 0);
        bool flat = true; for (int i : line) flat = flat && std::fabs(m[i * 16 + 14]) < 1e-4f; check(flat, "  hands far apart: straight", 0); check(m[5 * 16 + 4] < -0.99f, "  its bones look along it", 0); check(std::fabs(m[13 * 16 + 12] + 0.9f) < 1e-4f && std::fabs(m[13 * 16 + 14] + 0.15f) < 1e-4f, "  the loose ends hang from the left hand", 0);
        m = was; fprope::Span(m.data(), line, tail, right, close_, down, 1); check(m[5 * 16 + 14] < -0.10f && fprope::Dist(&m[10 * 16 + 12], close_) < 1e-4f, "  hands close: it hangs through", m[5 * 16 + 14]); m = was; fprope::Span(m.data(), line, tail, right, mid_, down, 1); check(m[5 * 16 + 14] > -0.05f, "  half a metre apart: tight", m[5 * 16 + 14]);
        m = was; for (int i : line) m[i * 16 + 13] = 0.005f * i; check(fprope::Span(m.data(), line, tail, right, far_, down, 1) == 0, "  wound up in the hand: left alone", 0);
    }
    printf("%d failed\n", bad); return bad != 0;
}
