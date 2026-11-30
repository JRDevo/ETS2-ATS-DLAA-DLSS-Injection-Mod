// phase 125 unit test (WARP, no GPU needed): the DLSS exposure pass (src/dlss_exposure.h, dlaa.cpp RunExposure, dlaa.ini
// dlss_exposure = 1). The real HLSL of DlssExposure::kDlssExposureShader against the CPU reference DlssExposure::Reference:
//   1. mid grey (luma 0.18) -> ~1.0; the night scene of issue #42 (luma 1.4e-4) -> ~x750 (0.18 / (1e-4 + 1.4e-4));
//   2. an all-black frame: no Inf -- last value kept, 1.0 without one; NaN / Inf / negative pixels are skipped;
//   3. clamp 1e-3 .. 1e4; smoothing in log space (alpha 0.1) and the snap flag;
//   4. only the sampled area (Dim.xy) is read (garbage beyond it is ignored); tiny (5 x 3) and big (3000 x 1700) inputs match the
//      CPU reference; an RGBA16F input (the game's HDR format) gives the same value as RGBA32F.
// Build: tests\build_dlss_exposure_test.bat   Run: build\tests\dlss_exposure_test.exe   (exit code 0 = all checks passed)
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXPackedVector.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
#include "dlss_exposure.h"

using Microsoft::WRL::ComPtr;
namespace DE = DlssExposure;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what, double got = 0.0, double want = 0.0) {
    if (ok) ++g_pass;
    else { ++g_fail; std::printf("FAIL: %s (got %.6g, want %.6g)\n", what, got, want); }
}
static bool Near(float a, float b, float rel = 1e-3f) { return std::fabs(a - b) <= rel * std::fabs(b) + 1e-7f; }

struct Gpu { ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<ID3D11ComputeShader> cs; ComPtr<ID3D11Buffer> cb; };

// one dispatch over a w x h RGBA32F picture (or RGBA16F when half), area aw x ah, last value `prev` -> the new exposure
static float Run(Gpu& g, const std::vector<float>& rgba, uint32_t w, uint32_t h, uint32_t aw, uint32_t ah, float prev, bool snap,
                 bool half = false) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    std::vector<uint16_t> h16;
    D3D11_SUBRESOURCE_DATA sd{};
    if (half) {
        d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        h16.resize(rgba.size());
        for (size_t i = 0; i < rgba.size(); ++i) h16[i] = DirectX::PackedVector::XMConvertFloatToHalf(rgba[i]);
        sd = { h16.data(), w * 8, 0 };
    } else {
        d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        sd = { rgba.data(), w * 16, 0 };
    }
    ComPtr<ID3D11Texture2D> src;
    if (FAILED(g.dev->CreateTexture2D(&d, &sd, &src))) { Check(false, "source texture"); return -1.0f; }
    D3D11_TEXTURE2D_DESC e{};
    e.Width = 1; e.Height = 1; e.MipLevels = 1; e.ArraySize = 1; e.Format = DXGI_FORMAT_R32_FLOAT; e.SampleDesc.Count = 1;
    e.Usage = D3D11_USAGE_DEFAULT; e.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA ed{ &prev, 4, 0 };
    ComPtr<ID3D11Texture2D> expo;
    if (FAILED(g.dev->CreateTexture2D(&e, &ed, &expo))) { Check(false, "exposure texture"); return -1.0f; }
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11UnorderedAccessView> uav;
    g.dev->CreateShaderResourceView(src.Get(), nullptr, &srv);
    g.dev->CreateUnorderedAccessView(expo.Get(), nullptr, &uav);
    const uint32_t cb[4] = { aw, ah, snap ? 1u : 0u, 0u };
    g.ctx->UpdateSubresource(g.cb.Get(), 0, nullptr, cb, 0, 0);
    ID3D11ShaderResourceView* s = srv.Get();
    ID3D11UnorderedAccessView* u = uav.Get();
    ID3D11Buffer* b = g.cb.Get();
    g.ctx->CSSetShader(g.cs.Get(), nullptr, 0);
    g.ctx->CSSetShaderResources(0, 1, &s);
    g.ctx->CSSetUnorderedAccessViews(0, 1, &u, nullptr);
    g.ctx->CSSetConstantBuffers(0, 1, &b);
    g.ctx->Dispatch(1, 1, 1);
    ID3D11UnorderedAccessView* nu = nullptr;
    g.ctx->CSSetUnorderedAccessViews(0, 1, &nu, nullptr);
    e.Usage = D3D11_USAGE_STAGING; e.BindFlags = 0; e.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> st;
    g.dev->CreateTexture2D(&e, nullptr, &st);
    g.ctx->CopyResource(st.Get(), expo.Get());
    D3D11_MAPPED_SUBRESOURCE mp{};
    if (FAILED(g.ctx->Map(st.Get(), 0, D3D11_MAP_READ, 0, &mp))) { Check(false, "map"); return -1.0f; }
    const float v = *static_cast<const float*>(mp.pData);
    g.ctx->Unmap(st.Get(), 0);
    return v;
}

