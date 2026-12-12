// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/factories.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/log.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

namespace fpv {

namespace {

struct Bgra { std::uint8_t b, g, r, a; };

const Bgra kBars[8] = {
    {255, 255, 255, 255},  // white
    {0, 255, 255, 255},    // yellow
    {255, 255, 0, 255},    // cyan
    {0, 255, 0, 255},      // green
    {255, 0, 255, 255},    // magenta
    {0, 0, 255, 255},      // red
    {255, 0, 0, 255},      // blue
    {0, 0, 0, 255},        // black
};

void GenerateBars(std::vector<std::uint8_t>& bgra, std::uint32_t w, std::uint32_t h,
                  std::uint64_t frameNo) {
    bgra.resize(static_cast<std::size_t>(w) * h * 4);
    const std::uint32_t barWidth = std::max(1u, w / 8u);
    const std::uint32_t cursor = static_cast<std::uint32_t>(frameNo * 3 % (w ? w : 1));
    for (std::uint32_t y = 0; y < h; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) {
            const Bgra c = kBars[(x / barWidth) % 8];
            const bool moving = (y > h / 2 + 8 && y < h / 2 + 28 &&
                                 ((x + w - cursor) % w) < 24);
            std::uint8_t* p = bgra.data() + (static_cast<std::size_t>(y) * w + x) * 4;
            p[0] = moving ? 255 : c.b;
            p[1] = moving ? 255 : c.g;
            p[2] = moving ? 255 : c.r;
            p[3] = 255;
        }
    }
}

static inline std::uint8_t Clamp(int v) {
    return static_cast<std::uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

/// Inverse of the BT.601 limited-range conversion used by frame_converter.cpp.
static inline void RgbToYuv(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t& y,
                            std::uint8_t& u, std::uint8_t& v) {
    y = Clamp(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
    u = Clamp(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
    v = Clamp(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
}

/// Re-encodes BGRA colour bars into the requested capture format, so the demo
/// exercises every conversion path in frame_converter.cpp end to end.
bool EncodeTo(const FrameFormat& fmt, const std::vector<std::uint8_t>& bgra,
              std::vector<std::uint8_t>& out) {
    const std::uint32_t w = fmt.width, h = fmt.height;
    const PixelFormat p = PixelFormatFromFourCC(fmt.fourcc);
    const std::uint32_t stride = DefaultStride(fmt);
    out.assign(FrameBytes(fmt), 0);

    auto pixel = [&](std::uint32_t x, std::uint32_t y) -> const std::uint8_t* {
        return bgra.data() + (static_cast<std::size_t>(y) * w + x) * 4;
    };
    auto yuv = [&](std::uint32_t x, std::uint32_t y, std::uint8_t& Y, std::uint8_t& U,
                   std::uint8_t& V) {
        const std::uint8_t* c = pixel(x, y);
        RgbToYuv(c[2], c[1], c[0], Y, U, V);
    };

    switch (p) {
        case PixelFormat::BGRA:
            out = bgra;
            return true;
        case PixelFormat::RGB24:
            for (std::uint32_t y = 0; y < h; ++y)
                for (std::uint32_t x = 0; x < w; ++x) {
                    std::uint8_t* d = out.data() + static_cast<std::size_t>(y) * stride + x * 3;
                    d[0] = pixel(x, y)[0]; d[1] = pixel(x, y)[1]; d[2] = pixel(x, y)[2];
                }
            return true;
        case PixelFormat::RGB32:
            for (std::uint32_t y = 0; y < h; ++y)
                std::memcpy(out.data() + static_cast<std::size_t>(y) * stride,
                            bgra.data() + static_cast<std::size_t>(y) * w * 4,
                            static_cast<std::size_t>(w) * 4);
            return true;
        case PixelFormat::YUY2:
        case PixelFormat::UYVY:
            for (std::uint32_t y = 0; y < h; ++y) {
                for (std::uint32_t x = 0; x + 1 < w; x += 2) {
                    std::uint8_t y0, u0, v0, y1, u1, v1;
                    yuv(x, y, y0, u0, v0);
                    yuv(x + 1, y, y1, u1, v1);
                    const std::uint8_t u = static_cast<std::uint8_t>((u0 + u1) / 2);
                    const std::uint8_t v = static_cast<std::uint8_t>((v0 + v1) / 2);
                    std::uint8_t* d = out.data() + static_cast<std::size_t>(y) * stride + x * 2;
                    if (p == PixelFormat::YUY2) {
                        d[0] = y0; d[1] = u; d[2] = y1; d[3] = v;
                    } else {
                        d[0] = u; d[1] = y0; d[2] = v; d[3] = y1;
                    }
                }
            }
            return true;
        case PixelFormat::NV12:
        case PixelFormat::I420:
        case PixelFormat::YV12: {
            for (std::uint32_t y = 0; y < h; ++y)
                for (std::uint32_t x = 0; x < w; ++x) {
                    std::uint8_t Y, U, V;
                    yuv(x, y, Y, U, V);
                    out[static_cast<std::size_t>(y) * stride + x] = Y;
                }
            const std::size_t ySize = static_cast<std::size_t>(stride) * h;
            const std::uint32_t cStride = stride / 2;
            std::uint8_t* uPlane = out.data() + (p == PixelFormat::YV12 ? ySize + ySize / 4 : ySize);
            std::uint8_t* vPlane = out.data() + (p == PixelFormat::YV12 ? ySize : ySize + ySize / 4);
            std::uint8_t* uvPlane = out.data() + ySize;
            for (std::uint32_t y = 0; y + 1 < h; y += 2)
                for (std::uint32_t x = 0; x + 1 < w; x += 2) {
                    std::uint8_t Y, U, V;
                    yuv(x, y, Y, U, V);
                    if (p == PixelFormat::NV12) {
                        uvPlane[static_cast<std::size_t>(y / 2) * stride + x] = U;
                        uvPlane[static_cast<std::size_t>(y / 2) * stride + x + 1] = V;
                    } else {
                        const std::size_t ci = static_cast<std::size_t>(y / 2) * cStride + x / 2;
                        uPlane[ci] = U;
                        vPlane[ci] = V;
                    }
                }
            return true;
        }
        default:
            out = bgra;  // MJPEG and unknown fall back to BGRA (no JPEG encoder in core)
            return true;
    }
}

class MockVideoSource final : public IVideoSource {
public:
    MockVideoSource() = default;
    ~MockVideoSource() override { Stop(); }

    bool Start(const SourceDescriptor& device, const CaptureConfig& config,
               FrameQueue& queue) override {
        Stop();
        device_ = device;
        queue_ = &queue;
        fmt_ = config.requested.Valid() ? config.requested
                                        : FrameFormat{kFourCC_BGRA, 720, 576, {25, 1}};
        if (!fmt_.fps.Valid()) fmt_.fps = {25, 1};
        if (PixelFormatFromFourCC(fmt_.fourcc) == PixelFormat::Unknown) {
            fmt_.fourcc = kFourCC_BGRA;
        }
        if (PixelFormatFromFourCC(fmt_.fourcc) == PixelFormat::MJPEG) {
            fmt_.fourcc = kFourCC_BGRA;  // no JPEG encoder in the demo
            status_ = "MJPEG is not generated by the demo source; using BGRA";
        } else {
            status_ = "demo colour-bar generator";
        }
        standard_ = config.standard;
        stop_.store(false);
        running_.store(true);
        thread_ = std::thread([this] { Run(); });
        FPV_LOGI_C("mock", "started %s", fmt_.ToString().c_str());
        return true;
    }

    void Stop() override {
        stop_.store(true);
        if (thread_.joinable()) thread_.join();
        running_.store(false);
        queue_ = nullptr;
    }

    [[nodiscard]] bool IsRunning() const override { return running_.load(); }

    bool ApplyStandard(VideoStandard standard) override {
        standard_ = standard;
        return true;  // the demo pretends to support all standards
    }

    [[nodiscard]] FrameFormat ActiveFormat() const override { return fmt_; }
    [[nodiscard]] std::string Status() const override { return status_; }
    [[nodiscard]] float SignalLevel() const override { return -1.0f; }

private:
    void Run() {
        const double periodMs = 1000.0 / std::max(1.0, fmt_.fps.ToDouble());
        auto next = std::chrono::steady_clock::now();
        std::uint64_t seq = 0;
        std::vector<std::uint8_t> bars, encoded;
        while (!stop_.load()) {
            Frame frame;
            frame.format = fmt_;
            frame.stride = DefaultStride(fmt_);
            GenerateBars(bars, fmt_.width, fmt_.height, seq);
            if (!EncodeTo(fmt_, bars, encoded)) break;
            frame.data = encoded;
            frame.sequence = seq++;
            frame.timestampUs = std::chrono::duration_cast<std::chrono::microseconds>(
                                    std::chrono::steady_clock::now().time_since_epoch())
                                    .count();
            if (queue_) queue_->Push(std::move(frame));
            next += std::chrono::microseconds(static_cast<std::int64_t>(periodMs * 1000.0));
            std::this_thread::sleep_until(next);
        }
        running_.store(false);
    }

    SourceDescriptor device_;
    FrameFormat fmt_;
    VideoStandard standard_ = VideoStandard::Auto;
    FrameQueue* queue_ = nullptr;
    std::string status_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
};

}  // namespace

std::vector<SourceDescriptor> EnumerateMockSources() {
    SourceDescriptor d;
    d.id = "mock:0";
    d.displayName = "Demo: colour bars / цветовые полосы";
    d.symbolicLink = "mock:0";
    d.kind = SourceKind::Mock;
    d.driverNote = "built-in generator, no hardware required";
    d.hasAudio = false;
    d.supportsStandardSwitch = true;
    d.formats = {
        {kFourCC_BGRA, 720, 576, {25, 1}},
        {kFourCC_BGRA, 720, 480, {30000, 1001}},
        {kFourCC_YUY2, 720, 576, {25, 1}},
        {kFourCC_NV12, 640, 480, {30, 1}},
        {kFourCC_RGB24, 640, 480, {30, 1}},
    };
    return {d};
}

VideoSourcePtr CreateMockVideoSource() { return std::make_unique<MockVideoSource>(); }

}  // namespace fpv
