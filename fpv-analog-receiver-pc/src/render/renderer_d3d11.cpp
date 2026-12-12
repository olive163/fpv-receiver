// SPDX-License-Identifier: GPL-3.0-or-later
// D3D11 renderer + Dear ImGui backend. The captured frame lives in a dynamic
// BGRA texture; the video quad is drawn through the ImGui background draw list
// (mirroring, rotation and side-by-side are pure UV transforms, no shader swap).
#include "fpv/core/log.hpp"
#include "fpv/render/irenderer.hpp"

#include <d3d11.h>
#include <dxgi.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace fpv {

using Microsoft::WRL::ComPtr;

namespace {

struct Uv {
    float u0, v0, u1, v1, u2, v2, u3, v3;
};

/// Rotation (clockwise, degrees) and mirroring expressed as UV corner mapping.
Uv ComputeUv(int rotation, bool mirror) {
    Uv uv{0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f};
    switch (((rotation % 360) + 360) % 360) {
        case 90: uv = {0.f, 1.f, 0.f, 0.f, 1.f, 0.f, 1.f, 1.f}; break;
        case 180: uv = {1.f, 1.f, 0.f, 1.f, 0.f, 0.f, 1.f, 0.f}; break;
        case 270: uv = {1.f, 0.f, 1.f, 1.f, 0.f, 1.f, 0.f, 0.f}; break;
        default: break;
    }
    if (mirror) {
        std::swap(uv.u0, uv.u1);
        std::swap(uv.u3, uv.u2);
    }
    return uv;
}

class D3D11Renderer final : public IRenderer {
public:
    bool Init(void* windowHandle, int width, int height) override {
        hwnd_ = static_cast<HWND>(windowHandle);
        width_ = width > 0 ? width : 1280;
        height_ = height > 0 ? height : 720;

        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 2;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd_;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0,
                                            D3D_FEATURE_LEVEL_9_3};
        D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
            static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &sd,
            swapChain_.GetAddressOf(), device_.GetAddressOf(), &got, context_.GetAddressOf());
        if (FAILED(hr)) {
            FPV_LOGW_C("d3d11", "hardware device failed (0x%08lX), trying WARP",
                       static_cast<unsigned long>(hr));
            hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                               levels, static_cast<UINT>(std::size(levels)),
                                               D3D11_SDK_VERSION, &sd,
                                               swapChain_.GetAddressOf(),
                                               device_.GetAddressOf(), &got,
                                               context_.GetAddressOf());
        }
        if (FAILED(hr)) {
            FPV_LOGE_C("d3d11", "D3D11CreateDeviceAndSwapChain failed: 0x%08lX",
                       static_cast<unsigned long>(hr));
            return false;
        }
        if (!CreateRenderTarget()) return false;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;  // portable build: no imgui.ini litter
        io.LogFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui::GetStyle().WindowRounding = 4.0f;
        ImGui::GetStyle().FrameRounding = 3.0f;

        ImGui_ImplWin32_Init(hwnd_);
        ImGui_ImplDX11_Init(device_.Get(), context_.Get());
        FPV_LOGI_C("d3d11", "renderer ready (feature level 0x%X)",
                   static_cast<unsigned>(got));
        return true;
    }

    void Shutdown() override {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        textureView_.Reset();
        texture_.Reset();
        renderTarget_.Reset();
        context_.Reset();
        swapChain_.Reset();
        device_.Reset();
    }

    void Resize(int width, int height) override {
        if (width <= 0 || height <= 0 || !swapChain_) return;
        width_ = width;
        height_ = height;
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        renderTarget_.Reset();
        swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
        CreateRenderTarget();
    }

    void BeginFrame() override {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ID3D11RenderTargetView* rtv = renderTarget_.Get();
        context_->OMSetRenderTargets(1, &rtv, nullptr);
        const float clear[4] = {0.02f, 0.025f, 0.035f, 1.0f};
        context_->ClearRenderTargetView(rtv, clear);
    }

    void EndFrame() override {
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        // Present(0, 0): one frame of latency beats vsync smoothness for FPV.
        swapChain_->Present(0, 0);
    }

    bool UploadFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                     std::uint32_t stride) override {
        if (!bgra || width == 0 || height == 0) return false;
        if (stride == 0) stride = width * 4;

        if (!texture_ || textureWidth_ != width || textureHeight_ != height) {
            textureView_.Reset();
            texture_.Reset();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT hr = device_->CreateTexture2D(&desc, nullptr, texture_.GetAddressOf());
            if (FAILED(hr)) return false;
            device_->CreateShaderResourceView(texture_.Get(), nullptr,
                                              textureView_.GetAddressOf());
            textureWidth_ = width;
            textureHeight_ = height;
            frameAspect_ = static_cast<float>(width) / static_cast<float>(height);
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(texture_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            return false;
        }
        auto* dst = static_cast<std::uint8_t*>(mapped.pData);
        for (std::uint32_t y = 0; y < height; ++y) {
            std::memcpy(dst + static_cast<std::size_t>(y) * mapped.RowPitch,
                        bgra + static_cast<std::size_t>(y) * stride,
                        static_cast<std::size_t>(width) * 4);
        }
        context_->Unmap(texture_.Get(), 0);
        hasFrame_ = true;
        return true;
    }

    void DrawVideo(const DrawParams& params) override {
        if (!hasFrame_ || !textureView_) return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        const ImGuiIO& io = ImGui::GetIO();
        const float W = io.DisplaySize.x;
        const float H = io.DisplaySize.y;
        if (W <= 0 || H <= 0) return;

        const Uv uv = ComputeUv(params.rotation, params.mirror);
        const bool rotated = params.rotation % 180 != 0;
        const float aspect = rotated ? (frameAspect_ > 0 ? 1.0f / frameAspect_ : 1.0f)
                                     : (frameAspect_ > 0 ? frameAspect_ : 1.0f);

        const int panes = params.sideBySide ? 2 : 1;
        for (int i = 0; i < panes; ++i) {
            const float paneX = i * (W / panes);
            const float paneW = W / panes;
            float w = paneW, h = paneW / aspect;
            if (h > H) {
                h = H;
                w = H * aspect;
            }
            const float x = paneX + (paneW - w) * 0.5f;
            const float y = (H - h) * 0.5f;
            draw->AddImageQuad(
                reinterpret_cast<ImTextureID>(textureView_.Get()), ImVec2(x, y),
                ImVec2(x + w, y), ImVec2(x + w, y + h), ImVec2(x, y + h), ImVec2(uv.u0, uv.v0),
                ImVec2(uv.u1, uv.v1), ImVec2(uv.u2, uv.v2), ImVec2(uv.u3, uv.v3));
        }
        ++framesDrawn_;
    }

    void Clear(float, float, float) override {}  // handled in BeginFrame
    [[nodiscard]] bool HasFrame() const override { return hasFrame_; }
    [[nodiscard]] std::uint64_t FramesDrawn() const override { return framesDrawn_; }

private:
    bool CreateRenderTarget() {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                         reinterpret_cast<void**>(backBuffer.GetAddressOf())))) {
            return false;
        }
        return SUCCEEDED(
            device_->CreateRenderTargetView(backBuffer.Get(), nullptr,
                                            renderTarget_.GetAddressOf()));
    }

    HWND hwnd_ = nullptr;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swapChain_;
    ComPtr<ID3D11RenderTargetView> renderTarget_;
    ComPtr<ID3D11Texture2D> texture_;
    ComPtr<ID3D11ShaderResourceView> textureView_;
    int width_ = 0, height_ = 0;
    std::uint32_t textureWidth_ = 0, textureHeight_ = 0;
    float frameAspect_ = 1.3333f;
    bool hasFrame_ = false;
    std::uint64_t framesDrawn_ = 0;
};

}  // namespace

RendererPtr CreateD3D11Renderer() { return std::make_unique<D3D11Renderer>(); }

}  // namespace fpv
