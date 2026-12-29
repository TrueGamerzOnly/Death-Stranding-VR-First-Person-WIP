// The route line's drawing pass on the real graphics card, without the game: made-up depth with a wall in front of the left half.
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <vector>
#include "../src/xr.h"
static ID3D12Device* g_dev; static UINT g_inc; static const int kSlots = 4;
static void Log(const char* f, ...) { va_list a; va_start(a, f); printf("   log: "); vprintf(f, a); printf("\n"); va_end(a); }
static uint64_t NowUs() { return GetTickCount64() * 1000 + 100000000; }
using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
static CompileFn Compiler() { return (CompileFn)GetProcAddress(LoadLibraryW(L"d3dcompiler_47.dll"), "D3DCompile"); }
static void Barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    if (a == b) return;
    D3D12_RESOURCE_BARRIER x{}; x.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b}; l->ResourceBarrier(1, &x);
}
#include "../src/fp_lines_xr.inc"
static int g_bad = 0;
static void Check(bool ok, const char* what, float v = 0) { printf("%s  %s (%.3f)\n", ok ? "ok  " : "FAIL", what, v); if (!ok) ++g_bad; }
static ID3D12Resource* Tex(int w, int h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st, const D3D12_CLEAR_VALUE* cv = nullptr) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = fl;
    ID3D12Resource* r = nullptr; g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, cv, IID_PPV_ARGS(&r)); return r;
}
int main() {
    ID3D12Debug* dbg = nullptr; const bool layer = SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg))); if (layer) dbg->EnableDebugLayer();
    if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g_dev)))) { printf("no device\n"); return 1; }
    printf("checking layer %s\n", layer ? "on" : "not installed");
    g_inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    ID3D12CommandQueue* q; D3D12_COMMAND_QUEUE_DESC qd{}; g_dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
    ID3D12CommandAllocator* al; ID3D12GraphicsCommandList* l; g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al)); g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, nullptr, IID_PPV_ARGS(&l));
    const int W = 512, H = 512, DW = 340, DH = 170;  // depth for two eyes, smaller than the picture
    ID3D12Resource* eye[2]; for (auto& e : eye) e = Tex(W, H, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ID3D12Resource* src = Tex(DW, DH, DXGI_FORMAT_R32G8X24_TYPELESS, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ID3D12Resource* cpy = Tex(DW, DH, DXGI_FORMAT_R32G8X24_TYPELESS, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    ID3D12DescriptorHeap *rh, *dh; D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rh)); hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 1; g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&dh));
    const float black[4] = {0, 0, 0, 1};
    for (int e = 0; e < 2; ++e) { auto h = rh->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(e) * g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); g_dev->CreateRenderTargetView(eye[e], nullptr, h); l->ClearRenderTargetView(h, black, 0, nullptr); Barrier(l, eye[e], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); }
    D3D12_DEPTH_STENCIL_VIEW_DESC dv{}; dv.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; const auto dc = dh->GetCPUDescriptorHandleForHeapStart(); g_dev->CreateDepthStencilView(src, &dv, dc);
    const float N = 0.1f, Fa = 5000; const auto depthOf = [&](float z) { return N * (Fa - z) / (z * (Fa - N)); };
    l->ClearDepthStencilView(dc, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 0, 0, 0, nullptr);  // sky
    const D3D12_RECT wall[2] = {{0, 0, DW / 4, DH}, {DW / 2, 0, DW / 2 + DW / 4, DH}};  // 3 m away, left half of each eye
    l->ClearDepthStencilView(dc, D3D12_CLEAR_FLAG_DEPTH, depthOf(3), 0, 2, wall);
    const D3D12_RECT man[2] = {{0, 0, DW / 8, DH}, {DW / 2, 0, DW / 2 + DW / 8, DH}};  // the left half of the wall is a target
    l->ClearDepthStencilView(dc, D3D12_CLEAR_FLAG_STENCIL, 0, 7, 2, man);
    Barrier(l, src, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_SOURCE); Barrier(l, cpy, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    l->CopyResource(cpy, src); Barrier(l, cpy, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    XrSetLineDepth(cpy);
    XrLines m; m.n = 2; m.half = 0.1f; m.alpha = 1; m.useDepth = true;
    for (int e = 0; e < 2; ++e) { auto& c = m.cam[e]; c.pos[0] = -1000 + e * 0.064; c.R[0] = c.F[1] = c.U[2] = 1; const float v[6] = {N, Fa, N, -N, -N, N}; memcpy(c.e, v, 24); }
    m.it[0] = {{-3, 5, 0}, {3, 5, 0}, {1, 0.5f, 0}};      // 5 m away, behind the wall on the left
    m.it[1] = {{-3, 2, -1.2f}, {3, 2, -1.2f}, {0, 0, 1}};  // 2 m away, in front of it
    m.gun.on = true; { auto& g = m.gun; const float fr[3] = {0, 0, -0.5f}, a[3] = {-4, 5, -0.5f}, b[3] = {4, 5, -0.5f}, on[4] = {0, 1, 0, 1}, no[4] = {0, 1, 1, 1}; memcpy(g.from, fr, 12); memcpy(g.a, a, 12); memcpy(g.b, b, 12); memcpy(g.onCol, on, 16); memcpy(g.offCol, no, 16); g.half = 0.05f; g.stencil = 7; }
    {   // on the wall: a circle facing the eye with a dot in it; one lying flat must not be painted on it. In the open: a beam.
        auto& r = m.ring[0]; r = {}; r.c[0] = -1.5f; r.c[1] = 3; r.c[2] = 1.2f; r.up[1] = -1; r.r = 0.5f; r.height = 1.5f; r.edge[0] = 1; r.edge[3] = 1; r.fill[2] = 1; r.fill[3] = 0.5f;
        auto& d = m.ring[1]; d = {}; d.c[0] = -1.5f; d.c[1] = 3; d.c[2] = 1.2f; d.up[1] = -1; d.r = 0.05f; d.height = 0.15f; d.edge[1] = 1; d.edge[3] = 1; d.dot = true;
        auto& f = m.ring[2]; f = r; f.c[2] = 2.4f; f.up[1] = 0; f.up[2] = 1;
        m.nRing = 3;
        auto& b = m.beam[0]; b = {{1, 4, 2}, {3, 4, 2}, 0.05f, {1, 0, 1, 1}}; m.beam[1] = {{-2, 3.1f, -2.6f}, {-1, 3.1f, -2.6f}, 0.03f, {1, 0, 1, 1}}; m.beam[2] = {{-2, 2.95f, -2.2f}, {-1, 2.95f, -2.2f}, 0.03f, {1, 0, 1, 1}}; m.nBeam = 3;
    }
    lnx::Run(l, 1, eye, W, H, m);
    ID3D12Resource* rb[2]; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT64 tot; const auto ed = eye[0]->GetDesc(); g_dev->GetCopyableFootprints(&ed, 0, 1, 0, &fp, nullptr, nullptr, &tot);
    for (int e = 0; e < 2; ++e) {
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK; D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = tot; bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&rb[e]));
        D3D12_TEXTURE_COPY_LOCATION a{}, b{}; a.pResource = rb[e]; a.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; a.PlacedFootprint = fp; b.pResource = eye[e]; l->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr);
    }
    Check(SUCCEEDED(l->Close()), "commands accepted");
    ID3D12CommandList* ls[] = {l}; q->ExecuteCommandLists(1, ls); ID3D12Fence* f; g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f)); q->Signal(f, 1); HANDLE ev = CreateEventW(nullptr, 0, 0, nullptr); f->SetEventOnCompletion(1, ev); WaitForSingleObject(ev, 10000);
    Check(SUCCEEDED(g_dev->GetDeviceRemovedReason()), "graphics card fine");
    for (int e = 0; e < 2; ++e) {
        uint8_t* p = nullptr; rb[e]->Map(0, nullptr, (void**)&p); const auto at = [&](int x, int y, int c) { return float(p[y * fp.Footprint.RowPitch + x * 4 + c]); };
        printf("%s eye\n", e ? "right" : "left");
        Check(at(380, 256, 0) > 240 && std::fabs(at(380, 256, 1) - 128) < 6, "far line drawn, right colour", at(380, 256, 0));
        Check(at(150, 256, 0) < 5, "far line hidden behind the wall", at(150, 256, 0));
        Check(at(150, 410, 2) > 240 && at(380, 410, 2) > 240, "near line in front of the wall", at(150, 410, 2));
        Check(at(256, 100, 0) + at(256, 100, 2) < 5, "nothing elsewhere", at(256, 100, 0));
        Check(at(100, 298, 1) > 240 && at(100, 298, 2) < 5, "gun line on the target, its colour", at(100, 298, 1));
        Check(at(200, 298, 1) > 240 && at(200, 298, 2) > 240, "gun line beside the target, other colour", at(200, 298, 2));
        Check(at(400, 298, 1) < 5, "no gun line on the sky", at(400, 298, 1));
        { int g = 0, sum = 0; for (int y = 270; y < 330; ++y) if (at(200, y, 1) > 128) { ++g; sum += y; } Check(g >= 8 && g <= 9 && std::fabs(sum / float(g) - 298.2f) < 1, "gun line at the right height", g ? sum / float(g) : 0); }
        { int g = 0, sum = 0; for (int x = 140; x < 200; ++x) if (at(x, 153, 0) > 128) { ++g; sum += x; } const float want = 170.2f - e * 5.46f; Check(g >= 5 && g <= 8 && std::fabs(sum / float(g) - want) < 1, "circle's edge in the right place", g ? sum / float(g) - want : -1); }
        Check(at(128 - e * 5, 153, 1) > 240 && at(128 - e * 5, 153, 0) < 5, "laser dot in its middle", at(128 - e * 5, 153, 1));
        Check(at(158 - e * 5, 153, 2) > 20 && at(158 - e * 5, 153, 0) < 5, "circle's soft inside", at(158 - e * 5, 153, 2));
        Check(at(190, 153, 0) + at(190, 153, 2) < 5, "nothing outside the circle", at(190, 153, 0));
        { int g = 0; for (int y = 0; y < 105; ++y) for (int x = 20; x < 240; ++x) if (at(x, y, 0) > 5) ++g; Check(!g, "a flat circle is not painted on a wall", float(g)); }
        Check(at(380, 128, 0) > 240 && at(380, 128, 2) > 240 && at(380, 128, 1) < 5 && at(380, 140, 0) < 5, "laser beam", at(380, 128, 0));
        Check(at(130, 471, 0) < 5, "laser 10 cm behind something: hidden", at(130, 471, 0));
        Check(at(130, 447, 0) > 240, "laser 5 cm in front of it: shown", at(130, 447, 0));
        int x0 = 0, n = 0; for (int y = 200; y < 312; ++y) if (at(380, y, 0) > 128) { ++n; x0 += y; }
        Check(n >= 9 && n <= 11, "as thick as it should be, pixels", float(n)); Check(n && std::fabs(x0 / float(n) - 255.5f) < 1, "at the right height", n ? x0 / float(n) : 0);
    }
    ID3D12InfoQueue* iq = nullptr; if (layer && SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&iq)))) { int bad = 0; for (UINT64 i = 0; i < iq->GetNumStoredMessages(); ++i) { SIZE_T n = 0; iq->GetMessage(i, nullptr, &n); std::vector<char> b(n); auto* mm = (D3D12_MESSAGE*)b.data(); iq->GetMessage(i, mm, &n); if (mm->Severity <= D3D12_MESSAGE_SEVERITY_ERROR) { ++bad; printf("   layer: %s\n", mm->pDescription); } } Check(!bad, "no complaints from the checking layer", float(bad)); }
    printf("%d failed\n", g_bad); return g_bad;
}