// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/types.hpp"
#include "fpv/platform/iwindow.hpp"
#include "fpv/render/irenderer.hpp"
#include "fpv/ui/iui.hpp"
#include "fpv/video/irecorder.hpp"
#include "fpv/video/ivideo_source.hpp"

#include <vector>

namespace fpv {

/// One static table per platform. This is the only place where the build selects
/// between the real Windows implementations and the headless mock ones.
struct PlatformServices {
    const char* name;
    std::vector<SourceDescriptor> (*EnumerateSources)();
    VideoSourcePtr (*CreateSource)(const SourceDescriptor& device);
    RecorderPtr (*CreateRecorder)();
    RendererPtr (*CreateRenderer)();
    WindowPtr (*CreateWindow)();
    UiPtr (*CreateUi)();
    bool sdrStreamingAvailable;
    bool sdrBuild;
};

const PlatformServices& Services();

/// Folder next to the executable; falls back to %LOCALAPPDATA% on Windows when
/// the program directory is read-only (e.g. an unpacked zip inside Program Files).
std::string PortableRoot();

}  // namespace fpv
