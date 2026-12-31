// FP70: sharp BTs. BTs are clouds of particles without motion vectors, so DLSS drags old specks into new ones and they smear. DLSS 2.3.7 has a
// mask for that ("DLSS.Input.Bias.Current.Color.Mask"), but even with the whole picture marked the smear stayed (seen 2026-12-30), so it is
// mended after DLSS: the BTs are drawn a second time into a depth buffer of their own; where one is now, the fresh picture is put in, and where
// one was in the last frames, DLSS's colours are held to what the fresh picture has right there.
namespace btm {
static const char kHlsl[] = R"(
Texture2D<float> bt : register(t0);
Texture2D<float> scene : register(t1);
Texture2D<float2> motion : register(t2);
Texture2D<float4> fresh : register(t3);
Texture2D<float4> dlss : register(t4);
Texture2D<float> keep : register(t5);       // tiles of 8: 1 a BT is here, less: one was
RWTexture2D<float> keepOut : register(u0);
RWTexture2D<float4> outp : register(u1);
cbuffer C : register(b0) { float2 size, osize, mv, jitter; float fade, all, now, pad; };
int2 InEye(int2 p, int eye) { int h = int(size.x) / 2; return clamp(p, int2(eye * h, 0), int2((eye + 1) * h - 1, int(size.y) - 1)); }
bool Here(int2 p) { float b = bt[p]; return b > 0 && b >= scene[p] * 0.995; }  // 1 near, 0 far
float Tile(int2 t, int eye) { int h = (int(size.x) / 2 + 7) / 8; return keep[int2(clamp(t.x, 0, h - 1) + eye * h, clamp(t.y, 0, (int(size.y) + 7) / 8 - 1))]; }
float Smooth(float2 at, int eye) { float2 f = at - 0.5; int2 i = int2(floor(f)); f -= i; return lerp(lerp(Tile(i, eye), Tile(i + int2(1, 0), eye), f.x), lerp(Tile(i + int2(0, 1), eye), Tile(i + 1, eye), f.x), f.y); }
[numthreads(8, 8, 1)] void Tiles(uint3 id : SV_DispatchThreadID) {
    int h = (int(size.x) / 2 + 7) / 8, eye = int(id.x) >= h ? 1 : 0;
    if (int(id.x) >= h * 2 || int(id.y) >= (int(size.y) + 7) / 8) return;
    int2 t = int2(int(id.x) - eye * h, id.y), p0 = int2(eye * int(size.x) / 2, 0) + t * 8;
    bool on = false;
    if (now > 0.5) [loop] for (int i = 0; i < 64; ++i) if (Here(InEye(p0 + int2(i & 7, i >> 3), eye))) { on = true; break; }
    float2 m = motion[InEye(p0 + 4, eye)] * mv;
    float was = Smooth(t + 0.5 + m / 8, eye) * fade;
    keepOut[id.xy] = on ? 1 : was < 0.05 ? 0 : was;
}
float3 Sharp(float2 p, int eye) {  // Catmull-Rom from the 4 x 4 around p, held to the nearest 2 x 2
    float2 f = p - 0.5; int2 i = int2(floor(f)); f -= i;
    float4 wx = float4(f.x * (-0.5 + f.x * (1 - 0.5 * f.x)), 1 + f.x * f.x * (-2.5 + 1.5 * f.x), f.x * (0.5 + f.x * (2 - 1.5 * f.x)), f.x * f.x * (-0.5 + 0.5 * f.x));
    float4 wy = float4(f.y * (-0.5 + f.y * (1 - 0.5 * f.y)), 1 + f.y * f.y * (-2.5 + 1.5 * f.y), f.y * (0.5 + f.y * (2 - 1.5 * f.y)), f.y * f.y * (-0.5 + 0.5 * f.y));
    float3 s = 0, lo = 9, hi = -9;
    [unroll] for (int y = 0; y < 4; ++y) [unroll] for (int x = 0; x < 4; ++x) {
        float3 c = fresh[InEye(i + int2(x - 1, y - 1), eye)].rgb; s += c * wx[x] * wy[y];
        if (x > 0 && x < 3 && y > 0 && y < 3) { lo = min(lo, c); hi = max(hi, c); }
    }
    return clamp(s, lo, hi);
}
[numthreads(8, 8, 1)] void Mend(uint3 id : SV_DispatchThreadID) {
    if (any(float2(id.xy) >= osize)) return;
    int eye = float(id.x) >= osize.x * 0.5 ? 1 : 0;
    float2 p = (id.xy + 0.5) / osize * size, inEye = p - float2(eye * size.x * 0.5, 0);
    float w = 0;
    [unroll] for (int k = 0; k < 5; ++k) w = max(w, Smooth(inEye / 8 + float2(k == 1 ? 0.75 : k == 2 ? -0.75 : 0, k == 3 ? 0.75 : k == 4 ? -0.75 : 0), eye));
    w = max(saturate(w * 3), all);
    if (w <= 0) return;
    float2 q = p + jitter; int2 c = int2(floor(q));
    float4 was = dlss[id.xy]; bool on = all > 0.5; float3 lo = 9, hi = -9;
    [unroll] for (int y = -1; y <= 1; ++y) [unroll] for (int x = -1; x <= 1; ++x) {
        int2 a = InEye(c + int2(x, y), eye); float3 f = fresh[a].rgb; lo = min(lo, f); hi = max(hi, f);
        on = on || (now > 0.5 && Here(a));
    }
    float3 to = clamp(was.rgb, lo, hi);
    if (on) to = lerp(to, Sharp(q, eye), 0.65);  // a third of DLSS's own, held to what is there now: takes the stair steps off the specks
    outp[id.xy] = float4(lerp(was.rgb, to, w), was.a);
}
)";
struct Consts { float size[2], osize[2], mv[2], jitter[2], fade, all, now, pad; };
static ID3D12Resource* g_z = nullptr, *g_keep[2] = {}, *g_copy = nullptr; static ID3D12DescriptorHeap* g_dsv = nullptr, *g_heap = nullptr;
static ID3D12RootSignature* g_root = nullptr; static ID3D12PipelineState* g_pso[2] = {};
static int g_w = 0, g_h = 0, g_ow = 0, g_oh = 0, g_flip = 0; static UINT g_inc = 0, g_set = 0; static std::atomic<bool> g_ok{false}; static bool g_bad = false;
static const UINT kSets = 16, kPer = 8;
static bool Setup(ID3D12Resource* depth, ID3D12Resource* out) {
    if (g_bad || !depth || !out || !g_dev) return false;
    const D3D12_RESOURCE_DESC d = depth->GetDesc(), o = out->GetDesc();
    if (g_ok && int(d.Width) == g_w && int(d.Height) == g_h && int(o.Width) == g_ow && int(o.Height) == g_oh) return true;
    g_ok = false;
    if (d.Format != DXGI_FORMAT_R32G8X24_TYPELESS && d.Format != DXGI_FORMAT_D32_FLOAT_S8X24_UINT) { g_bad = true; Log("BTMASK the game's depth has format %d: off", int(d.Format)); return false; }
    if (!g_root) {
        const CompileFn compile = Compiler(); const HMODULE d12 = GetModuleHandleW(L"d3d12.dll");
        const auto serialize = d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d12, "D3D12SerializeRootSignature")) : nullptr;
        g_bad = true;
        if (!compile || !serialize) return false;
        D3D12_DESCRIPTOR_RANGE r[2]{};
        r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = 6;
        r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = 2; r[1].OffsetInDescriptorsFromTableStart = 6;
        D3D12_ROOT_PARAMETER p[2]{};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants.Num32BitValues = sizeof(Consts) / 4;
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable.NumDescriptorRanges = 2; p[1].DescriptorTable.pDescriptorRanges = r;
        D3D12_ROOT_SIGNATURE_DESC rs{}; rs.NumParameters = 2; rs.pParameters = p;
        ID3DBlob* blob = nullptr, *err = nullptr;
        if (FAILED(serialize(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) || FAILED(g_dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_root)))) { Log("BTMASK root signature failed"); return false; }
        const char* const entry[2] = {"Tiles", "Mend"};
        for (int i = 0; i < 2; ++i) {
            ID3DBlob* cs = nullptr, *e = nullptr;
            if (FAILED(compile(kHlsl, sizeof(kHlsl) - 1, "btmask", nullptr, nullptr, entry[i], "cs_5_0", 0, 0, &cs, &e))) { Log("BTMASK shader %s: %s", entry[i], e ? static_cast<const char*>(e->GetBufferPointer()) : ""); return false; }
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_root; pd.CS.pShaderBytecode = cs->GetBufferPointer(); pd.CS.BytecodeLength = cs->GetBufferSize();
            if (FAILED(g_dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(&g_pso[i])))) { Log("BTMASK pipeline failed"); return false; }
        }
        D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 1;
        if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_dsv)))) return false;
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = kSets * kPer; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_heap)))) return false;
        g_inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        g_bad = false;
    }
    // a change of resolution: the old ones may still be in use on the GPU and are left alone (only when the player changes it)
    g_w = int(d.Width); g_h = int(d.Height); g_ow = int(o.Width); g_oh = int(o.Height);
    const D3D12_RESOURCE_STATES srv = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    g_z = MakeTex(g_w, g_h, DXGI_FORMAT_R32G8X24_TYPELESS, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    for (auto& k : g_keep) k = MakeTex((g_w / 2 + 7) / 8 * 2, (g_h + 7) / 8, DXGI_FORMAT_R8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, srv);
    g_copy = MakeTex(g_ow, g_oh, o.Format, D3D12_RESOURCE_FLAG_NONE, srv);
    if (!g_z || !g_keep[0] || !g_keep[1] || !g_copy) { g_bad = true; Log("BTMASK textures failed"); return false; }
    D3D12_DEPTH_STENCIL_VIEW_DESC dv{}; dv.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    g_dev->CreateDepthStencilView(g_z, &dv, g_dsv->GetCPUDescriptorHandleForHeapStart());
    g_ok = true; Log("BTMASK ready, %dx%d to %dx%d, output format %d", g_w, g_h, g_ow, g_oh, int(o.Format));
    return true;
}
// Right after DLSS, on its list. The inputs are readable by compute shaders then and the output is an unordered access view, as DLSS asks for.
static bool Mend(ID3D12GraphicsCommandList* l, const XrBtMend& in) {
    if (!in.color || !in.motion || !Setup(in.depth, in.out)) return false;
    const DXGI_FORMAT cf = in.color->GetDesc().Format, of = in.out->GetDesc().Format, mf = in.motion->GetDesc().Format;
    const D3D12_RESOURCE_STATES srv = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, uav = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    Consts c{{float(g_w), float(g_h)}, {float(g_ow), float(g_oh)}, {in.mv[0], in.mv[1]}, {in.jitter[0], in.jitter[1]}, in.first ? 0.0f : 0.90f, in.all ? 1.0f : 0.0f, in.now ? 1.0f : 0.0f, 0};
    ID3D12Resource* const was = g_keep[g_flip], *const is = g_keep[g_flip ^= 1];
    Barrier(l, in.out, uav, D3D12_RESOURCE_STATE_COPY_SOURCE); Barrier(l, g_copy, srv, D3D12_RESOURCE_STATE_COPY_DEST);
    l->CopyResource(g_copy, in.out);
    Barrier(l, in.out, D3D12_RESOURCE_STATE_COPY_SOURCE, uav); Barrier(l, g_copy, D3D12_RESOURCE_STATE_COPY_DEST, srv);
    Barrier(l, g_z, D3D12_RESOURCE_STATE_DEPTH_WRITE, srv); Barrier(l, is, srv, uav);
    l->SetDescriptorHeaps(1, &g_heap); l->SetComputeRootSignature(g_root); l->SetComputeRoot32BitConstants(0, sizeof(Consts) / 4, &c, 0);
    for (int pass = 0; pass < 2; ++pass) {
        const UINT base = (g_set++ % kSets) * kPer;
        auto cpu = [&](UINT i) { D3D12_CPU_DESCRIPTOR_HANDLE h = g_heap->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(base + i) * g_inc; return h; };
        auto see = [&](UINT i, ID3D12Resource* r, DXGI_FORMAT f) { D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1; sv.Format = f; g_dev->CreateShaderResourceView(r, &sv, cpu(i)); };
        auto put = [&](UINT i, ID3D12Resource* r, DXGI_FORMAT f) { D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Format = f; g_dev->CreateUnorderedAccessView(r, nullptr, &uv, cpu(i)); };
        see(0, g_z, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS); see(1, in.depth, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS); see(2, in.motion, mf); see(3, in.color, cf); see(4, g_copy, of);
        see(5, pass ? is : was, DXGI_FORMAT_R8_UNORM); put(6, pass ? nullptr : is, DXGI_FORMAT_R8_UNORM); put(7, pass ? in.out : nullptr, of);
        if (pass) Barrier(l, is, uav, srv);
        l->SetPipelineState(g_pso[pass]);
        D3D12_GPU_DESCRIPTOR_HANDLE g = g_heap->GetGPUDescriptorHandleForHeapStart(); g.ptr += UINT64(base) * g_inc;
        l->SetComputeRootDescriptorTable(1, g);
        if (pass) l->Dispatch((UINT(g_ow) + 7) / 8, (UINT(g_oh) + 7) / 8, 1);
        else l->Dispatch(((UINT(g_w) / 2 + 7) / 8 * 2 + 7) / 8, ((UINT(g_h) + 7) / 8 + 7) / 8, 1);
    }
    Barrier(l, g_z, srv, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    l->ClearDepthStencilView(g_dsv->GetCPUDescriptorHandleForHeapStart(), D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 0.0f, 0, 0, nullptr);  // for the next frame
    static bool told = false; if (!told) { told = true; Log("BTMASK DLSS list type %d (0 = direct)", int(l->GetType())); }
    D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; b.UAV.pResource = in.out; l->ResourceBarrier(1, &b);
    return true;
}
}  // namespace btm
bool XrBtMaskReady(ID3D12Resource* depth, ID3D12Resource* out) { return btm::Setup(depth, out); }
bool XrBtMaskDsv(D3D12_CPU_DESCRIPTOR_HANDLE* h) { if (!btm::g_ok) return false; *h = btm::g_dsv->GetCPUDescriptorHandleForHeapStart(); return true; }
bool XrBtMendRun(ID3D12GraphicsCommandList* l, const XrBtMend& in) { return btm::Mend(l, in); }
