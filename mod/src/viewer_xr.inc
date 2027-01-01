// Death Stranding VR, first person build. Copyright (c) 2026 TrueGamerzOnly. MIT licence.
// FP89: the game's window shows one picture (one eye with the HUD as the headset has it) instead of both eyes side by side.
// Drawn into the window's back buffer right before the game shows it; the headset's pictures are only read. Included by xr.cpp.
#include "viewer.h"

static std::atomic<int> g_viewMode{0};       // 0 both eyes side by side (the game's own picture), 1 left eye, 2 right eye
static std::atomic<int> g_viewWide{95};      // degrees
static std::atomic<bool> g_viewSteady{true};
static std::atomic<bool> g_viewPanels{false};  // g_picOut holds the HUD and menus of the newest headset frame
static std::atomic<uint64_t> c_viewDrawn{0};
void XrSetViewer(int mode, int degrees, bool steady) { g_viewMode = mode; g_viewWide = degrees; g_viewSteady = steady; }
uint64_t XrViewerDrawn() { return c_viewDrawn.load(); }
static bool PanelsWanted() { return !g_picFailed && (XrPictureSteady() || g_viewMode.load()); }

static const char kViewHlsl[] = R"(
cbuffer C : register(b0) { float4 view; float4 rowA[3], edgeA, rowB[3], edgeB; };  // view: half width, half height, panels, linear out
Texture2D eyeA : register(t0);
Texture2D eyeB : register(t1);
Texture2D hudA : register(t2);
Texture2D hudB : register(t3);
SamplerState lin : register(s0);
void Vs(uint i : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0) {
    uv = float2((i << 1) & 2, i & 2);
    pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
float2 Find(float3 d, float4 r[3], float4 e) {  // e: left, right, up, down
    float3 o = float3(dot(r[0].xyz, d), dot(r[1].xyz, d), dot(r[2].xyz, d));
    float2 t = o.xy / max(-o.z, 0.01);
    return float2((t.x - e.x) / (e.y - e.x), (e.z - t.y) / (e.z - e.w));
}
float3 Look(Texture2D eye, Texture2D hud, float2 uv) {
    float3 c = eye.SampleLevel(lin, uv, 0).rgb;
    if (view.z > 0) { float4 h = hud.SampleLevel(lin, uv, 0); c = saturate(h.rgb + c * (1 - saturate(h.a))); }
    return c;
}
float4 Ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    float3 d = float3((uv.x * 2 - 1) * view.x, (1 - uv.y * 2) * view.y, -1);
    float2 a = Find(d, rowA, edgeA);
    float3 c = Look(eyeA, hudA, a);
    float in_ = min(a.x, 1 - a.x);
    if (in_ < 0.02) {  // beside the shown eye's picture: the other eye's, where it has one
        float2 b = Find(d, rowB, edgeB);
        if (min(b.x, 1 - b.x) > in_) c = lerp(Look(eyeB, hudB, b), c, saturate(in_ / 0.02));
    }
    if (view.w > 0) c = c <= 0.04045 ? c / 12.92 : pow(abs(c + 0.055) / 1.055, 2.4);
    return float4(c, 1);
}
)";

