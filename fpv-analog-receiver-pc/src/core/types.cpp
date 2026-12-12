// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/types.hpp"

#include "fpv/core/frame_format.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace fpv {

std::string FrameFormat::ToString() const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s %ux%u @ %.2f", FourCCToString(fourcc).c_str(), width,
                  height, fps.ToDouble());
    return buf;
}

const char* ToString(VideoStandard v) noexcept {
    switch (v) {
        case VideoStandard::Auto: return "Auto";
        case VideoStandard::PAL: return "PAL";
        case VideoStandard::NTSC: return "NTSC";
        case VideoStandard::SECAM: return "SECAM";
        case VideoStandard::Unknown: return "Unknown";
    }
    return "Unknown";
}

std::string_view VideoStandardShort(VideoStandard v) noexcept {
    switch (v) {
        case VideoStandard::Auto: return "AUTO";
        case VideoStandard::PAL: return "PAL";
        case VideoStandard::NTSC: return "NTSC";
        case VideoStandard::SECAM: return "SECAM";
        case VideoStandard::Unknown: return "---";
    }
    return "---";
}

const char* ToString(SourceKind v) noexcept {
    switch (v) {
        case SourceKind::Unknown: return "Unknown";
        case SourceKind::MediaFoundation: return "Media Foundation";
        case SourceKind::DirectShow: return "DirectShow";
        case SourceKind::RtlSdr: return "RTL-SDR";
        case SourceKind::Mock: return "Demo";
    }
    return "Unknown";
}

const char* ToString(CaptureBackend v) noexcept {
    switch (v) {
        case CaptureBackend::Auto: return "Auto";
        case CaptureBackend::MediaFoundation: return "Media Foundation";
        case CaptureBackend::DirectShow: return "DirectShow";
        case CaptureBackend::Mock: return "Demo";
    }
    return "Auto";
}

const char* ToString(PixelFormat v) noexcept {
    switch (v) {
        case PixelFormat::Unknown: return "Unknown";
        case PixelFormat::RGB24: return "RGB24";
        case PixelFormat::RGB32: return "RGB32";
        case PixelFormat::BGRA: return "BGRA";
        case PixelFormat::YUY2: return "YUY2";
        case PixelFormat::UYVY: return "UYVY";
        case PixelFormat::NV12: return "NV12";
        case PixelFormat::I420: return "I420";
        case PixelFormat::YV12: return "YV12";
        case PixelFormat::MJPEG: return "MJPEG";
    }
    return "Unknown";
}

static std::string Lower(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

VideoStandard VideoStandardFromString(std::string_view s) noexcept {
    const std::string v = Lower(s);
    if (v == "pal" || v == "pal_b" || v == "pal-g" || v == "625") return VideoStandard::PAL;
    if (v == "ntsc" || v == "ntsc_m" || v == "525") return VideoStandard::NTSC;
    if (v == "secam" || v == "secam_b") return VideoStandard::SECAM;
    if (v == "unknown") return VideoStandard::Unknown;
    return VideoStandard::Auto;
}

CaptureBackend CaptureBackendFromString(std::string_view s) noexcept {
    const std::string v = Lower(s);
    if (v == "mf" || v == "mediafoundation" || v == "media_foundation") {
        return CaptureBackend::MediaFoundation;
    }
    if (v == "dshow" || v == "directshow" || v == "ds") return CaptureBackend::DirectShow;
    if (v == "mock" || v == "demo") return CaptureBackend::Mock;
    return CaptureBackend::Auto;
}

}  // namespace fpv
