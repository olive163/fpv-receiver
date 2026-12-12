// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/frame_format.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace fpv {

std::string FourCCToString(std::uint32_t fourcc) {
    switch (fourcc) {
        case 0: return "NONE";
        case kFourCC_RGB24: return "RGB24";
        case kFourCC_RGB32: return "RGB32";
        default: break;
    }
    std::string out(4, ' ');
    for (unsigned i = 0; i < 4; ++i) {
        const auto c = static_cast<unsigned char>((fourcc >> (8 * i)) & 0xFFu);
        if (c < 0x20 || c > 0x7E) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "0x%08X", fourcc);
            return buf;
        }
        out[i] = static_cast<char>(c);
    }
    return out;
}

std::uint32_t FourCCFromString(std::string_view name) noexcept {
    std::string s(name);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    if (s == "RGB24" || s == "RGB" || s == "BGR24" || s == "24") return kFourCC_RGB24;
    if (s == "RGB32" || s == "BGRX" || s == "XRGB" || s == "32") return kFourCC_RGB32;
    if (s == "BGRA") return kFourCC_BGRA;
    if (s == "YUYV" || s == "YUNV" || s == "YUY2") return kFourCC_YUY2;
    if (s == "UYVY" || s == "UYNV") return kFourCC_UYVY;
    if (s == "MJPEG" || s == "JPEG" || s == "MJPG") return kFourCC_MJPG;
    if (s == "IYUV" || s == "I420") return kFourCC_I420;
    // NV21 is deliberately NOT recognised: its swapped chroma would silently
    // produce wrong colours. Capture backends must negotiate NV12 instead.
    if (s.size() == 4) return MakeFourCC(s);
    return 0;
}

PixelFormat PixelFormatFromFourCC(std::uint32_t fourcc) noexcept {
    switch (fourcc) {
        case kFourCC_RGB24: return PixelFormat::RGB24;
        case kFourCC_RGB32: return PixelFormat::RGB32;
        case kFourCC_BGRA: return PixelFormat::BGRA;
        case kFourCC_YUY2: return PixelFormat::YUY2;
        case kFourCC_UYVY: return PixelFormat::UYVY;
        case kFourCC_NV12: return PixelFormat::NV12;
        case kFourCC_I420: return PixelFormat::I420;
        case kFourCC_YV12: return PixelFormat::YV12;
        case kFourCC_MJPG: return PixelFormat::MJPEG;
        default: return PixelFormat::Unknown;
    }
}

std::uint32_t FourCCFromPixelFormat(PixelFormat f) noexcept {
    switch (f) {
        case PixelFormat::RGB24: return kFourCC_RGB24;
        case PixelFormat::RGB32: return kFourCC_RGB32;
        case PixelFormat::BGRA: return kFourCC_BGRA;
        case PixelFormat::YUY2: return kFourCC_YUY2;
        case PixelFormat::UYVY: return kFourCC_UYVY;
        case PixelFormat::NV12: return kFourCC_NV12;
        case PixelFormat::I420: return kFourCC_I420;
        case PixelFormat::YV12: return kFourCC_YV12;
        case PixelFormat::MJPEG: return kFourCC_MJPG;
        default: return 0;
    }
}

bool IsCompressed(PixelFormat f) noexcept { return f == PixelFormat::MJPEG; }
bool IsVariableSize(PixelFormat f) noexcept { return f == PixelFormat::MJPEG || f == PixelFormat::Unknown; }

bool IsPlanar(PixelFormat f) noexcept {
    return f == PixelFormat::NV12 || f == PixelFormat::I420 || f == PixelFormat::YV12;
}

std::uint32_t BitsPerPixel(PixelFormat f) noexcept {
    switch (f) {
        case PixelFormat::RGB24: return 24;
        case PixelFormat::RGB32:
        case PixelFormat::BGRA: return 32;
        case PixelFormat::YUY2:
        case PixelFormat::UYVY: return 16;
        case PixelFormat::NV12:
        case PixelFormat::I420:
        case PixelFormat::YV12: return 12;
        default: return 0;  // MJPEG / unknown
    }
}

std::uint32_t DefaultStride(const FrameFormat& f) noexcept {
    const PixelFormat p = PixelFormatFromFourCC(f.fourcc);
    switch (p) {
        case PixelFormat::RGB24: return ((f.width * 3u + 3u) / 4u) * 4u;  // DWORD aligned
        case PixelFormat::RGB32:
        case PixelFormat::BGRA: return f.width * 4u;
        case PixelFormat::YUY2:
        case PixelFormat::UYVY: return f.width * 2u;
        case PixelFormat::NV12:
        case PixelFormat::I420:
        case PixelFormat::YV12: return f.width;  // luma plane pitch
        case PixelFormat::MJPEG:
        case PixelFormat::Unknown: return 0;
    }
    return 0;
}

