// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>

namespace fpv {

struct DrawParams {
    bool mirror = false;
    int rotation = 0;      ///< 0 / 90 / 180 / 270 degrees
    bool sideBySide = false;
    bool keepAspect = true;
};

/// Owns the D3D11 device, the swap chain, the video texture and the ImGui backend.
class IRenderer {
public:
    virtual ~IRenderer() = default;
    virtual bool Init(void* windowHandle, int width, int height) = 0;
    virtual void Shutdown() = 0;
    virtual void Resize(int width, int height) = 0;
    virtual void BeginFrame() = 0;   ///< NewFrame for D3D11 + Win32 + ImGui
    virtual void EndFrame() = 0;     ///< ImGui::Render + Present
    virtual bool UploadFrame(const std::uint8_t* bgra, std::uint32_t width,
                             std::uint32_t height, std::uint32_t stride) = 0;
    virtual void DrawVideo(const DrawParams& params) = 0;
    virtual void Clear(float r, float g, float b) = 0;
    [[nodiscard]] virtual bool HasFrame() const = 0;
    [[nodiscard]] virtual std::uint64_t FramesDrawn() const = 0;
};

using RendererPtr = std::unique_ptr<IRenderer>;

}  // namespace fpv
