// SPDX-License-Identifier: GPL-3.0-or-later
// Windows service table: wires the platform implementations into Application.
#include "fpv/platform/services.hpp"

#include "fpv/platform/factories.hpp"

namespace fpv {

#ifdef _WIN32

namespace {

VideoSourcePtr CreateSourceForDevice(const SourceDescriptor& device) {
    switch (device.kind) {
        case SourceKind::MediaFoundation: return CreateMfVideoSource();
        case SourceKind::DirectShow: return CreateDshowVideoSource();
        case SourceKind::RtlSdr: return CreateRtlSdrVideoSource();
        case SourceKind::Mock: return CreateMockVideoSource();
        default: return nullptr;
    }
}

#ifdef FPV_HAVE_RTLSDR
constexpr bool kSdrStreaming = true;
#else
constexpr bool kSdrStreaming = false;
#endif

#ifdef FPV_SDR_BUILD
constexpr bool kSdrBuild = true;
#else
constexpr bool kSdrBuild = false;
#endif

const PlatformServices kWindowsServices{
    "windows",
    EnumerateWindowsSources,
    CreateSourceForDevice,
    CreateMfRecorder,
    CreateD3D11Renderer,
    CreateWin32Window,
    CreateImGuiUi,
    kSdrStreaming,
    kSdrBuild,
};

}  // namespace

const PlatformServices& Services() { return kWindowsServices; }

#endif  // _WIN32

}  // namespace fpv
