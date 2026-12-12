// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/platform/iwindow.hpp"
#include "fpv/render/irenderer.hpp"
#include "fpv/ui/iui.hpp"
#include "fpv/video/irecorder.hpp"
#include "fpv/video/ivideo_source.hpp"

#include <vector>

namespace fpv {

// ---------------------------------------------------------------------------
// Available on every platform (also used by --demo / --headless on Windows).
// ---------------------------------------------------------------------------
std::vector<SourceDescriptor> EnumerateMockSources();
VideoSourcePtr CreateMockVideoSource();
RecorderPtr CreateNullRecorder();
RendererPtr CreateNullRenderer();
WindowPtr CreateMockWindow();
UiPtr CreateConsoleUi();

#ifdef _WIN32
// ---------------------------------------------------------------------------
// Windows implementations.
// ---------------------------------------------------------------------------
std::vector<SourceDescriptor> EnumerateWindowsSources();
std::vector<SourceDescriptor> EnumerateMfSources();
std::vector<SourceDescriptor> EnumerateDshowSources();
std::vector<SourceDescriptor> EnumerateRtlSdrDevices();  ///< SetupAPI, no DLL needed

VideoSourcePtr CreateMfVideoSource();
VideoSourcePtr CreateDshowVideoSource();
VideoSourcePtr CreateRtlSdrVideoSource();  ///< real stream or an explicit stub

RecorderPtr CreateMfRecorder();
RendererPtr CreateD3D11Renderer();
WindowPtr CreateWin32Window();
UiPtr CreateImGuiUi();
#endif

}  // namespace fpv