namespace vwx {
struct Cb { float view[4], rowA[3][4], edgeA[4], rowB[3][4], edgeB[4]; };  // 36 numbers
static const int kRing = 6;
static ID3D12RootSignature* root;
static ID3D12PipelineState* pso;
static DXGI_FORMAT psoFormat;
static ID3D12DescriptorHeap* srvs, *rtvs;
static ID3D12CommandAllocator* alloc[kRing];
static ID3D12GraphicsCommandList* list[kRing];
static uint64_t done[kRing];
static int at;
static bool failed;
static HANDLE ev;
static viewer::Steady steady;
static uint64_t lastUs;

static bool Fail(const char* what, ID3DBlob* e = nullptr) {
    failed = true;
    Log("VIEWER off, the window keeps both eyes: %s %s", what, e ? static_cast<const char*>(e->GetBufferPointer()) : "");
    return false;
}

static bool Setup(DXGI_FORMAT format) {
    if (pso && psoFormat == format) return true;
    const CompileFn compile = Compiler();
    const HMODULE d12 = GetModuleHandleW(L"d3d12.dll");
    const auto serialize = d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!compile || !serialize) return Fail("no shader compiler");
    if (!root) {
        D3D12_DESCRIPTOR_RANGE srv{};
        srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srv.NumDescriptors = 4;
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = sizeof(Cb) / 4;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable.NumDescriptorRanges = 1;
        params[1].DescriptorTable.pDescriptorRanges = &srv;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        D3D12_ROOT_SIGNATURE_DESC rs{};
        rs.NumParameters = 2;
        rs.pParameters = params;
        rs.NumStaticSamplers = 1;
        rs.pStaticSamplers = &sampler;
        ID3DBlob* blob = nullptr, *err = nullptr;
        if (FAILED(serialize(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) || FAILED(g_dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)))) {
            root = nullptr;
            return Fail("root signature", err);
        }
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = kRing * 4;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&srvs)))) return Fail("descriptors");
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = kRing;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtvs)))) return Fail("target descriptors");
        for (int i = 0; i < kRing; ++i) {
            if (FAILED(g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc[i]))) ||
                FAILED(g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc[i], nullptr, IID_PPV_ARGS(&list[i])))) return Fail("command list");
            list[i]->Close();
        }
        ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }
    ID3DBlob* vs = nullptr, *ps = nullptr, *e = nullptr;
    if (FAILED(compile(kViewHlsl, sizeof(kViewHlsl) - 1, "viewer", nullptr, nullptr, "Vs", "vs_5_0", 0, 0, &vs, &e))) return Fail("vertex shader:", e);
    if (FAILED(compile(kViewHlsl, sizeof(kViewHlsl) - 1, "viewer", nullptr, nullptr, "Ps", "ps_5_0", 0, 0, &ps, &e))) return Fail("pixel shader:", e);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
    pd.pRootSignature = root;
    pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.SampleMask = 0xffffffffu;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = format;
    pd.SampleDesc.Count = 1;
    ID3D12PipelineState* made = nullptr;
    const HRESULT hr = g_dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&made));
    vs->Release();
    ps->Release();
    if (FAILED(hr)) return Fail("pipeline");
    pso = made;  // an older one (another back buffer format) is left alone: frames on the GPU may still use it
    psoFormat = format;
    Log("VIEWER ready: window picture format %d", static_cast<int>(format));
    return true;
}
}  // namespace vwx