std::size_t FrameBytes(const FrameFormat& f) noexcept {
    const PixelFormat p = PixelFormatFromFourCC(f.fourcc);
    if (!f.Valid() || IsVariableSize(p)) return 0;
    const std::uint32_t stride = DefaultStride(f);
    const std::size_t base = static_cast<std::size_t>(stride) * f.height;
    if (IsPlanar(p)) return base + base / 2;  // 4:2:0 => 1.5 bytes per pixel
    return base;
}

std::size_t PlaneOffset(const FrameFormat& f, unsigned plane) noexcept {
    const PixelFormat p = PixelFormatFromFourCC(f.fourcc);
    if (plane == 0 || !IsPlanar(p)) return 0;
    const std::size_t ySize = static_cast<std::size_t>(DefaultStride(f)) * f.height;
    if (p == PixelFormat::NV12) {
        // NV12 has a single interleaved UV plane: planes 1 and 2 address it.
        return ySize;
    }
    if (plane == 1) return ySize;
    if (plane == 2) return ySize + ySize / 4;  // I420/YV12 V plane
    return 0;
}

static bool Near(double a, double b) noexcept { return std::abs(a - b) < 0.6; }

VideoStandard GuessStandardFromGeometry(std::uint32_t height, double fps) noexcept {
    if (fps <= 0.0) {
        if (height >= 576) return VideoStandard::PAL;   // 625 lines (or SECAM, ambiguous)
        if (height > 0 && height <= 486) return VideoStandard::NTSC;
        return VideoStandard::Unknown;
    }
    const bool palRate = Near(fps, 25.0) || Near(fps, 50.0);
    const bool ntscRate = Near(fps, 29.97) || Near(fps, 30.0) || Near(fps, 59.94) ||
                          Near(fps, 60.0);
    if (height >= 576 && palRate) return VideoStandard::PAL;
    if (height <= 486 && ntscRate) return VideoStandard::NTSC;
    if (palRate) return VideoStandard::PAL;
    if (ntscRate) return VideoStandard::NTSC;
    return VideoStandard::Unknown;
}

int SelectBestFormat(const std::vector<FrameFormat>& formats, std::uint32_t desiredWidth,
                     std::uint32_t desiredHeight, double desiredFps) noexcept {
    int best = -1;
    double bestScore = std::numeric_limits<double>::max();
    const bool anyResolution = desiredWidth == 0 || desiredHeight == 0;

    for (std::size_t i = 0; i < formats.size(); ++i) {
        const FrameFormat& f = formats[i];
        if (!f.Valid()) continue;
        const PixelFormat p = PixelFormatFromFourCC(f.fourcc);
        double score;
        if (anyResolution) {
            // No preference: largest raw frame wins; compressed only as last resort.
            score = -static_cast<double>(f.width) * f.height / 1000.0;
            if (IsCompressed(p)) score += 1e6;
        } else {
            const double dw = static_cast<double>(f.width) - desiredWidth;
            const double dh = static_cast<double>(f.height) - desiredHeight;
            score = std::abs(dw) + std::abs(dh);
            if (desiredFps > 0.0) score += std::abs(f.fps.ToDouble() - desiredFps) * 10.0;
            // MJPEG costs one decode pass and adds latency: small tie-breaker only.
            if (IsCompressed(p)) score += 15.0;
        }
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool ParseFormatString(std::string_view text, FrameFormat& out) noexcept {
    if (text.empty()) return false;
    std::string s(text);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    std::string fourcc;
    const auto colon = s.find(':');
    std::string geometry;
    if (colon != std::string::npos) {
        fourcc = s.substr(0, colon);
        geometry = s.substr(colon + 1);
    } else {
        geometry = s;
    }

    unsigned w = 0, h = 0;
    double fps = 0.0;
    if (std::sscanf(geometry.c_str(), "%ux%u@%lf", &w, &h, &fps) < 2) {
        if (std::sscanf(geometry.c_str(), "%uX%u@%lf", &w, &h, &fps) < 2) return false;
    }
    if (w == 0 || h == 0 || w > 8192 || h > 8192) return false;

    out.width = w;
    out.height = h;
    if (fps > 0.0 && fps < 1000.0) {
        // Store frame rate with a small-integer denominator whenever possible.
        if (std::abs(fps - 25.0) < 0.01) out.fps = {25, 1};
        else if (std::abs(fps - 30.0) < 0.01) out.fps = {30, 1};
        else if (std::abs(fps - 29.97) < 0.01) out.fps = {30000, 1001};
        else if (std::abs(fps - 50.0) < 0.01) out.fps = {50, 1};
        else if (std::abs(fps - 60.0) < 0.01) out.fps = {60, 1};
        else out.fps = {static_cast<std::int32_t>(fps * 1000.0 + 0.5), 1000};
    } else {
        out.fps = {0, 1};
    }

    out.fourcc = fourcc.empty() ? FourCCFromString("YUY2") : FourCCFromString(fourcc);
    return out.fourcc != 0;
}

}  // namespace fpv
