// A shotgun's drum, found in the points of its mesh (test/fp_mesh_test.cpp, with the game's own mesh). The drum hangs on the body's bone (..._Hips). The bone named
// ..._Box is a rail on top. So the drum's pieces get the Box bone, the rail the body's: then the drum can be moved by that bone.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>
struct FpMeshPt { float p[3]; uint32_t bone; };
// FP62: what stands right behind the painted plate of a gun's sight (within `deep` metres ahead of it): those triangles are folded to nothing, so one looks through.
// lo, hi: the plate's box (right, ahead, up), bone: what it hangs on. Returns how many.
static int FpSightOpen(const FpMeshPt* v, uint32_t n, uint16_t* idx, uint32_t corners, const float* lo, const float* hi, uint32_t bone, float deep) {
    int out = 0; const float w = hi[0] - lo[0], h = hi[2] - lo[2]; if (!(w > 0.005f) || !(h > 0.005f)) return 0;
    for (uint32_t i = 0; i + 2 < corners; i += 3) {
        if (idx[i] >= n || idx[i + 1] >= n || idx[i + 2] >= n) return 0;
        const FpMeshPt &a = v[idx[i]], &b = v[idx[i + 1]], &c = v[idx[i + 2]]; if (a.bone != bone || b.bone != bone || c.bone != bone) continue;
        const float bx = b.p[0] - a.p[0], bz = b.p[2] - a.p[2], cx = c.p[0] - a.p[0], cz = c.p[2] - a.p[2], area = bx * cz - bz * cx; if (std::fabs(area) < 1e-9f) continue;
        bool hit = false;
        for (int q = 0; q < 81 && !hit; ++q) {
            const float fx = 0.06f + 0.11f * float(q % 9), fz = 0.06f + 0.11f * float(q / 9), x = lo[0] + w * fx - a.p[0], z = lo[2] + h * fz - a.p[2], s = (x * cz - z * cx) / area, t = (bx * z - bz * x) / area;
            if (s < 0 || t < 0 || s + t > 1) continue;
            const float y = a.p[1] + s * (b.p[1] - a.p[1]) + t * (c.p[1] - a.p[1]); hit = y > lo[1] - 0.001f && y < hi[1] + deep;
        }
        if (hit) { idx[i + 1] = idx[i + 2] = idx[i]; ++out; }
    }
    return out;
}
static constexpr float kFpDrumMid[3] = {0, -0.213f, -0.015f};  // its middle, in the mesh's axes (right, ahead, up)
// Returns how many points changed their bone. drum: how many belong to it.
static int FpDrumPieces(FpMeshPt* v, uint32_t n, const uint16_t* idx, uint32_t corners, uint32_t body, uint32_t box, int* drum) {
    std::vector<uint32_t> up(n), order(n); std::iota(up.begin(), up.end(), 0u); order = up; *drum = 0;
    auto top = [&](uint32_t a) { while (up[a] != a) a = up[a] = up[up[a]]; return a; };
    auto cell = [&](uint32_t a, int k) { return std::lround(v[a].p[k] * 20000.0f); };
    auto less = [&](uint32_t a, uint32_t b) { for (int k = 0; k < 3; ++k) if (cell(a, k) != cell(b, k)) return cell(a, k) < cell(b, k); return false; };
    std::sort(order.begin(), order.end(), less);
    for (uint32_t i = 1; i < n; ++i) if (!less(order[i - 1], order[i])) up[top(order[i])] = top(order[i - 1]);  // points in the same place are one
    for (uint32_t i = 0; i + 2 < corners; i += 3) {
        if (idx[i] >= n || idx[i + 1] >= n || idx[i + 2] >= n) return 0;
        const uint32_t a = top(idx[i]); up[top(idx[i + 1])] = a; up[top(idx[i + 2])] = a;
    }
    struct Piece { float lo[3] = {9, 9, 9}, hi[3] = {-9, -9, -9}; bool only = true; }; std::vector<Piece> all(n);
    for (uint32_t i = 0; i < n; ++i) {
        Piece& q = all[top(i)]; for (int k = 0; k < 3; ++k) { q.lo[k] = std::min(q.lo[k], v[i].p[k]); q.hi[k] = std::max(q.hi[k], v[i].p[k]); }
        q.only = q.only && (v[i].bone == body || v[i].bone == box);
    }
    int changed = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const Piece& q = all[top(i)]; const bool in = q.only && q.lo[1] >= -0.268f && q.hi[1] <= -0.158f && q.hi[1] > -0.262f && q.lo[2] >= -0.08f && q.hi[2] <= 0.052f; *drum += in;
        const uint32_t want = in ? box : v[i].bone == box ? body : v[i].bone; if (want != v[i].bone) { v[i].bone = want; ++changed; }
    }
    return changed;
}
