// FP61: a weapon's mesh as the graphics card has it. A shotgun's drum is a piece of its body's mesh without a bone of its own: it gets one here (fp_mesh.h).
// Part +0xe0 the mesh by distance, +0x90 its list (0x10 each, the nearest first), mesh +0x138 its data: +8 how many streams, +0x10 their list. A stream (exe+0x3b9b688):
// +0x30 how many, +0x34 bytes each, +0x100 the buffer, +0x108 from where in it. 0 = places and bones (16 bytes), 1, 2 = the look, 3 = triangles (2 bytes each).
// Mesh +0x98 its bones (exe+0x3c11f18): +0x20 how many, +0x28 their numbers (2 bytes each), +0x30 how many, +0x38 the inverse of each one's place at rest (64 bytes each).
// The game gives the card only the bones on that list, though the points hold the skeleton's numbers: a bone not listed is whatever was there before.
#include "fp_mesh.h"
struct FpMeshBuf { ID3D12Resource* res = nullptr; uint64_t at = 0; uint32_t count = 0, each = 0; };
struct FpMeshJob { uint8_t* mesh = nullptr; int part = 0; FpMeshBuf s[4]; ID3D12Resource* back = nullptr; int step = 0; uint32_t body = 0, box = 0; float rest[16] = {}; bool look = false, open = false; float lo[3] = {}, hi[3] = {}; };
static std::vector<FpMeshJob> g_fpMshJobs; static SRWLOCK g_fpMshLock = SRWLOCK_INIT; static std::atomic<bool> g_fpMshBusy{false};
static std::vector<ID3D12Resource*> g_fpMshDone;  // under the lock: buffers to give back once the card is through with them
static ID3D12CommandAllocator* g_fpMshAlloc = nullptr; static ID3D12GraphicsCommandList* g_fpMshList = nullptr; static ID3D12Fence* g_fpMshFence = nullptr; static uint64_t g_fpMshMark = 0;
static uint64_t FpMeshBytes(const FpMeshBuf& b) { return uint64_t(b.count) * b.each; }
static bool FpMeshRead(uint8_t* part, FpMeshJob& j) {
    uint8_t *lod = nullptr, *list = nullptr, *data = nullptr, *one = nullptr, *vt = nullptr; int n = 0;
    if (!FpRead(&lod, part + 0xe0, 8) || !lod || !FpRead(&list, lod + 0x90, 8) || !list || !FpRead(&j.mesh, list, 8) || !j.mesh || !FpRead(&data, j.mesh + 0x138, 8) || !data) return false;
    if (!FpRead(&n, data + 8, 4) || n != 4 || !FpRead(&list, data + 0x10, 8) || !list) return false;
    static const uint32_t each[4] = {16, 28, 8, 2};
    for (int i = 0; i < 4; ++i) {
        FpMeshBuf& b = j.s[i];
        if (!FpRead(&one, list + i * 8, 8) || !one || !FpRead(&vt, one, 8) || vt != g_base + 0x3b9b688) return false;
        if (!FpRead(&b.count, one + 0x30, 4) || !FpRead(&b.each, one + 0x34, 4) || !FpRead(&b.res, one + 0x100, 8) || !FpRead(&b.at, one + 0x108, 8) || !b.res) return false;
        if (b.each != each[i] || !b.count || b.count > 400000) return false;
    }
    return true;
}
struct FpMeshBones { int n = 0; uint8_t *ids = nullptr, *rest = nullptr; uint16_t id[64] = {}; int Find(uint32_t b) const { for (int i = 0; i < n; ++i) if (id[i] == b) return i; return -1; } };
static bool FpMeshBoneList(uint8_t* mesh, FpMeshBones& o) {
    uint8_t *l = nullptr, *vt = nullptr; int m = 0;
    return FpRead(&l, mesh + 0x98, 8) && l && FpRead(&vt, l, 8) && vt == g_base + 0x3c11f18 && FpRead(&o.n, l + 0x20, 4) && FpRead(&m, l + 0x30, 4) && o.n == m && o.n > 0 && o.n <= 64
        && FpRead(&o.ids, l + 0x28, 8) && FpRead(&o.rest, l + 0x38, 8) && o.ids && o.rest && FpRead(o.id, o.ids, size_t(o.n) * 2);
}
// The drum's bone on the mesh's list, in the place of the body's (which nothing there uses any more). True: it is on the list.
static bool FpMeshListBox(const FpMeshJob& j) {
    FpMeshBones b; if (!FpMeshBoneList(j.mesh, b)) return false;
    if (b.Find(j.box) >= 0) return true;
    const int at = b.Find(j.body); if (at < 0 || j.rest[15] != 1.0f) return false;
    const uint16_t id = uint16_t(j.box); SIZE_T done = 0;
    return WriteProcessMemory(GetCurrentProcess(), b.rest + at * 64, j.rest, 64, &done) && WriteProcessMemory(GetCurrentProcess(), b.ids + at * 2, &id, 2, &done);
}
static ID3D12Resource* FpMeshBuffer(ID3D12Device* d, D3D12_HEAP_TYPE type, uint64_t bytes) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = type; D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = bytes; rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* r = nullptr; d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, type == D3D12_HEAP_TYPE_READBACK ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&r)); return r;
}
static bool FpMeshBegin(ID3D12Device* d) {
    if (!g_fpMshFence && FAILED(d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fpMshFence)))) return false;
    if (!g_fpMshAlloc && FAILED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_fpMshAlloc)))) return false;
    if (g_fpMshFence->GetCompletedValue() < g_fpMshMark || FAILED(g_fpMshAlloc->Reset())) return false;
    if (g_fpMshList) return SUCCEEDED(g_fpMshList->Reset(g_fpMshAlloc, nullptr));
    return SUCCEEDED(d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_fpMshAlloc, nullptr, IID_PPV_ARGS(&g_fpMshList)));
}
static void FpMeshEnd(ID3D12CommandQueue* q) { g_fpMshList->Close(); ID3D12CommandList* l[1] = {g_fpMshList}; o_execute(q, 1, l); q->Signal(g_fpMshFence, ++g_fpMshMark); }
// FP62: the small flat parts of a gun: the glass of its sight is one (6 points, a little screen with a reticle painted on it). By mesh, in the gun's space at rest.
struct FpSight { uint8_t* mesh = nullptr; int part = 0; uint32_t n = 0, corners = 0, bone = 0; float lo[3], hi[3], p[24][3], unrest[16] = {}; };
static std::vector<FpSight> g_fpSights; static SRWLOCK g_fpSightLock = SRWLOCK_INIT;
static void FpMeshLook(const FpMeshJob& j) {
    void* p = nullptr; const FpMeshBuf& pts = j.s[0]; if (FAILED(j.back->Map(0, nullptr, &p)) || !p) return;
    std::vector<FpMeshPt> v(pts.count); memcpy(v.data(), p, FpMeshBytes(pts)); D3D12_RANGE none{0, 0}; j.back->Unmap(0, &none);
    FpSight s; s.mesh = j.mesh; s.part = j.part; s.n = pts.count; s.corners = j.s[3].count; s.bone = v[0].bone; for (int k = 0; k < 3; ++k) { s.lo[k] = 9; s.hi[k] = -9; }
    for (size_t i = 0; i < v.size(); ++i) for (int k = 0; k < 3; ++k) { s.lo[k] = std::min(s.lo[k], v[i].p[k]); s.hi[k] = std::max(s.hi[k], v[i].p[k]); if (i < 24) s.p[i][k] = v[i].p[k]; }
    FpMeshBones b; if (const int at = FpMeshBoneList(j.mesh, b) ? b.Find(s.bone) : -1; at < 0 || !FpRead(s.unrest, b.rest + at * 64, 64)) s.unrest[15] = 0;
    AcquireSRWLockExclusive(&g_fpSightLock); g_fpSights.erase(std::remove_if(g_fpSights.begin(), g_fpSights.end(), [&](const FpSight& o) { return o.mesh == j.mesh; }), g_fpSights.end()); if (g_fpSights.size() > 60) g_fpSights.erase(g_fpSights.begin()); g_fpSights.push_back(s); ReleaseSRWLockExclusive(&g_fpSightLock);
    static int says = 0; if (says++ < 100) Log("FPB small part %d: %u points, %u corners, bone %u, x %.3f to %.3f, y %.3f to %.3f, z %.3f to %.3f", s.part, s.n, s.corners, s.bone, s.lo[0], s.hi[0], s.lo[1], s.hi[1], s.lo[2], s.hi[2]);
}
// The sight's window: what stands behind the plate goes out of the list of triangles.
static void FpMeshOpen(ID3D12CommandQueue* q, ID3D12Device* d, const FpMeshJob& j) {
    static int says = 0; void *p = nullptr, *o = nullptr; const FpMeshBuf &pts = j.s[0], &tri = j.s[3]; if (FAILED(j.back->Map(0, nullptr, &p)) || !p) return;
    std::vector<FpMeshPt> v(pts.count); memcpy(v.data(), p, FpMeshBytes(pts)); std::vector<uint16_t> idx(tri.count); memcpy(idx.data(), static_cast<uint8_t*>(p) + FpMeshBytes(pts), FpMeshBytes(tri));
    D3D12_RANGE none{0, 0}; j.back->Unmap(0, &none);
    static const int dump = IniInt(L"FirstPerson", L"MeshDump", 0), deep = IniInt(L"FirstPerson", L"SightDeep", 150);  // lab; mm: the wall behind the plate and the front glass, which is drawn from behind too
    if (dump) { char t[MAX_PATH]; GetTempPathA(200, t); char f[MAX_PATH]; sprintf_s(f, "%sfpsight_%02x_%d_%u_%u.bin", t, g_fpGunKind.load(), j.part, pts.count, tri.count); FILE* w = nullptr; if (!fopen_s(&w, f, "wb") && w) { fwrite(v.data(), 16, v.size(), w); fwrite(idx.data(), 2, idx.size(), w); fclose(w); } }
    const int gone = FpSightOpen(v.data(), pts.count, idx.data(), tri.count, j.lo, j.hi, j.body, deep / 1000.0f); if (!gone) return;
    ID3D12Resource* const up = FpMeshBuffer(d, D3D12_HEAP_TYPE_UPLOAD, FpMeshBytes(tri)); if (!up) return; bool sent = false;
    if (SUCCEEDED(up->Map(0, nullptr, &o)) && o) { memcpy(o, idx.data(), FpMeshBytes(tri)); up->Unmap(0, nullptr); if (FpMeshBegin(d)) { g_fpMshList->CopyBufferRegion(tri.res, tri.at, up, 0, FpMeshBytes(tri)); FpMeshEnd(q); sent = true; } }
    g_fpMshDone.push_back(up);
    if (says++ < 60) Log("FPB sight: part %d, %d triangles behind the plate taken out%s", j.part, gone, sent ? "" : ", NOT sent");
}
// The points are here: the drum's pieces get their bone, the points go back.
static void FpMeshChange(ID3D12CommandQueue* q, ID3D12Device* d, const FpMeshJob& j) {
    static std::atomic<int> says{0}; const FpMeshBuf &pts = j.s[0], &tri = j.s[3]; void *p = nullptr, *o = nullptr;
    if (FAILED(j.back->Map(0, nullptr, &p)) || !p) return;
    std::vector<FpMeshPt> v(pts.count); memcpy(v.data(), p, FpMeshBytes(pts)); std::vector<uint16_t> idx(tri.count); memcpy(idx.data(), static_cast<uint8_t*>(p) + FpMeshBytes(pts), FpMeshBytes(tri));
    D3D12_RANGE none{0, 0}; j.back->Unmap(0, &none);
    int drum = 0; const int changed = FpDrumPieces(v.data(), pts.count, idx.data(), tri.count, j.body, j.box, &drum);
    if (drum) {
        FpMeshBones b; bool left = false; for (const auto& q2 : v) left = left || q2.bone == j.body;
        if (!FpMeshBoneList(j.mesh, b) || (b.Find(j.box) < 0 && (left || !FpMeshListBox(j)))) { if (says++ < 60) Log("FPB drum mesh: part %d, no room for the drum's bone, left as it is", j.part); return; }
    }
    if (!changed) return;
    ID3D12Resource* const up = FpMeshBuffer(d, D3D12_HEAP_TYPE_UPLOAD, FpMeshBytes(pts)); if (!up) return;
    bool sent = false;
    if (SUCCEEDED(up->Map(0, nullptr, &o)) && o) {
        memcpy(o, v.data(), FpMeshBytes(pts)); up->Unmap(0, nullptr);
        if (FpMeshBegin(d)) { g_fpMshList->CopyBufferRegion(pts.res, pts.at, up, 0, FpMeshBytes(pts)); FpMeshEnd(q); sent = true; }
    }
    g_fpMshDone.push_back(up);
    if (says++ < 60) Log("FPB drum mesh: part %d, %u points, %d of the drum, %d got another bone%s", j.part, pts.count, drum, changed, sent ? "" : ", NOT sent");
}
// FP66: what the sight's plate is painted with. Mesh +0xf0 its list (0x10 the ShadingGroup), group +0x20 the RenderEffectResource, +0x30 its set of techniques: +8 the first,
// there +0x58 how many bindings, +0x60 the list (0x28 each: +0 the name's hash, +0x10 the Texture). Texture +0x20 the card's side of it (exe+0x3b9b488), there +0xb0 the ID3D12Resource.
struct FpTexRef { uint64_t name = 0; ID3D12Resource* res = nullptr; };
static ID3D12Resource* FpTexOf(uint8_t* tex) {
    uint8_t *vt = nullptr, *r = nullptr; ID3D12Resource* res = nullptr;
    return tex && FpRead(&vt, tex, 8) && vt == g_base + 0x3bc7c50 && FpRead(&r, tex + 0x20, 8) && r && FpRead(&vt, r, 8) && vt == g_base + 0x3b9b488 && FpRead(&res, r + 0xb0, 8) ? res : nullptr;
}
static std::vector<FpTexRef> FpPlateTextures(uint8_t* mesh) {
    std::vector<FpTexRef> o; uint8_t *l = nullptr, *g = nullptr, *e = nullptr, *s = nullptr, *q = nullptr, *b = nullptr, *x = nullptr; int n = 0;
    if (!mesh || !FpRead(&l, mesh + 0xf0, 8) || !l || !FpRead(&g, l + 0x10, 8) || !g || !FpRead(&e, g + 0x20, 8) || !e || !FpRead(&s, e + 0x30, 8) || !s || !FpRead(&q, s + 8, 8) || !q || !FpRead(&n, q + 0x58, 4) || !FpRead(&b, q + 0x60, 8) || !b || n < 1 || n > 40) return o;
    for (int i = 0; i < n; ++i) { FpTexRef r; if (!FpRead(&r.name, b + i * 0x28, 8) || !FpRead(&x, b + i * 0x28 + 0x10, 8)) continue; r.res = FpTexOf(x); if (r.res) { o.push_back(r); continue; }
        uint8_t *vt = nullptr, *en = nullptr, *y = nullptr; int m = 0;  // a TextureSet (exe+0x3c082a8): +0x20 how many, +0x28 the list, 0x18 each with the Texture at +8
        if (!x || !FpRead(&vt, x, 8) || vt != g_base + 0x3c082a8 || !FpRead(&m, x + 0x20, 4) || m < 1 || m > 8 || !FpRead(&en, x + 0x28, 8) || !en) continue;
        for (int k = 0; k < m; ++k) if (FpRead(&y, en + k * 0x18 + 8, 8) && (r.res = FpTexOf(y)) != nullptr) { bool had = false; for (const auto& z : o) had = had || z.res == r.res; if (!had) o.push_back(r); } }
    return o;
}
// The reticle the game paints on every sight (512 x 512, BC1). The mod keeps a copy of its own: the game may drop its picture at any time.
static struct { ID3D12Resource *from = nullptr, *own = nullptr; bool have = false; } g_fpPic;  // under g_fpMshLock
static void FpMeshWork(ID3D12CommandQueue* q);
static void FpPicAsk(uint8_t* mesh) {
    AcquireSRWLockExclusive(&g_fpMshLock);
    if (!g_fpPic.have && !g_fpPic.from) for (const auto& r : FpPlateTextures(mesh)) {
        if (r.name != 0x19cc343136a37ce5ull) continue;
        const D3D12_RESOURCE_DESC d = r.res->GetDesc(); if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Format != DXGI_FORMAT_BC1_UNORM_SRGB || d.Width != 512 || d.Height != 512 || d.DepthOrArraySize != 1) continue;
        r.res->AddRef(); g_fpPic.from = r.res; g_fpMshBusy = true; break;
    }
    ReleaseSRWLockExclusive(&g_fpMshLock); g_afterExecute = FpMeshWork;
}
static void FpPicWork(ID3D12CommandQueue* q, ID3D12Device* d) {  // the card is done with the work before
    if (g_fpPic.own) { XrSetSightPicture(g_fpPic.own); g_fpPic.from->Release(); g_fpPic = {nullptr, nullptr, true}; Log("FPB sight: the gun's own reticle is here"); return; }
    D3D12_RESOURCE_DESC rd = g_fpPic.from->GetDesc(); rd.Alignment = 0; rd.Flags = D3D12_RESOURCE_FLAG_NONE; rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN; D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_fpPic.own))) || !FpMeshBegin(d)) {
        if (g_fpPic.own) g_fpPic.own->Release(); g_fpPic.from->Release(); g_fpPic = {nullptr, nullptr, true}; Log("FPB sight: no copy of the reticle, the red one stays"); return;
    }
    D3D12_RESOURCE_BARRIER b[2]{}; const auto read = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    for (auto& x : b) x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b[0].Transition.pResource = g_fpPic.from; b[0].Transition.StateBefore = read; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; g_fpMshList->ResourceBarrier(1, b);
    g_fpMshList->CopyResource(g_fpPic.own, g_fpPic.from); std::swap(b[0].Transition.StateBefore, b[0].Transition.StateAfter);
    b[1].Transition.pResource = g_fpPic.own; b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b[1].Transition.StateAfter = read; g_fpMshList->ResourceBarrier(2, b); FpMeshEnd(q);
}
// After the game gave the card its work. Buffers fall back to their common state by then, a copy may use them.
static void FpMeshWork(ID3D12CommandQueue* q) {
    if (!g_fpMshBusy.load(std::memory_order_relaxed) || !TryAcquireSRWLockExclusive(&g_fpMshLock)) return;
    ID3D12Device* d = nullptr;
    if (!g_fpMshFence || g_fpMshFence->GetCompletedValue() >= g_fpMshMark) {
        for (auto* b : g_fpMshDone) b->Release();
        g_fpMshDone.clear();
        if (g_fpPic.from && SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&d))) && d) { FpPicWork(q, d); d->Release(); d = nullptr; }
        else if (!g_fpMshJobs.empty() && SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&d))) && d) {
            FpMeshJob& j = g_fpMshJobs.front(); const FpMeshBuf &pts = j.s[0], &tri = j.s[3]; bool over = true;
            if (j.step == 1) { if (j.look) FpMeshLook(j); else if (j.open) FpMeshOpen(q, d, j); else FpMeshChange(q, d, j); }
            else if ((j.back = FpMeshBuffer(d, D3D12_HEAP_TYPE_READBACK, FpMeshBytes(pts) + FpMeshBytes(tri))) != nullptr && FpMeshBegin(d)) {
                g_fpMshList->CopyBufferRegion(j.back, 0, pts.res, pts.at, FpMeshBytes(pts)); g_fpMshList->CopyBufferRegion(j.back, FpMeshBytes(pts), tri.res, tri.at, FpMeshBytes(tri)); FpMeshEnd(q); j.step = 1; over = false;
            }
            if (over) { if (j.back) j.back->Release(); for (const auto& s : j.s) s.res->Release(); g_fpMshJobs.erase(g_fpMshJobs.begin()); }
            d->Release();
        }
    }
    if (g_fpMshJobs.empty() && g_fpMshDone.empty() && !g_fpPic.from) g_fpMshBusy = false;
    ReleaseSRWLockExclusive(&g_fpMshLock);
}
// A shotgun came into the hand: its mesh is looked at (the game may have loaded it anew since) and its drum put on the bone box.
static void FpMeshDrum(uint8_t* mr, int body, int box) {
    static const int on = IniInt(L"FirstPerson", L"DrumMesh", 1); if (!on || body < 0 || box < 0) return;
    uint8_t* list = nullptr; int n = 0; if (!FpRead(&n, mr + 0x60, 4) || n < 1 || n > 64 || !FpRead(&list, mr + 0x68, 8) || !list) return;
    float rest[16] = {};  // the box bone's, from a part that has it on its list
    for (int i = 0; i < n && rest[15] == 0; ++i) {
        uint8_t* part = nullptr; FpMeshJob j; FpMeshBones b; if (!FpRead(&part, list + i * 8, 8)) continue;
        part = reinterpret_cast<uint8_t*>(uintptr_t(part) & ~uintptr_t(3)); if (!part || !FpMeshRead(part, j) || !FpMeshBoneList(j.mesh, b)) continue;
        const int at = b.Find(uint32_t(box)); if (at >= 0 && !FpRead(rest, b.rest + at * 64, 64)) rest[15] = 0;
    }
    AcquireSRWLockExclusive(&g_fpMshLock);
    for (int i = 0; i < n && g_fpMshJobs.size() < 40; ++i) {
        uint8_t* part = nullptr; if (!FpRead(&part, list + i * 8, 8)) continue;
        part = reinterpret_cast<uint8_t*>(uintptr_t(part) & ~uintptr_t(3)); FpMeshJob j; j.part = i; j.body = uint32_t(body); j.box = uint32_t(box); memcpy(j.rest, rest, 64);
        if (!part || !FpMeshRead(part, j)) { static std::atomic<int> says{0}; if (says++ < 20) Log("FPB drum mesh: part %d cannot be read", i); continue; }
        bool there = false; for (const auto& k : g_fpMshJobs) there = there || k.mesh == j.mesh;
        if (there) continue;
        for (const auto& s : j.s) s.res->AddRef();
        g_fpMshJobs.push_back(j); g_fpMshBusy = true;
    }
    ReleaseSRWLockExclusive(&g_fpMshLock); g_afterExecute = FpMeshWork;
}
static void FpMeshSmall(uint8_t* mr) {
    uint8_t* list = nullptr; int n = 0; if (!FpRead(&n, mr + 0x60, 4) || n < 1 || n > 64 || !FpRead(&list, mr + 0x68, 8) || !list) return;
    static int says = 0; std::string l; char t[48];
    AcquireSRWLockExclusive(&g_fpMshLock);
    for (int i = 0; i < n && g_fpMshJobs.size() < 40; ++i) {
        uint8_t* part = nullptr; if (!FpRead(&part, list + i * 8, 8)) continue;
        part = reinterpret_cast<uint8_t*>(uintptr_t(part) & ~uintptr_t(3)); FpMeshJob j; j.part = i; j.look = true;
        if (!part || !FpMeshRead(part, j)) { sprintf_s(t, " %d:?", i); l += t; continue; }
        sprintf_s(t, " %d:%u/%u", i, j.s[0].count, j.s[3].count); l += t;
        if (j.s[0].count > 400) continue;
        for (const auto& s : j.s) s.res->AddRef();
        g_fpMshJobs.push_back(j); g_fpMshBusy = true;
    }
    ReleaseSRWLockExclusive(&g_fpMshLock); g_afterExecute = FpMeshWork;
    if (says++ < 60) Log("FPB gun model %p, weapon %02x, parts (points/corners)%s", mr, g_fpGunKind.load(), l.c_str());
}
// The gun's sight plate: 6 points, leaning a little (the grenade launcher's ladder has an upright one, that stays: its shots fly in an arc), 4 triangles, in the middle, no wider than 5 cm. Null: it has none (or it is not known yet).
static uint8_t* FpSightFind(uint8_t* mr, FpSight* o) {
    uint8_t* list = nullptr; int n = 0; if (!FpRead(&n, mr + 0x60, 4) || n < 1 || n > 64 || !FpRead(&list, mr + 0x68, 8) || !list) return nullptr;
    for (int i = 0; i < n; ++i) {
        uint8_t *part = nullptr, *lod = nullptr, *l = nullptr, *mesh = nullptr; if (!FpRead(&part, list + i * 8, 8)) continue;
        part = reinterpret_cast<uint8_t*>(uintptr_t(part) & ~uintptr_t(3)); if (!part || !FpRead(&lod, part + 0xe0, 8) || !lod || !FpRead(&l, lod + 0x90, 8) || !l || !FpRead(&mesh, l, 8) || !mesh) continue;
        bool ok = false; AcquireSRWLockShared(&g_fpSightLock);
        for (const auto& s : g_fpSights) if (s.mesh == mesh && s.n == 6 && s.corners == 12 && s.unrest[15] == 1.0f && std::fabs(s.lo[0] + s.hi[0]) < 0.006f && s.hi[0] - s.lo[0] > 0.012f && s.hi[0] - s.lo[0] < 0.05f && s.hi[2] - s.lo[2] > 0.008f && s.hi[1] - s.lo[1] > 0.002f) { *o = s; ok = true; }
        ReleaseSRWLockShared(&g_fpSightLock); if (ok) return part;
    }
    return nullptr;
}
static void FpSightWindow(uint8_t* mr, const FpSight& s) {
    uint8_t* list = nullptr; int n = 0; if (!FpRead(&n, mr + 0x60, 4) || n < 1 || n > 64 || !FpRead(&list, mr + 0x68, 8) || !list) return;
    AcquireSRWLockExclusive(&g_fpMshLock);
    for (int i = 0; i < n && g_fpMshJobs.size() < 40; ++i) {
        uint8_t* part = nullptr; if (!FpRead(&part, list + i * 8, 8)) continue;
        part = reinterpret_cast<uint8_t*>(uintptr_t(part) & ~uintptr_t(3)); FpMeshJob j; j.part = i; j.open = true; j.body = s.bone; memcpy(j.lo, s.lo, 12); memcpy(j.hi, s.hi, 12);
        if (!part || !FpMeshRead(part, j) || j.mesh == s.mesh) continue;
        for (const auto& b : j.s) b.res->AddRef();
        g_fpMshJobs.push_back(j); g_fpMshBusy = true;
    }
    ReleaseSRWLockExclusive(&g_fpMshLock); g_afterExecute = FpMeshWork;
}
