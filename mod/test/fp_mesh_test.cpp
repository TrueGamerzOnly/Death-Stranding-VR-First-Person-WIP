// The drum in the shotgun's real mesh (saved from the running game, 12-30): argument: the folder with fpmesh_*_PART_POINTS_CORNERS.bin
#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>
#include "../src/fp_mesh.h"
int main(int argc, char** argv) {
    int bad = 0; auto check = [&](bool ok, const char* w, int v) { printf("%s  %s (%d)\n", ok ? "ok  " : "FAIL", w, v); bad += !ok; };
    WIN32_FIND_DATAA f; const std::string dir = std::string(argc > 1 ? argv[1] : ".") + "\\"; HANDLE h = FindFirstFileA((dir + "fpmesh_*.bin").c_str(), &f); int files = 0, drumAll = 0, rail = 0;
    if (h != INVALID_HANDLE_VALUE) do {
        unsigned part = 0, n = 0, c = 0; const char* p = strchr(f.cFileName + 7, '_'); if (!p || sscanf(p, "_%u_%u_%u.bin", &part, &n, &c) != 3) continue; ++files;
        std::vector<FpMeshPt> v(n); std::vector<uint16_t> idx(c); FILE* q = fopen((dir + f.cFileName).c_str(), "rb");
        fread(v.data(), 16, n, q); fseek(q, long(n) * 52, SEEK_SET); fread(idx.data(), 2, c, q); fclose(q);
        const std::vector<FpMeshPt> was = v; int drum = 0; const int ch = FpDrumPieces(v.data(), n, idx.data(), c, 1, 2, &drum); drumAll += drum; int wrong = 0, r = 0;
        for (unsigned i = 0; i < n; ++i) {
            wrong += memcmp(was[i].p, v[i].p, 12) != 0; r += was[i].bone == 2 && v[i].bone == 1;
            if (v[i].bone == 2) wrong += v[i].p[1] < -0.27f || v[i].p[1] > -0.155f || v[i].p[2] > 0.053f;
        }
        rail += r;
        for (unsigned i = 0; i + 2 < c; i += 3) wrong += (v[idx[i]].bone == 2) != (v[idx[i + 1]].bone == 2) || (v[idx[i]].bone == 2) != (v[idx[i + 2]].bone == 2);
        printf("-- part %u: %d of the drum\n", part, drum); check(!wrong, "no point moved, no triangle torn, nothing outside", wrong); check(ch == drum + r, "only the drum and the rail changed", ch);
        int again = 0; check(FpDrumPieces(v.data(), n, idx.data(), c, 1, 2, &again) == 0 && again == drum, "done twice: nothing more", again);
    } while (FindNextFileA(h, &f));
    check(files == 7, "all seven parts read", files); check(drumAll > 1500 && drumAll < 2000, "the drum is there", drumAll); check(rail > 100, "the rail stays with the gun", rail);
    printf("%d failed\n", bad); return bad != 0;
}
