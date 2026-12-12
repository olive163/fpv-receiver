// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/frame_queue.hpp"
#include "fpv/core/types.hpp"

#include <memory>
#include <string>

namespace fpv {

struct CaptureConfig {
    FrameFormat requested;  ///< fourcc == 0 => let the driver choose
    VideoStandard standard = VideoStandard::Auto;
    std::uint32_t bufferFrames = 2;
    std::string iqDumpPath;                  ///< --dump-iq for the RTL-SDR debug path
    std::uint32_t sdrSampleRate = 2400000;  ///< 2.4 MS/s is enough for 6..8 MHz TV channel
    double sdrCenterFreqMhz = 5800.0;       ///< default FPV band centre
};

/// The architectural seam: UVC/MF, DirectShow, RTL-SDR and the demo generator all
/// implement this. Adding a new receiver never touches the UI or the recorder.
class IVideoSource {
public:
    virtual ~IVideoSource() = default;

    /// Starts an internal capture thread that pushes frames into `queue`.
    virtual bool Start(const SourceDescriptor& device, const CaptureConfig& config,
                       FrameQueue& queue) = 0;
    virtual void Stop() = 0;
    [[nodiscard]] virtual bool IsRunning() const = 0;

    /// Returns false when the driver cannot switch the standard programmatically.
    virtual bool ApplyStandard(VideoStandard standard) = 0;
    [[nodiscard]] virtual FrameFormat ActiveFormat() const = 0;
    [[nodiscard]] virtual std::string Status() const = 0;
    /// 0.0 .. 1.0, or a negative value when the source cannot measure signal.
    [[nodiscard]] virtual float SignalLevel() const = 0;
};

using VideoSourcePtr = std::unique_ptr<IVideoSource>;

}  // namespace fpv
