// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/services.hpp"

#include "fpv/platform/factories.hpp"

namespace fpv {

#if !defined(_WIN32) || defined(FPV_HEADLESS)
namespace {

const PlatformServices kMockServices{
    "headless-mock",
    EnumerateMockSources,
    [](const SourceDescriptor&) -> VideoSourcePtr { return CreateMockVideoSource(); },
    CreateNullRecorder,
    CreateNullRenderer,
    CreateMockWindow,
    CreateConsoleUi,
    false,  // sdrStreamingAvailable
    false,  // sdrBuild
};

}  // namespace

const PlatformServices& Services() { return kMockServices; }
#endif

}  // namespace fpv
