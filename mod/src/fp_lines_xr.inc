// The route line drawn by the mod (FP18), included by xr.cpp: every dash straight into the finished eye pictures, each eye with its own
// camera, hidden where the game's own depth says something is in front of it.
#include "fp_lines.h"
namespace lnx {
static const char kHlsl[] = R"(
cbuffer C : register(b0) { float4 p0, p1, col; uint4 box; float4 dp; float4 sz; float4 nr; };
Texture2D<float> depth : register(t0);
RWTexture2D<float4> dst : register(u0);
float ViewZ(float d) { return dp.x * dp.y / (max(d, 0.0) * (dp.y - dp.x) + dp.x); }
[numthreads(8, 8, 1)]
void Main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= box.z || id.y >= box.w) return;
    uint2 px = id.xy + box.xy;
    float2 d = p1.xy - p0.xy, q = px + 0.5 - p0.xy;
    float len = length(d), t = dot(q, d) / (len * len);
    float hw = lerp(p0.w, p1.w, saturate(t));
    float cov = saturate(hw - abs(q.x * d.y - q.y * d.x) / len + 0.5) * saturate(min(t, 1 - t) * len + 0.5);
    if (cov <= 0.002) return;
    float z = 1 / lerp(1 / p0.z, 1 / p1.z, saturate(t));
    float a = cov * col.a * smoothstep(nr.x, nr.y, z);
    if (sz.w > 0) {
        float2 s = (px + 0.5) / sz.xy * dp.zw - 0.5;
        int2 b = int2(floor(s));
        float2 f = s - b;
        float vis = 0;
        [unroll] for (int k = 0; k < 4; ++k) {
            int2 o = int2(k & 1, k >> 1);
            int2 at = clamp(b + o, int2(0, 0), int2(dp.zw) - 1);
            float w = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
            if (ViewZ(depth.Load(int3(at.x + (int)sz.z, at.y, 0))) > z * nr.z - nr.w) vis += w;
        }
        a *= vis;
    }
    if (a <= 0.002) return;
    float4 c = dst[px];
    dst[px] = float4(lerp(c.rgb, col.rgb, a), c.a);
}
)";
// The gun's line: every pixel's place in the world from the game's depth, lit where the fan goes through it.
static const char kGunHlsl[] = R"(
cbuffer C : register(b0) { float4 a, n, g0, g1, on, off, dp, sz, e; };
Texture2D<float> depth : register(t0);
Texture2D<uint2> sten : register(t1);
RWTexture2D<float4> dst : register(u0);
float ViewZ(float d) { return dp.x * dp.y / (max(d, 0.0) * (dp.y - dp.x) + dp.x); }
[numthreads(8, 8, 1)]
void Main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= (uint)sz.x || id.y >= (uint)sz.y) return;
    float2 uv = (id.xy + 0.5) / sz.xy, s = uv * dp.zw - 0.5;
    int2 b = int2(floor(s)), mx = int2(dp.zw) - 1, sh = int2((int)sz.z, 0);
    float2 f = s - b;
    float4 d = float4(depth.Load(int3(clamp(b, 0, mx) + sh, 0)), depth.Load(int3(clamp(b + int2(1, 0), 0, mx) + sh, 0)),
                      depth.Load(int3(clamp(b + int2(0, 1), 0, mx) + sh, 0)), depth.Load(int3(clamp(b + int2(1, 1), 0, mx) + sh, 0)));
    int2 near = clamp(int2(floor(uv * dp.zw)), 0, mx) + sh;
    float lo = min(min(d.x, d.y), min(d.z, d.w)), hi = max(max(d.x, d.y), max(d.z, d.w));
    float v = hi > lo * 1.05 ? depth.Load(int3(near, 0)) : lerp(lerp(d.x, d.y, f.x), lerp(d.z, d.w, f.x), f.y);  // no mixing across an edge
    if (v <= 1e-7) return;  // sky
    float z = ViewZ(v);
    float3 p = float3(lerp(e.x, e.y, uv.x), lerp(e.z, e.w, uv.y), 1) * z - a.xyz;
    float t0 = dot(p, g0.xyz), t1 = dot(p, g1.xyz), sum = t0 + t1;
    float px = z * (e.y - e.x) / sz.x, hw = max(a.w, px * 0.9);
    float along = t1 / max(sum, 1e-5);
    float c = saturate((hw - abs(dot(p, n.xyz))) / px + 0.5) * saturate(along * 40) * saturate((1 - along) * 40) * saturate((3 - sum) * 2) * smoothstep(0.3, 0.8, z) * step(1e-5, sum);
    if (c <= 0.002) return;
    float4 col = sz.w < 0 || sten.Load(int3(near, 0)).g == (uint)sz.w ? on : off;
    float4 o = dst[id.xy];
    dst[id.xy] = float4(lerp(o.rgb, col.rgb, c * col.a), o.a);
}
)";
// A circle on the ground: every pixel's place in the world from the game's depth, painted by its distance from the centre. Only on
// surfaces lying the way the circle does, so nothing standing in it is painted. sz.w = 1: a laser's dot.
static const char kRingHlsl[] = R"(
cbuffer C : register(b0) { float4 c, up, ax, edge, fill, grid, dp, sz, e, bx; };
Texture2D<float> depth : register(t0);
RWTexture2D<float4> dst : register(u0);
float ViewZ(float d) { return dp.x * dp.y / (max(d, 0.0) * (dp.y - dp.x) + dp.x); }
float3 At(int2 a) {
    a = clamp(a, int2(0, 0), int2(dp.zw) - 1);
    float2 uv = (a + 0.5) / dp.zw;
    return float3(lerp(e.x, e.y, uv.x), lerp(e.z, e.w, uv.y), 1) * ViewZ(depth.Load(int3(a.x + (int)sz.z, a.y, 0)));
}
[numthreads(8, 8, 1)]
void Main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= (uint)bx.z || id.y >= (uint)bx.w) return;
    uint2 at = id.xy + (uint2)bx.xy;
    float2 uv = (at + 0.5) / sz.xy, s = uv * dp.zw - 0.5;
    int2 b = int2(floor(s)), mx = int2(dp.zw) - 1, sh = int2((int)sz.z, 0);
    float2 f = s - b;
    float4 d = float4(depth.Load(int3(clamp(b, 0, mx) + sh, 0)), depth.Load(int3(clamp(b + int2(1, 0), 0, mx) + sh, 0)),
                      depth.Load(int3(clamp(b + int2(0, 1), 0, mx) + sh, 0)), depth.Load(int3(clamp(b + int2(1, 1), 0, mx) + sh, 0)));
    int2 near = clamp(int2(floor(uv * dp.zw)), 0, mx);
    float lo = min(min(d.x, d.y), min(d.z, d.w)), hi = max(max(d.x, d.y), max(d.z, d.w));
    float v = hi > lo * 1.05 ? depth.Load(int3(near + sh, 0)) : lerp(lerp(d.x, d.y, f.x), lerp(d.z, d.w, f.x), f.y);
    if (v <= 1e-7) return;  // sky
    float z = ViewZ(v), px = z * (e.y - e.x) / sz.x;
    float3 p = float3(lerp(e.x, e.y, uv.x), lerp(e.z, e.w, uv.y), 1) * z, rel = p - c.xyz;
    float h = dot(rel, up.xyz);
    float3 q = rel - up.xyz * h;
    float dist = length(q);
    float4 o = dst[at];
    if (sz.w > 0.5) {
        float r = max(c.w, px * 1.5), a = edge.a * saturate((r - dist) / px + 0.5) * step(abs(h), up.w);
        if (a > 0.002) dst[at] = float4(lerp(o.rgb, edge.rgb, a), o.a);
        return;
    }
    if (dist > c.w + 1 || abs(h) > up.w) return;
    float3 m = At(near), x1 = At(near + int2(1, 0)) - m, x2 = m - At(near - int2(1, 0)), y1 = At(near + int2(0, 1)) - m, y2 = m - At(near - int2(0, 1));
    float3 n = cross(abs(x1.z) < abs(x2.z) ? x1 : x2, abs(y1.z) < abs(y2.z) ? y1 : y2);
    n /= max(length(n), 1e-9);
    float on = smoothstep(0.35, 0.6, abs(dot(n, up.xyz))) * (1 - smoothstep(up.w * 0.7, up.w, abs(h))) * smoothstep(0.3, 0.8, z);
    if (on <= 0.002) return;
    float w = px / max(abs(dot(n, normalize(p))), 0.15);  // how much ground one pixel covers when seen at a flat angle
    float inside = saturate((c.w - dist) / w + 0.5), t = saturate(dist / c.w);
    float3 col = o.rgb;
    col = lerp(col, fill.rgb, fill.a * on * inside * t * t * t);
    if (ax.w > 0 && grid.a > 0) {
        float2 g = float2(dot(q, ax.xyz), dot(q, cross(up.xyz, ax.xyz)));
        g = abs(frac(g / ax.w + 0.5) - 0.5) * ax.w;
        col = lerp(col, grid.rgb, grid.a * on * inside * t * saturate((0.012 - min(g.x, g.y)) / w + 0.5) * saturate(ax.w / w * 0.15));
    }
    col = lerp(col, edge.rgb, edge.a * on * saturate((max(0.035, w * 0.6) - abs(dist - c.w)) / w + 0.5));
    dst[at] = float4(col, o.a);
}
)";
// FP62: a gun sight's glass: the reticle is painted by direction, not by place on the glass, so it stays on the spot the shots go to however the eye moves.
static const char kSightHlsl[] = R"(
cbuffer C : register(b0) { float4 c, n, u, v, t, col, dp, sz, e, bx; };
Texture2D<float> depth : register(t0);
Texture2D<float4> pic : register(t2);
SamplerState smp : register(s0);
RWTexture2D<float4> dst : register(u0);
float ViewZ(float d) { return dp.x * dp.y / (max(d, 0.0) * (dp.y - dp.x) + dp.x); }
float Pic(float2 p, float texels) { return any(abs(p - 0.5) > 0.5) ? 0 : pow(max(pic.SampleLevel(smp, p, max(log2(max(texels, 1e-3)) - 0.7, 0)).g, 0), 1 / 2.2); }
[numthreads(8, 8, 1)]
void Main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= (uint)bx.z || id.y >= (uint)bx.w) return;
    uint2 at = id.xy + (uint2)bx.xy;
    float2 uv = (at + 0.5) / sz.xy;
    float3 r = float3(lerp(e.x, e.y, uv.x), lerp(e.z, e.w, uv.y), 1);
    float dn = dot(r, n.xyz); if (abs(dn) < 1e-4) return;
    float z = dot(c.xyz, n.xyz) / dn; if (z < 0.03) return;
    float3 q = r * z - c.xyz;
    float2 w = abs(float2(dot(q, u.xyz) / u.w, dot(q, v.xyz) / v.w));  // 1 = the edge of the glass
    float px = (e.y - e.x) / sz.x, in_ = saturate((1 - w.x) * u.w / (px * z)) * saturate((1 - w.y) * v.w / (px * z));
    if (in_ <= 0.002) return;
    int2 a = clamp(int2(floor(uv * dp.zw)), int2(0, 0), int2(dp.zw) - 1);
    if (ViewZ(depth.Load(int3(a.x + (int)sz.z, a.y, 0))) < z - 0.006) return;  // something in front of the glass
    float4 o = dst[at];
    float3 g = o.rgb * float3(0.86, 0.94, 0.95);  // the glass itself, a little darker to its edge
    float edge = max(w.x, w.y); g = lerp(g, float3(0.10, 0.34, 0.40), 0.35 * smoothstep(0.8, 1.0, edge));
    float3 d = normalize(r); float ahead = dot(d, t.xyz);
    if (c.w > 0.5) {  // the gun's own: its scales are on the glass, its cross stands by direction. The plate shows 0.005 to 0.995 across and 0.846 (below) to 0.007 (above)
        const float2 mid = float2(0.4975, 0.4065); const float wide = 0.09;  // the middle of the cross; the whole picture, in radians
        g = o.rgb * float3(0.52, 0.60, 0.62);
        float2 gl = float2(0.5 + 0.495 * dot(q, u.xyz) / u.w, 0.4268 - 0.4195 * dot(q, v.xyz) / v.w), m = gl - mid;
        float a1 = (abs(m.x) < 0.135 && m.y > -0.03 && m.y < 0.10) ? 0 : Pic(gl, px * z * 0.495 / u.w * 512), lit = smoothstep(0.35, 0.8, a1);
        if (ahead > 0.5) {
            float2 s = float2(dot(d, u.xyz), dot(d, v.xyz)) / ahead - col.zw; s = float2(s.x, -s.y) / wide;
            if (abs(s.x) < 0.135 && s.y > -0.03 && s.y < 0.10) lit = max(lit, smoothstep(0.12, 0.55, Pic(mid + s, px * r.z / dot(r, r) / wide * 512)));
        }
        g = lerp(g, float3(0.12, 0.50, 0.60), 0.8 * saturate(a1) * (1 - lit)); g = lerp(g, float3(0.74, 0.97, 1.0), lit);
    } else if (ahead > 0.5) {
        float2 s = float2(dot(d, u.xyz), dot(d, v.xyz)) / ahead - col.zw;  // how far beside the spot, in radians
        float p = px * r.z / dot(r, r) , l = length(s), f = max(p, 1e-5);
        float dot_ = saturate((max(0.0016, 1.3 * f) - l) / f + 0.5);
        float ring = saturate((max(0.0007, 0.7 * f) - abs(l - 0.0135)) / f + 0.5);
        float tick = saturate((max(0.0007, 0.7 * f) - min(abs(s.x), abs(s.y))) / f + 0.5) * step(0.0135, l) * step(l, 0.0185);
        float glow = 0.35 * exp(-l * l / (0.0035 * 0.0035)) + 0.10 * exp(-abs(l - 0.0135) / 0.0018);
        float3 red = float3(1.0, 0.10, 0.06);
        g = lerp(g, red, saturate(glow)); g = lerp(g, red, 0.9 * max(ring, tick)); g = lerp(g, float3(1.0, 0.22, 0.14), dot_);
    }
    dst[at] = float4(lerp(o.rgb, g, in_), o.a);
}
)";
static ID3D12PipelineState* g_spso;
static ID3D12PipelineState* g_rpso;
static ID3D12PipelineState* g_gpso;
static ID3D12RootSignature* g_lroot;
static ID3D12PipelineState* g_lpso;
static ID3D12DescriptorHeap* g_lheap;  // per slot: depth SRV, stencil SRV, eye 0 UAV, eye 1 UAV, the sight's picture
static bool g_tried;
static std::atomic<ID3D12Resource*> g_ldepth{nullptr}, g_lpic{nullptr};
static bool Setup() {
    if (g_tried) return g_lpso != nullptr;
    g_tried = true;
    const CompileFn compile = Compiler();
    const HMODULE d12 = GetModuleHandleW(L"d3d12.dll");
    const auto serialize = d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(GetProcAddress(d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!compile || !serialize) return false;
    D3D12_DESCRIPTOR_RANGE r[3]{};
    r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = 2;
    r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = 1;
    r[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[2].NumDescriptors = 1; r[2].BaseShaderRegister = 2;
    D3D12_ROOT_PARAMETER p[4]{};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    p[0].Constants.Num32BitValues = 40;
    for (int i = 0; i < 3; ++i) {
        p[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[1 + i].DescriptorTable.NumDescriptorRanges = 1;
        p[1 + i].DescriptorTable.pDescriptorRanges = &r[i];
    }
    D3D12_ROOT_SIGNATURE_DESC rs{};
    rs.NumParameters = 4; rs.pParameters = p;
    D3D12_STATIC_SAMPLER_DESC ss{}; ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; ss.MaxLOD = D3D12_FLOAT32_MAX; ss.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    rs.NumStaticSamplers = 1; rs.pStaticSamplers = &ss;
    ID3DBlob* blob = nullptr, *err = nullptr, *cs = nullptr, *e = nullptr;
    if (FAILED(serialize(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) || FAILED(g_dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_lroot)))) { Log("FPB line root signature failed"); return false; }
    if (FAILED(compile(kHlsl, sizeof(kHlsl) - 1, "routeline", nullptr, nullptr, "Main", "cs_5_0", 0, 0, &cs, &e))) { Log("FPB line shader: %s", e ? static_cast<const char*>(e->GetBufferPointer()) : ""); return false; }
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = kSlots * 5;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_lheap)))) return false;
    D3D12_FEATURE_DATA_FORMAT_SUPPORT fs{DXGI_FORMAT_R8G8B8A8_UNORM};
    g_dev->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &fs, sizeof(fs));
    if (!(fs.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_LOAD)) { Log("FPB line: this card cannot read back the eye pictures in a compute pass"); return false; }
    D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
    pd.pRootSignature = g_lroot;
    pd.CS.pShaderBytecode = cs->GetBufferPointer();
    pd.CS.BytecodeLength = cs->GetBufferSize();
    if (FAILED(g_dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(&g_lpso)))) { g_lpso = nullptr; Log("FPB line pipeline failed"); return false; }
    cs = nullptr; e = nullptr;
    if (SUCCEEDED(compile(kGunHlsl, sizeof(kGunHlsl) - 1, "gunline", nullptr, nullptr, "Main", "cs_5_0", 0, 0, &cs, &e))) {
        pd.CS.pShaderBytecode = cs->GetBufferPointer(); pd.CS.BytecodeLength = cs->GetBufferSize();
        if (FAILED(g_dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(&g_gpso)))) g_gpso = nullptr;
    }
    ID3DBlob* re = nullptr; cs = nullptr;
    if (SUCCEEDED(compile(kRingHlsl, sizeof(kRingHlsl) - 1, "circles", nullptr, nullptr, "Main", "cs_5_0", 0, 0, &cs, &re))) {
        pd.CS.pShaderBytecode = cs->GetBufferPointer(); pd.CS.BytecodeLength = cs->GetBufferSize();
        if (FAILED(g_dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(&g_rpso)))) g_rpso = nullptr;
    }
    ID3DBlob* se = nullptr; cs = nullptr;
    if (SUCCEEDED(compile(kSightHlsl, sizeof(kSightHlsl) - 1, "sight", nullptr, nullptr, "Main", "cs_5_0", 0, 0, &cs, &se))) {
        pd.CS.pShaderBytecode = cs->GetBufferPointer(); pd.CS.BytecodeLength = cs->GetBufferSize();
        if (FAILED(g_dev->CreateComputePipelineState(&pd, IID_PPV_ARGS(&g_spso)))) g_spso = nullptr;
    }
    Log("FPB sight pass %s", g_spso ? "ready" : se ? static_cast<const char*>(se->GetBufferPointer()) : "failed");
    Log("FPB circles pass %s", g_rpso ? "ready" : re ? static_cast<const char*>(re->GetBufferPointer()) : "failed");
    Log("FPB line eye pass ready, gun line %s", g_gpso ? "ready" : e ? static_cast<const char*>(e->GetBufferPointer()) : "failed");
    return true;
}
// The eye pictures are in COPY_SOURCE before and after.
static void Run(ID3D12GraphicsCommandList* l, int slot, ID3D12Resource* const eye[2], int w, int h, const XrLines& m) {
    if ((!m.n && !m.gun.on && !m.sight.on && !m.nRing && !m.nBeam) || !Setup()) return;
    const auto cpu = [&](int i) { auto d = g_lheap->GetCPUDescriptorHandleForHeapStart(); d.ptr += SIZE_T(slot * 5 + i) * g_inc; return d; };
    const auto gpu = [&](int i) { auto d = g_lheap->GetGPUDescriptorHandleForHeapStart(); d.ptr += UINT64(slot * 5 + i) * g_inc; return d; };
    ID3D12Resource* depth = m.useDepth ? g_ldepth.load() : nullptr;
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sv.Texture2D.MipLevels = 1;
    sv.Format = depth ? DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS : DXGI_FORMAT_R32_FLOAT;
    g_dev->CreateShaderResourceView(depth, &sv, cpu(0));
    sv.Format = depth ? DXGI_FORMAT_X32_TYPELESS_G8X24_UINT : DXGI_FORMAT_R32G32_UINT;
    sv.Texture2D.PlaneSlice = depth ? 1 : 0;
    g_dev->CreateShaderResourceView(depth, &sv, cpu(1));
    ID3D12Resource* const pic = g_lpic.load(); sv.Format = DXGI_FORMAT_BC1_UNORM_SRGB; sv.Texture2D.PlaneSlice = 0; sv.Texture2D.MipLevels = pic ? UINT(-1) : 1;
    g_dev->CreateShaderResourceView(pic, &sv, cpu(4));
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};
    uv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    for (int e = 0; e < 2; ++e) g_dev->CreateUnorderedAccessView(eye[e], nullptr, &uv, cpu(2 + e));
    const D3D12_RESOURCE_DESC dd = depth ? depth->GetDesc() : D3D12_RESOURCE_DESC{};
    l->SetDescriptorHeaps(1, &g_lheap);
    l->SetComputeRootSignature(g_lroot);
    l->SetComputeRootDescriptorTable(1, gpu(0));
    l->SetComputeRootDescriptorTable(3, gpu(4));
    int drawn[2] = {}, rings[2] = {}, beams[2] = {};
    for (int e = 0; e < 2; ++e) {
        const auto& c = m.cam[e];
        Barrier(l, eye[e], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        l->SetComputeRootDescriptorTable(2, gpu(2 + e));
        float off[3];  // the dashes are kept from the left eye
        for (int k = 0; k < 3; ++k) off[k] = float(m.cam[0].pos[k] - c.pos[k]);
        FpFan f;
        if (m.gun.on && depth && g_gpso) {
            const auto& g = m.gun;
            float q[3][3];
            for (int k = 0; k < 3; ++k) { q[0][k] = g.from[k] + off[k]; q[1][k] = g.a[k] + off[k]; q[2][k] = g.b[k] + off[k]; }
            if (FpFanInEye(q[0], q[1], q[2], c.R, c.F, c.U, f)) {
                const float nr = c.e[0];
                const float k[36] = {f.a[0], f.a[1], f.a[2], g.half, f.n[0], f.n[1], f.n[2], 0, f.g0[0], f.g0[1], f.g0[2], 0, f.g1[0], f.g1[1], f.g1[2], 0,
                    g.onCol[0], g.onCol[1], g.onCol[2], g.onCol[3], g.offCol[0], g.offCol[1], g.offCol[2], g.offCol[3], c.e[0], c.e[1], float(dd.Width / 2), float(dd.Height),
                    float(w), float(h), e ? float(dd.Width / 2) : 0.0f, float(g.stencil), c.e[4] / nr, c.e[5] / nr, c.e[2] / nr, c.e[3] / nr};
                l->SetPipelineState(g_gpso);
                l->SetComputeRoot32BitConstants(0, 36, k, 0);
                l->Dispatch((w + 7) / 8, (h + 7) / 8, 1);
            }
        }
        const auto in = [](const float* p, const float* q) { return p[0] * q[0] + p[1] * q[1] + p[2] * q[2]; };
        if (depth && g_rpso) for (int i = 0; i < m.nRing; ++i) {
            const auto& g = m.ring[i];
            const float q[3] = {g.c[0] + off[0], g.c[1] + off[1], g.c[2] + off[2]}, nr = c.e[0], X[3] = {1, 0, 0};
            const float px = std::max(in(q, c.F), 0.1f) * (c.e[5] - c.e[4]) / nr / w;
            int b[4];
            if (!FpBallBox(q, std::sqrt(g.r * g.r + (g.dot ? 0 : g.height * g.height)) + 0.05f + 3 * px, c.R, c.F, c.U, c.e, w, h, b)) continue;
            const float k[40] = {in(q, c.R), in(q, c.U), in(q, c.F), g.r, in(g.up, c.R), in(g.up, c.U), in(g.up, c.F), g.height, in(X, c.R), in(X, c.U), in(X, c.F), g.unit,
                g.edge[0], g.edge[1], g.edge[2], g.edge[3], g.fill[0], g.fill[1], g.fill[2], g.fill[3], g.grid[0], g.grid[1], g.grid[2], g.grid[3],
                c.e[0], c.e[1], float(dd.Width / 2), float(dd.Height), float(w), float(h), e ? float(dd.Width / 2) : 0.0f, g.dot ? 1.0f : 0.0f,
                c.e[4] / nr, c.e[5] / nr, c.e[2] / nr, c.e[3] / nr, float(b[0]), float(b[1]), float(b[2]), float(b[3])};
            l->SetPipelineState(g_rpso);
            l->SetComputeRoot32BitConstants(0, 40, k, 0);
            l->Dispatch((b[2] + 7) / 8, (b[3] + 7) / 8, 1);
            ++rings[e];
        }
        if (m.sight.on && depth && g_spso) {
            const auto& g = m.sight; const float nr = c.e[0]; const auto eye = [&](const float* p, float* q) { q[0] = in(p, c.R); q[1] = in(p, c.U); q[2] = in(p, c.F); };
            float wc[3], wt[3], mid[3], to[3], u[3], v[3], ah[3]; for (int k = 0; k < 3; ++k) { wc[k] = g.c[k] + off[k]; wt[k] = g.to[k] + off[k]; }
            eye(wc, mid); eye(wt, to); eye(g.u, u); eye(g.v, v); eye(g.ahead, ah); const float hw = std::sqrt(in(u, u)), hh = std::sqrt(in(v, v)), far_ = std::sqrt(in(to, to)); int b[4];
            if (hw > 1e-4f && hh > 1e-4f && far_ > 1 && in(ah, to) > 0.5f * far_ && FpBallBox(wc, std::sqrt(hw * hw + hh * hh) + 0.002f, c.R, c.F, c.U, c.e, w, h, b)) {
                float n[3]; for (int k = 0; k < 3; ++k) { u[k] /= hw; v[k] /= hh; to[k] /= far_; }
                n[0] = u[1] * v[2] - u[2] * v[1]; n[1] = u[2] * v[0] - u[0] * v[2]; n[2] = u[0] * v[1] - u[1] * v[0];
                const float k[40] = {mid[0], mid[1], mid[2], pic && !g.red ? 1.0f : 0.0f, n[0], n[1], n[2], 0, u[0], u[1], u[2], hw, v[0], v[1], v[2], hh, to[0], to[1], to[2], 0, 0, 0, in(to, u), in(to, v),
                    c.e[0], c.e[1], float(dd.Width / 2), float(dd.Height), float(w), float(h), e ? float(dd.Width / 2) : 0.0f, 0, c.e[4] / nr, c.e[5] / nr, c.e[2] / nr, c.e[3] / nr, float(b[0]), float(b[1]), float(b[2]), float(b[3])};
                l->SetPipelineState(g_spso); l->SetComputeRoot32BitConstants(0, 40, k, 0); l->Dispatch((b[2] + 7) / 8, (b[3] + 7) / 8, 1);
            }
        }
        l->SetPipelineState(g_lpso);
        const auto line = [&](const float* pa, const float* pb, const float* col, float alpha, float half, float n0, float n1, float zMul, float play) {
            const float a[3] = {pa[0] + off[0], pa[1] + off[1], pa[2] + off[2]}, b[3] = {pb[0] + off[0], pb[1] + off[1], pb[2] + off[2]};
            FpDash d;
            if (!FpDashInEye(a, b, c.R, c.F, c.U, c.e, half, w, h, d)) return false;
            struct { float p0[4], p1[4], col[4]; uint32_t box[4]; float dp[4], sz[4], nr[4]; } k{{d.x0, d.y0, d.z0, d.w0}, {d.x1, d.y1, d.z1, d.w1}, {col[0], col[1], col[2], alpha},
                {uint32_t(d.bx), uint32_t(d.by), uint32_t(d.bw), uint32_t(d.bh)}, {c.e[0], c.e[1], float(dd.Width / 2), float(dd.Height)}, {float(w), float(h), e ? float(dd.Width / 2) : 0.0f, depth ? 1.0f : 0.0f}, {n0, n1, zMul, play}};
            l->SetComputeRoot32BitConstants(0, 28, &k, 0);
            l->Dispatch((d.bw + 7) / 8, (d.bh + 7) / 8, 1);
            return true;
        };
        for (int i = 0; i < m.nBeam; ++i) if (line(m.beam[i].a, m.beam[i].b, m.beam[i].col, m.beam[i].col[3], m.beam[i].half, 0.25f, 0.45f, 0.99f, 0.01f)) ++beams[e];
        for (int i = 0; i < m.n; ++i) if (line(m.it[i].a, m.it[i].b, m.it[i].col, m.alpha, m.half, 0.6f, 1.6f, 0.985f, 0.2f)) ++drawn[e];
        Barrier(l, eye[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    }
    static uint64_t s_log = 0;
    if (NowUs() - s_log > 20000000) { s_log = NowUs(); Log("FPB line drawn by the mod: %d dashes near, %d left, %d right, half width %.3f m, strength %.2f, gun line %d, depth %llux%u; circles and dots %d (%d left, %d right), beams %d (%d left, %d right)", m.n, drawn[0], drawn[1], m.half, m.alpha, m.gun.on ? 1 : 0, dd.Width, dd.Height, m.nRing, rings[0], rings[1], m.nBeam, beams[0], beams[1]); }
}
}  // namespace lnx
void XrSetSightPicture(ID3D12Resource* t) { lnx::g_lpic = t; }
void XrSetLineDepth(ID3D12Resource* d) { lnx::g_ldepth = d; }