static std::vector<float> Fill(uint32_t w, uint32_t h, float r, float g, float b) {
    std::vector<float> v((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; ++i) { v[i * 4] = r; v[i * 4 + 1] = g; v[i * 4 + 2] = b; v[i * 4 + 3] = 1.0f; }
    return v;
}
static uint32_t g_rng = 12345u;
static float Rand01() { g_rng = g_rng * 1664525u + 1013904223u; return (float)(g_rng >> 8) / 16777216.0f; }

// GPU vs CPU reference for one case
static void Case(Gpu& g, const char* what, const std::vector<float>& rgba, uint32_t w, uint32_t h, uint32_t aw, uint32_t ah, float prev,
                 bool snap, float rel = 1e-3f) {
    const float want = DE::Reference(rgba.data(), w, aw, ah, prev, snap);
    const float got = Run(g, rgba, w, h, aw, ah, prev, snap);
    Check(Near(got, want, rel) && std::isfinite(got), what, got, want);
}

int main() {
    Gpu g;
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &g.dev, nullptr, &g.ctx))) {
        std::printf("FAIL: no WARP device\n");
        return 1;
    }
    ComPtr<ID3DBlob> code, err;
    if (FAILED(D3DCompile(DE::kDlssExposureShader, sizeof(DE::kDlssExposureShader) - 1, "dlss_exposure", nullptr, nullptr, "CSMain",
                          "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        std::printf("FAIL: compile: %s\n", err ? (const char*)err->GetBufferPointer() : "?");
        return 1;
    }
    g.dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &g.cs);
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    g.dev->CreateBuffer(&bd, nullptr, &g.cb);

    // ---- part A: maths (no D3D)
    Check(DE::SamplePos(0, 64, 128) == 1 && DE::SamplePos(63, 64, 128) == 127 && DE::SamplePos(0, 3, 3) == 0 &&
          DE::SamplePos(2, 3, 3) == 2, "SamplePos = cell centres");
    Check(DE::FromLogSum(0.0f, 0.0f, 0.0f) == 1.0f && DE::FromLogSum(0.0f, 0.0f, 5.0f) == 5.0f, "no sample: prev or 1");
    Check(DE::Smooth(1.0f, 100.0f, true) == 100.0f && DE::Smooth(0.0f, 100.0f, false) == 100.0f, "snap / no prev");
    Check(Near(DE::Smooth(1.0f, 100.0f, false), std::pow(100.0f, 0.1f)), "log-space smoothing", DE::Smooth(1.0f, 100.0f, false),
          std::pow(100.0f, 0.1f));

    // ---- part B: the shader
    {
        const auto grey = Fill(256, 128, 0.18f, 0.18f, 0.18f);
        const float e = Run(g, grey, 256, 128, 256, 128, 0.0f, true);
        Check(Near(e, 0.18f / (1e-4f + 0.18f)), "mid grey -> ~1", e, 0.18 / (1e-4 + 0.18));
        Case(g, "mid grey = reference", grey, 256, 128, 256, 128, 0.0f, true);
    }
    {
        const auto night = Fill(320, 200, 1.4e-4f, 1.4e-4f, 1.4e-4f);
        const float e = Run(g, night, 320, 200, 320, 200, 0.0f, true);
        Check(Near(e, 0.18f / (1e-4f + 1.4e-4f)), "issue #42 night (luma 1.4e-4) -> x750", e, 0.18 / (1e-4 + 1.4e-4));
        const float eh = Run(g, night, 320, 200, 320, 200, 0.0f, true, /*half=*/true);
        Check(Near(eh, e, 2e-3f), "RGBA16F input = RGBA32F input", eh, e);
    }
    {
        const auto black = Fill(64, 64, 0.0f, 0.0f, 0.0f);
        const float e0 = Run(g, black, 64, 64, 64, 64, 0.0f, false);
        Check(e0 == 1.0f, "all black, no previous value -> 1.0 (no Inf)", e0, 1.0);
        const float e1 = Run(g, black, 64, 64, 64, 64, 750.0f, false);
        Check(e1 == 750.0f, "all black -> the previous value is kept", e1, 750.0);
        const float e2 = Run(g, black, 64, 64, 64, 64, 750.0f, true);
        Check(e2 == 750.0f, "all black + snap -> the previous value is kept", e2, 750.0);
    }
    {
        auto bad = Fill(128, 128, 0.05f, 0.05f, 0.05f);
        const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
        for (size_t i = 0; i < bad.size() / 4; i += 3) {   // every third pixel NaN / +Inf / negative
            const float v = (i % 9 == 0) ? nan : ((i % 9 == 3) ? inf : -2.0f);
            bad[i * 4] = bad[i * 4 + 1] = bad[i * 4 + 2] = v;
        }
        const float e = Run(g, bad, 128, 128, 128, 128, 0.0f, true);
        Check(std::isfinite(e) && Near(e, 0.18f / (1e-4f + 0.05f)), "NaN / Inf / negative pixels skipped", e, 0.18 / (1e-4 + 0.05));
    }
    {
        const auto sun = Fill(64, 64, 1.0e6f, 1.0e6f, 1.0e6f);
        Check(Run(g, sun, 64, 64, 64, 64, 0.0f, true) == DE::kMin, "very bright -> clamped to 1e-3");
        const auto deep = Fill(64, 64, 1.0e-12f, 1.0e-12f, 1.0e-12f);
        const float e = Run(g, deep, 64, 64, 64, 64, 0.0f, true);
        Check(Near(e, 0.18f / 1.0e-4f, 1e-3f) && e <= DE::kMax, "near-black: bounded by the 1e-4 key (x1800), never Inf", e, 1800.0);
    }
    {
        const auto night = Fill(64, 64, 1.4e-4f, 1.4e-4f, 1.4e-4f);
        const float want = std::exp(std::log(1.0f) + (std::log(0.18f / 2.4e-4f) - std::log(1.0f)) * DE::kAlpha);
        const float e = Run(g, night, 64, 64, 64, 64, 1.0f, false);
        Check(Near(e, want), "smoothing: one evaluate from x1 toward x750", e, want);
        Case(g, "smoothing = reference", night, 64, 64, 64, 64, 1.0f, false);
        const float s = Run(g, night, 64, 64, 64, 64, 1.0f, true);
        Check(Near(s, 750.0f), "snap: straight to x750", s, 750.0);
    }
    {
        // area 100 x 60 of a 160 x 90 texture: everything beyond it is a bright garbage value that must not count
        auto pic = Fill(160, 90, 50.0f, 50.0f, 50.0f);
        for (uint32_t y = 0; y < 60; ++y)
            for (uint32_t x = 0; x < 100; ++x) { float* p = &pic[((size_t)y * 160 + x) * 4]; p[0] = p[1] = p[2] = 0.02f; }
        const float e = Run(g, pic, 160, 90, 100, 60, 0.0f, true);
        Check(Near(e, 0.18f / (1e-4f + 0.02f)), "only the sampled area (render sub-rect) counts", e, 0.18 / (1e-4 + 0.02));
        Case(g, "sub-rect = reference", pic, 160, 90, 100, 60, 0.0f, true);
        const float big = Run(g, pic, 160, 90, 4000, 4000, 0.0f, true);   // Dim larger than the texture: clamped to it
        Case(g, "Dim > texture = whole texture", pic, 160, 90, 160, 90, 0.0f, true);
        Check(std::isfinite(big), "Dim > texture: finite", big, 0.0);
    }
    {
        std::vector<float> tiny((size_t)5 * 3 * 4);
        for (size_t i = 0; i < tiny.size(); ++i) tiny[i] = Rand01() * 0.3f;
        Case(g, "5 x 3 input = reference", tiny, 5, 3, 5, 3, 0.0f, true);
    }
    {
        const uint32_t w = 3000, h = 1700;
        std::vector<float> big((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; ++i) {   // a night scene: mostly dark, a few bright emissive spots
            const float r = Rand01();
            const float l = r < 0.02f ? 2.0f * Rand01() : 3.0e-4f * Rand01();
            big[i * 4] = l * 0.9f; big[i * 4 + 1] = l; big[i * 4 + 2] = l * 1.2f; big[i * 4 + 3] = 1.0f;
        }
        Case(g, "3000 x 1700 night = reference", big, w, h, w, h, 0.0f, true);
        Case(g, "3000 x 1700 night, smoothed from x300 = reference", big, w, h, w, h, 300.0f, false);
    }

    std::printf("dlss_exposure_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
