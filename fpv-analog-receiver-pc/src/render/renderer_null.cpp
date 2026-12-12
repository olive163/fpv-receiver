// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/factories.hpp"

#include <cstdint>

namespace fpv {
namespace {

class NullRenderer final : public IRenderer {
public:
    bool Init(void*, int width, int height) override {
        width_ = width;
        height_ = height;
        return true;
    }
    void Shutdown() override { hasFrame_ = false; }
    void Resize(int width, int height) override { width_ = width; height_ = height; }
    void BeginFrame() override {}
    void EndFrame() override {}
    bool UploadFrame(const std::uint8_t*, std::uint32_t width, std::uint32_t height,
                     std::uint32_t) override {
        if (width == 0 || height == 0) return false;
        frameWidth_ = width;
        frameHeight_ = height;
        hasFrame_ = true;
        return true;
    }
    void DrawVideo(const DrawParams&) override { ++framesDrawn_; }
    void Clear(float, float, float) override {}
    [[nodiscard]] bool HasFrame() const override { return hasFrame_; }
    [[nodiscard]] std::uint64_t FramesDrawn() const override { return framesDrawn_; }

private:
    int width_ = 0, height_ = 0;
    std::uint32_t frameWidth_ = 0, frameHeight_ = 0;
    bool hasFrame_ = false;
    std::uint64_t framesDrawn_ = 0;
};

}  // namespace

RendererPtr CreateNullRenderer() { return std::make_unique<NullRenderer>(); }

}  // namespace fpv
