// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/frame_converter.hpp"

#include "fpv/core/frame_format.hpp"

#include <algorithm>
#include <cstring>

namespace fpv {

static inline std::uint8_t Clamp255(int v) noexcept {
    return static_cast<std::uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

void YuvToRgb(std::uint8_t y, std::uint8_t u, std::uint8_t v, std::uint8_t& r,
              std::uint8_t& g, std::uint8_t& b, bool bt709) noexcept {
    const int c = static_cast<int>(y) - 16;
    const int d = static_cast<int>(u) - 128;
    const int e = static_cast<int>(v) - 128;
    // BT.601 limited-range by default (SD analogue video). BT.709 is offered for
    // HD capture devices that mislabel their matrix.
    const int kr = bt709 ? 459 : 409;
    const int kuG = bt709 ? 55 : 100;
    const int kvG = bt709 ? 136 : 208;
    const int kuB = bt709 ? 541 : 516;
    r = Clamp255((298 * c + kr * e + 128) >> 8);
    g = Clamp255((298 * c - kuG * d - kvG * e + 128) >> 8);
    b = Clamp255((298 * c + kuB * d + 128) >> 8);
}

static inline void PutPixel(std::uint8_t* dst, std::uint8_t y, std::uint8_t u,
                            std::uint8_t v, bool bt709) noexcept {
    std::uint8_t r, g, b;
    YuvToRgb(y, u, v, r, g, b, bt709);
    dst[0] = b;
    dst[1] = g;
    dst[2] = r;
    dst[3] = 255;
}

void ConvertYuy2ToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                       std::uint32_t height, std::uint8_t* dst, bool bt709) {
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        std::uint32_t x = 0;
        for (; x + 1 < width; x += 2) {
            const std::uint8_t y0 = row[x * 2 + 0];
            const std::uint8_t u = row[x * 2 + 1];
            const std::uint8_t y1 = row[x * 2 + 2];
            const std::uint8_t v = row[x * 2 + 3];
            PutPixel(out + x * 4, y0, u, v, bt709);
            PutPixel(out + (x + 1) * 4, y1, u, v, bt709);
        }
        if (x < width) {  // odd width: reuse the last chroma pair when available
            std::uint8_t u = 128, v = 128;
            if (width >= 2) {
                u = row[(width - 2) * 2 + 1];
                v = row[(width - 2) * 2 + 3];
            }
            PutPixel(out + x * 4, row[x * 2], u, v, bt709);
        }
    }
}

void ConvertUyvyToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                       std::uint32_t height, std::uint8_t* dst, bool bt709) {
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        std::uint32_t x = 0;
        for (; x + 1 < width; x += 2) {
            const std::uint8_t u = row[x * 2 + 0];
            const std::uint8_t y0 = row[x * 2 + 1];
            const std::uint8_t v = row[x * 2 + 2];
            const std::uint8_t y1 = row[x * 2 + 3];
            PutPixel(out + x * 4, y0, u, v, bt709);
            PutPixel(out + (x + 1) * 4, y1, u, v, bt709);
        }
        if (x < width) {
            std::uint8_t u = 128, v = 128;
            if (width >= 2) {
                u = row[(width - 2) * 2 + 0];
                v = row[(width - 2) * 2 + 2];
            }
            PutPixel(out + x * 4, row[x * 2 + 1], u, v, bt709);
        }
    }
}

void ConvertNv12ToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                       std::uint32_t height, std::uint8_t* dst, bool bt709) {
    const std::uint8_t* uv = src + static_cast<std::size_t>(stride) * height;
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* luma = src + static_cast<std::size_t>(y) * stride;
        const std::uint8_t* chroma = uv + static_cast<std::size_t>(y / 2) * stride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint8_t u = chroma[(x / 2) * 2 + 0];
            const std::uint8_t v = chroma[(x / 2) * 2 + 1];
            PutPixel(out + x * 4, luma[x], u, v, bt709);
        }
    }
}

