// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/factories.hpp"

#include "fpv/core/log.hpp"

#include <fstream>

namespace fpv {
namespace {

/// Headless stub: exercises the IRecorder contract without pretending to write
/// an MP4. Real H.264 muxing lives in recorder_mf.cpp (Windows build only).
class NullRecorder final : public IRecorder {
public:
    bool Start(const RecordConfig& config) override {
        config_ = config;
        recording_ = true;
        frames_ = 0;
        error_.clear();
        FPV_LOGW_C("record", "MP4 recording is only available in the Windows build; "
                             "writing a frame counter instead");
        return true;
    }

    void Stop() override {
        if (!recording_) return;
        std::ofstream f(config_.path + ".frames.txt");
        if (f) f << "frames=" << frames_ << " width=" << config_.width
                 << " height=" << config_.height << " fps=" << config_.fps << '\n';
        recording_ = false;
    }

    [[nodiscard]] bool IsRecording() const override { return recording_; }

    bool WriteFrame(const std::uint8_t*, std::uint32_t, std::uint32_t, std::uint32_t,
                    std::int64_t) override {
        if (!recording_) return false;
        ++frames_;
        return true;
    }

    [[nodiscard]] std::string LastError() const override { return error_; }

private:
    RecordConfig config_{};
    bool recording_ = false;
    std::uint64_t frames_ = 0;
    std::string error_;
};

}  // namespace

RecorderPtr CreateNullRecorder() { return std::make_unique<NullRecorder>(); }

}  // namespace fpv
