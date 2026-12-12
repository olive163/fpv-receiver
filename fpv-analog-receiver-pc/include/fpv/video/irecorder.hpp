// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace fpv {

struct RecordConfig {
    std::string path;  ///< full path to the .mp4 file
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    double fps = 25.0;
    std::uint32_t bitrateKbps = 6000;
    bool withAudio = true;
};

/// Media Foundation SinkWriter (H.264/AAC) on Windows; a counting stub elsewhere.
class IRecorder {
public:
    virtual ~IRecorder() = default;
    virtual bool Start(const RecordConfig& config) = 0;
    virtual void Stop() = 0;
    [[nodiscard]] virtual bool IsRecording() const = 0;
    /// `bgra` is a tightly packed 32bpp BGRA frame; timestamp in microseconds.
    virtual bool WriteFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                            std::uint32_t stride, std::int64_t timestampUs) = 0;
    [[nodiscard]] virtual std::string LastError() const = 0;
};

using RecorderPtr = std::unique_ptr<IRecorder>;

/// Build "recordings/fpv_YYYYMMDD_HHMMSS.mp4" under `folder`.
std::string MakeRecordingPath(const std::string& folder);

}  // namespace fpv