void ConvertI420ToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                       std::uint32_t height, std::uint8_t* dst, bool yv12, bool bt709) {
    const std::size_t ySize = static_cast<std::size_t>(stride) * height;
    const std::uint32_t cStride = stride / 2;
    const std::uint8_t* plane1 = src + ySize;
    const std::uint8_t* plane2 = plane1 + static_cast<std::size_t>(cStride) * (height / 2);
    const std::uint8_t* uPlane = yv12 ? plane2 : plane1;
    const std::uint8_t* vPlane = yv12 ? plane1 : plane2;
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* luma = src + static_cast<std::size_t>(y) * stride;
        const std::uint8_t* uRow = uPlane + static_cast<std::size_t>(y / 2) * cStride;
        const std::uint8_t* vRow = vPlane + static_cast<std::size_t>(y / 2) * cStride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 0; x < width; ++x) {
            PutPixel(out + x * 4, luma[x], uRow[x / 2], vRow[x / 2], bt709);
        }
    }
}

void ConvertRgb24ToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                        std::uint32_t height, std::uint8_t* dst) {
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 0; x < width; ++x) {
            out[x * 4 + 0] = row[x * 3 + 0];  // B
            out[x * 4 + 1] = row[x * 3 + 1];  // G
            out[x * 4 + 2] = row[x * 3 + 2];  // R
            out[x * 4 + 3] = 255;
        }
    }
}

void ConvertRgb32ToBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
                        std::uint32_t height, std::uint8_t* dst) {
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* row = src + static_cast<std::size_t>(y) * stride;
        std::uint8_t* out = dst + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 0; x < width; ++x) {
            out[x * 4 + 0] = row[x * 4 + 0];
            out[x * 4 + 1] = row[x * 4 + 1];
            out[x * 4 + 2] = row[x * 4 + 2];
            out[x * 4 + 3] = 255;  // ignore X channel
        }
    }
}

void CopyBgra(const std::uint8_t* src, std::uint32_t stride, std::uint32_t width,
              std::uint32_t height, std::uint8_t* dst) {
    for (std::uint32_t y = 0; y < height; ++y) {
        std::memcpy(dst + static_cast<std::size_t>(y) * width * 4,
                    src + static_cast<std::size_t>(y) * stride,
                    static_cast<std::size_t>(width) * 4);
    }
}

bool ConvertToBgra(const Frame& frame, std::vector<std::uint8_t>& out,
                   std::uint32_t& outStride, const ConverterOptions& opts) {
    const FrameFormat& fmt = frame.format;
    if (!fmt.Valid()) return false;
    const PixelFormat p = PixelFormatFromFourCC(fmt.fourcc);
    if (p == PixelFormat::Unknown) return false;

    if (p == PixelFormat::MJPEG) {
        if (!opts.jpeg) return false;
        std::uint32_t w = 0, h = 0;
        if (!opts.jpeg(frame.data.data(), frame.data.size(), out, w, h)) return false;
        if (w == 0 || h == 0) return false;
        outStride = w * 4;
        return out.size() >= static_cast<std::size_t>(outStride) * h;
    }

    const std::uint32_t stride = frame.stride ? frame.stride : DefaultStride(fmt);
    if (stride == 0) return false;
    const std::size_t lumaBytes = static_cast<std::size_t>(stride) * fmt.height;
    const std::size_t needed = IsPlanar(p) ? lumaBytes + lumaBytes / 2 : lumaBytes;
    if (needed == 0 || frame.data.size() < needed) return false;

    const std::size_t dstSize = static_cast<std::size_t>(fmt.width) * fmt.height * 4;
    out.resize(dstSize);
    outStride = fmt.width * 4;

    switch (p) {
        case PixelFormat::YUY2:
            ConvertYuy2ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data(), opts.bt709);
            break;
        case PixelFormat::UYVY:
            ConvertUyvyToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data(), opts.bt709);
            break;
        case PixelFormat::NV12:
            ConvertNv12ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data(), opts.bt709);
            break;
        case PixelFormat::I420:
            ConvertI420ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data(), false,
                              opts.bt709);
            break;
        case PixelFormat::YV12:
            ConvertI420ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data(), true,
                              opts.bt709);
            break;
        case PixelFormat::RGB24:
            ConvertRgb24ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data());
            break;
        case PixelFormat::RGB32:
            ConvertRgb32ToBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data());
            break;
        case PixelFormat::BGRA:
            CopyBgra(frame.data.data(), stride, fmt.width, fmt.height, out.data());
            break;
        default: return false;
    }
    return true;
}

}  // namespace fpv