// Present thread, before the game shows its back buffer. aspect: the window's width / height.
bool XrDrawViewer(ID3D12Resource* back, float aspect) {
    const int mode = g_viewMode.load();
    if (!mode || vwx::failed || !back || !g_running.load()) return false;
    const int pick = g_newest.load();  // never written again while it is the newest, and only this thread makes a newer one
    if (pick < 0 || g_slots[pick].screen || !g_slots[pick].eye[0]) return false;
    Slot& s = g_slots[pick];
    const D3D12_RESOURCE_DESC bd = back->GetDesc();
    if (bd.SampleDesc.Count != 1 || !vwx::Setup(bd.Format)) return false;
    const int main = mode == 1 ? 0 : 1, other = 1 - main;
    viewer::Eye eye[2];
    {
        std::lock_guard<std::mutex> lk(g_poseLock);
        for (int e = 0; e < 2; ++e) {
            const uint64_t serial = s.serialEye[e] ? s.serialEye[e] : s.serial;
            const PoseRec& p = g_poses[serial % kPoses];
            static viewer::Eye last[2] = {{{0, 0, 0, 1}, -1, 1, 1, -1}, {{0, 0, 0, 1}, -1, 1, 1, -1}};
            if (p.serial == serial) {
                const XrQuaternionf& q = p.views[e].pose.orientation;
                const XrFovf& f = p.views[e].fov;
                last[e] = {{q.x, q.y, q.z, q.w}, tanf(f.angleLeft), tanf(f.angleRight), tanf(f.angleUp), tanf(f.angleDown)};
            }
            eye[e] = last[e];
        }
    }
    const uint64_t now = NowUs();
    const float dt = vwx::lastUs ? static_cast<float>((now - vwx::lastUs) / 1e6) : 0.0f;
    vwx::lastUs = now;
    const viewer::Frame f = viewer::Place(eye[main], eye[other], static_cast<float>(g_viewWide.load()), std::clamp(aspect, 0.5f, 4.0f), g_viewSteady.load(), dt, vwx::steady);
    const int i = vwx::at;
    if (g_gameFence->GetCompletedValue() < vwx::done[i]) {
        g_gameFence->SetEventOnCompletion(vwx::done[i], vwx::ev);
        WaitForSingleObject(vwx::ev, 50);
        if (g_gameFence->GetCompletedValue() < vwx::done[i]) return false;
    }
    vwx::at = (i + 1) % vwx::kRing;
    const bool panels = g_viewPanels.load() && g_picOut[0] && g_picOut[1];
    ID3D12Resource* const tex[4] = {s.eye[main], s.eye[other], panels ? g_picOut[main] : nullptr, panels ? g_picOut[other] : nullptr};
    D3D12_CPU_DESCRIPTOR_HANDLE h = vwx::srvs->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(i) * 4 * g_inc;
    for (ID3D12Resource* t : tex) {
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sv.Texture2D.MipLevels = 1;
        g_dev->CreateShaderResourceView(t, &sv, h);
        h.ptr += g_inc;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE rt = vwx::rtvs->GetCPUDescriptorHandleForHeapStart();
    rt.ptr += static_cast<SIZE_T>(i) * g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    g_dev->CreateRenderTargetView(back, nullptr, rt);
    vwx::Cb cb{};
    cb.view[0] = f.halfW;
    cb.view[1] = f.halfH;
    cb.view[2] = panels ? 1.0f : 0.0f;
    cb.view[3] = bd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || bd.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? 1.0f : 0.0f;
    viewer::Rows(f, eye[main].q, cb.rowA);
    viewer::Rows(f, eye[other].q, cb.rowB);
    const viewer::Eye &a = eye[main], &b = eye[other];
    const float ea[4] = {a.l, a.r, a.u, a.d}, eb[4] = {b.l, b.r, b.u, b.d};
    memcpy(cb.edgeA, ea, sizeof(ea));
    memcpy(cb.edgeB, eb, sizeof(eb));
    vwx::alloc[i]->Reset();
    ID3D12GraphicsCommandList* l = vwx::list[i];
    l->Reset(vwx::alloc[i], vwx::pso);
    const auto read = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    for (int e = 0; e < 2; ++e) {
        Barrier(l, s.eye[e], D3D12_RESOURCE_STATE_COPY_SOURCE, read);
        if (panels) Barrier(l, g_picOut[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, read);
    }
    Barrier(l, back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    l->SetDescriptorHeaps(1, &vwx::srvs);
    l->SetGraphicsRootSignature(vwx::root);
    l->SetGraphicsRoot32BitConstants(0, sizeof(cb) / 4, &cb, 0);
    D3D12_GPU_DESCRIPTOR_HANDLE g = vwx::srvs->GetGPUDescriptorHandleForHeapStart();
    g.ptr += static_cast<UINT64>(i) * 4 * g_inc;
    l->SetGraphicsRootDescriptorTable(1, g);
    l->OMSetRenderTargets(1, &rt, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0, 0, static_cast<float>(bd.Width), static_cast<float>(bd.Height), 0, 1};
    const D3D12_RECT sc{0, 0, static_cast<LONG>(bd.Width), static_cast<LONG>(bd.Height)};
    l->RSSetViewports(1, &vp);
    l->RSSetScissorRects(1, &sc);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    l->DrawInstanced(3, 1, 0, 0);
    Barrier(l, back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    for (int e = 0; e < 2; ++e) {
        Barrier(l, s.eye[e], read, D3D12_RESOURCE_STATE_COPY_SOURCE);
        if (panels) Barrier(l, g_picOut[e], read, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
    if (FAILED(l->Close())) return vwx::Fail("recording");
    ID3D12CommandList* lists[] = {l};
    g_queue->ExecuteCommandLists(1, lists);
    vwx::done[i] = ++g_gameFenceValue;
    g_queue->Signal(g_gameFence, vwx::done[i]);
    s.gameDone = vwx::done[i];
    if (++c_viewDrawn == 1) Log("VIEWER first picture: %s eye, %.0f degrees wide, window shape %.3f, back buffer %llux%u, panels %d", main ? "right" : "left", 2 * std::atan(f.halfW) * 57.29578f, aspect, bd.Width, bd.Height, panels ? 1 : 0);
    return true;
}
