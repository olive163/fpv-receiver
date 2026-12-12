// SPDX-License-Identifier: GPL-3.0-or-later
// RTL-SDR source. Two build modes:
//   FPV_HAVE_RTLSDR  -> real I/Q streaming via librtlsdr (vcpkg 'sdr' feature),
//                       raw --dump-iq capture plus a live spectrum/waterfall.
//   otherwise        -> explicit stub: the dongle is still listed (SetupAPI) but
//                       opening it reports what is missing instead of failing silently.
// Full analogue TV demodulation is a planned stage, see docs/ARCHITECTURE.md.
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "fpv/sdr/demod/demod_pipeline.hpp"

#include <atomic>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef FPV_HAVE_RTLSDR
#include <rtl-sdr.h>
#endif

namespace fpv {

namespace {

#ifdef FPV_HAVE_RTLSDR

class RtlSdrSource final : public IVideoSource {
public:
    RtlSdrSource() {
        demod::DemodPipeline::Config cfg;
        cfg.width = 640;
        cfg.height = 480;
        cfg.fftSize = 512;
        pipeline_ = std::make_unique<demod::DemodPipeline>(cfg);
    }

    ~RtlSdrSource() override { Stop(); }

    bool Start(const SourceDescriptor& device, const CaptureConfig& config,
               FrameQueue& queue) override {
        Stop();
        queue_ = &queue;
        index_ = device.sdrIndex < 0 ? 0 : device.sdrIndex;

        if (rtlsdr_get_device_count() == 0) {
            status_ = "no RTL-SDR devices found";
            return false;
        }
        if (rtlsdr_open(&device_, static_cast<uint32_t>(index_)) < 0 || !device_) {
            status_ =
                "cannot open the dongle: install the WinUSB driver with Zadig "
                "(docs/SDR_SETUP.md), close rtl_tcp/SDR# first";
            FPV_LOGE_C("sdr", "%s", status_.c_str());
            return false;
        }
        rtlsdr_set_sample_rate(device_, config.sdrSampleRate);
        rtlsdr_set_center_freq(device_,
                               static_cast<uint32_t>(config.sdrCenterFreqMhz * 1000000.0));
        rtlsdr_set_tuner_gain_mode(device_, 0);  // AGC: keeps gain handling out of the MVP
        rtlsdr_reset_buffer(device_);

        if (!config.iqDumpPath.empty()) {
            dump_.open(config.iqDumpPath, std::ios::binary | std::ios::trunc);
            if (dump_) {
                FPV_LOGI_C("sdr", "raw I/Q dump -> %s", config.iqDumpPath.c_str());
            }
        }

        format_ = {kFourCC_BGRA, pipeline_->Width(), pipeline_->Height(), {25, 1}};
        stop_.store(false);
        running_.store(true);
        thread_ = std::thread([this] { Run(); });
        FPV_LOGI_C("sdr", "streaming %s @ %.1f MHz", device.displayName.c_str(),
                   config.sdrCenterFreqMhz);
        return true;
    }

    void Stop() override {
        if (device_) {
            stop_.store(true);
            rtlsdr_cancel_async(device_);
        }
        if (thread_.joinable()) thread_.join();
        if (dump_.is_open()) dump_.close();
        if (device_) {
            rtlsdr_close(device_);
            device_ = nullptr;
        }
        running_.store(false);
        queue_ = nullptr;
    }

    [[nodiscard]] bool IsRunning() const override { return running_.load(); }

    bool ApplyStandard(VideoStandard) override {
        status_ = "The SDR path is standard-agnostic: PAL/NTSC/SECAM demodulation is "
                  "not implemented in the MVP (raw I/Q only).";
        return false;
    }

    [[nodiscard]] FrameFormat ActiveFormat() const override { return format_; }
    [[nodiscard]] std::string Status() const override { return status_; }
    [[nodiscard]] float SignalLevel() const override { return level_.load(); }

private:
    static void AsyncCallback(unsigned char* buffer, uint32_t length, void* context) {
        static_cast<RtlSdrSource*>(context)->OnIq(buffer, length);
    }

    void Run() {
        const char* name = rtlsdr_get_device_name(static_cast<uint32_t>(index_));
        status_ = std::string("raw I/Q stream: ") + (name ? name : "RTL-SDR");
        rtlsdr_read_async(device_, &RtlSdrSource::AsyncCallback, this, 0, 16 * 16384);
        running_.store(false);
    }

    void OnIq(unsigned char* buffer, uint32_t length) {
        if (stop_.load() || !buffer || length == 0) return;

        if (dump_.is_open()) {
            dump_.write(reinterpret_cast<const char*>(buffer), length);
        }
        if (pipeline_ && pipeline_->ProcessIq(buffer, length)) {
            level_.store(pipeline_->SignalLevel());
            if (!queue_) return;
            Frame frame;
            frame.format = format_;
            frame.stride = pipeline_->Width() * 4;
            frame.sequence = sequence_++;
            frame.data = pipeline_->Bgra();  // 640*480*4 ~= 1.2 MB per update
            if (queue_) queue_->Push(std::move(frame));
        }
    }

    rtlsdr_dev_t* device_ = nullptr;
    int index_ = 0;
    std::unique_ptr<demod::DemodPipeline> pipeline_;
    FrameQueue* queue_ = nullptr;
    FrameFormat format_;
    std::ofstream dump_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
    std::atomic<float> level_{0.0f};
    std::uint64_t sequence_ = 0;
    std::string status_;
};

#else  // !FPV_HAVE_RTLSDR

/// Detection-only build: honest about what is missing instead of pretending.
class RtlSdrStubSource final : public IVideoSource {
public:
    bool Start(const SourceDescriptor&, const CaptureConfig&, FrameQueue&) override {
        status_ =
            "This build has no librtlsdr: RTL-SDR devices are listed but I/Q streaming is "
            "unavailable. Build with -DFPV_ENABLE_SDR=ON (vcpkg feature 'sdr').";
        FPV_LOGW_C("sdr", "%s", status_.c_str());
        return false;
    }
    void Stop() override {}
    [[nodiscard]] bool IsRunning() const override { return false; }
    bool ApplyStandard(VideoStandard) override { return false; }
    [[nodiscard]] FrameFormat ActiveFormat() const override { return {}; }
    [[nodiscard]] std::string Status() const override { return status_; }
    [[nodiscard]] float SignalLevel() const override { return -1.0f; }

private:
    std::string status_;
};

#endif

}  // namespace

VideoSourcePtr CreateRtlSdrVideoSource() {
#ifdef FPV_HAVE_RTLSDR
    return std::make_unique<RtlSdrSource>();
#else
    return std::make_unique<RtlSdrStubSource>();
#endif
}

}  // namespace fpv
