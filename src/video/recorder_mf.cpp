// SPDX-License-Identifier: GPL-3.0-or-later
// MP4 recording through the Media Foundation SinkWriter: H.264 video (hardware
// encoder when Windows exposes one, otherwise the inbox software MFT) plus AAC
// audio from WASAPI. No FFmpeg: the whole muxer+encoder stack is OS-provided,
// which is what keeps the portable distribution tiny.
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "fpv/video/audio_capture.hpp"

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>

namespace fpv {

using Microsoft::WRL::ComPtr;

namespace {

class MfRecorder final : public IRecorder {
public:
    ~MfRecorder() override { Stop(); }

    bool Start(const RecordConfig& config) override {
        Stop();
        config_ = config;
        error_.clear();
        nextTimestamp_ = 0;
        audioTimestamp_ = 0;

        if (config.width == 0 || config.height == 0) {
            return Fail("invalid frame size for recording");
        }

        const std::wstring path = Utf8ToWideLocal(config.path);
        HRESULT hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr,
                                               writer_.GetAddressOf());
        if (FAILED(hr)) {
            return Fail("MFCreateSinkWriterFromURL failed (0x" +
                        std::to_string(static_cast<long>(hr)) +
                        ") - check that the folder exists and is writable");
        }

        if (!AddVideoStream()) return false;
        if (config.withAudio && !AddAudioStream()) {
            FPV_LOGW_C("record", "continuing without audio: %s", error_.c_str());
            error_.clear();
            hasAudio_ = false;
        }

        hr = writer_->BeginWriting();
        if (FAILED(hr)) return Fail("BeginWriting failed");

        recording_.store(true);
        FPV_LOGI_C("record", "MP4 open: %s (%ux%u @ %.2f fps, audio=%s)", config.path.c_str(),
                   config.width, config.height, config.fps, hasAudio_ ? "yes" : "no");
        return true;
    }

    void Stop() override {
        if (audio_) {
            audio_->Stop();
            audio_.reset();
        }
        hasAudio_ = false;
        if (writer_ && recording_.load()) writer_->Finalize();
        writer_.Reset();
        recording_.store(false);
    }

    [[nodiscard]] bool IsRecording() const override { return recording_.load(); }

    bool WriteFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                    std::uint32_t stride, std::int64_t timestampUs) override {
        if (!recording_.load() || !writer_ || !bgra || width == 0 || height == 0) return false;
        std::lock_guard<std::mutex> lock(mutex_);

        const std::uint32_t rowBytes = width * 4;
        if (stride == 0) stride = rowBytes;

        ComPtr<IMFMediaBuffer> buffer;
        HRESULT hr = MFCreateMemoryBuffer(rowBytes * height, buffer.GetAddressOf());
        if (FAILED(hr)) return false;
        BYTE* dst = nullptr;
        hr = buffer->Lock(&dst, nullptr, nullptr);
        if (FAILED(hr) || !dst) return false;
        for (std::uint32_t y = 0; y < height; ++y) {
            std::memcpy(dst + static_cast<std::size_t>(y) * rowBytes,
                        bgra + static_cast<std::size_t>(y) * stride, rowBytes);
        }
        buffer->Unlock();
        buffer->SetCurrentLength(rowBytes * height);

        ComPtr<IMFSample> sample;
        MFCreateSample(sample.GetAddressOf());
        sample->AddBuffer(buffer.Get());

        const LONGLONG first = timestampUs > 0 ? timestampUs * 10 : 0;
        const LONGLONG duration = static_cast<LONGLONG>(1e7 / std::max(1.0, config_.fps));
        const LONGLONG start = nextTimestamp_ > 0 ? nextTimestamp_ : first;
        sample->SetSampleTime(start);
        sample->SetSampleDuration(duration);
        nextTimestamp_ = start + duration;

        return SUCCEEDED(writer_->WriteSample(videoStream_, sample.Get()));
    }

    [[nodiscard]] std::string LastError() const override { return error_; }

private:
    static std::wstring Utf8ToWideLocal(const std::string& s) {
        if (s.empty()) return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
        std::wstring out(n > 1 ? n - 1 : 0, L'\0');
        if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
        return out;
    }

    bool Fail(const std::string& message) {
        error_ = message;
        FPV_LOGE_C("record", "%s", message.c_str());
        return false;
    }

    bool AddVideoStream() {
        ComPtr<IMFMediaType> input;
        MFCreateMediaType(input.GetAddressOf());
        input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        input->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        input->SetUINT32(MF_MT_DEFAULT_STRIDE, config_.width * 4);
        MFSetAttributeSize(input.Get(), MF_MT_FRAME_SIZE, config_.width, config_.height);
        MFSetAttributeRatio(input.Get(), MF_MT_FRAME_RATE, FpsNum(), FpsDen());

        ComPtr<IMFMediaType> output;
        MFCreateMediaType(output.GetAddressOf());
        output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        output->SetUINT32(MF_MT_AVG_BITRATE, config_.bitrateKbps * 1000);
        output->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
        MFSetAttributeSize(output.Get(), MF_MT_FRAME_SIZE, config_.width, config_.height);
        MFSetAttributeRatio(output.Get(), MF_MT_FRAME_RATE, FpsNum(), FpsDen());
        MFSetAttributeRatio(output.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        HRESULT hr = writer_->AddStream(output.Get(), &videoStream_);
        if (FAILED(hr)) {
            return Fail("AddStream(H.264) failed - is an H.264 encoder MFT present?");
        }
        hr = writer_->SetInputMediaType(videoStream_, input.Get(), nullptr);
        if (FAILED(hr)) {
            return Fail("SetInputMediaType(RGB32) failed (0x" +
                        std::to_string(static_cast<long>(hr)) + ")");
        }
        return true;
    }

    bool AddAudioStream() {
        auto audio = CreateWasapiCapture();
        if (!audio) return Fail("no audio capture backend");

        if (!audio->Start([this](const std::int16_t* pcm, std::size_t frames,
                                 std::uint32_t channels, std::uint32_t sampleRate,
                                 std::int64_t) {
                OnAudio(pcm, frames, channels, sampleRate);
            })) {
            return Fail("WASAPI capture: " + audio->LastError());
        }

        // The inbox MF AAC encoder only accepts 44.1/48 kHz endpoints.
        const std::uint32_t rate = audio->SampleRate();
        const std::uint32_t channels = audio->Channels();
        if (rate != 44100 && rate != 48000) {
            audio->Stop();
            return Fail("audio endpoint is " + std::to_string(rate) +
                        " Hz; the MF AAC encoder needs 44100 or 48000");
        }

        ComPtr<IMFMediaType> input;
        MFCreateMediaType(input.GetAddressOf());
        input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels);
        input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * channels * 2);
        input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, channels * 2);
        input->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);

        ComPtr<IMFMediaType> output;
        MFCreateMediaType(output.GetAddressOf());
        output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels);
        output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000);
        output->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);

        HRESULT hr = writer_->AddStream(output.Get(), &audioStream_);
        if (FAILED(hr)) return Fail("AddStream(AAC) failed");
        hr = writer_->SetInputMediaType(audioStream_, input.Get(), nullptr);
        if (FAILED(hr)) return Fail("SetInputMediaType(PCM) failed");

        audio_ = std::move(audio);
        hasAudio_ = true;
        return true;
    }

    void OnAudio(const std::int16_t* pcm, std::size_t frames, std::uint32_t channels,
                 std::uint32_t sampleRate) {
        if (!recording_.load() || !writer_ || !hasAudio_ || !pcm || frames == 0) return;
        std::lock_guard<std::mutex> lock(mutex_);

        const std::uint32_t bytes = static_cast<std::uint32_t>(frames * channels * 2);
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(MFCreateMemoryBuffer(bytes, buffer.GetAddressOf()))) return;
        BYTE* dst = nullptr;
        if (FAILED(buffer->Lock(&dst, nullptr, nullptr)) || !dst) return;
        std::memcpy(dst, pcm, bytes);
        buffer->Unlock();
        buffer->SetCurrentLength(bytes);

        ComPtr<IMFSample> sample;
        MFCreateSample(sample.GetAddressOf());
        sample->AddBuffer(buffer.Get());
        const LONGLONG duration =
            static_cast<LONGLONG>(10'000'000.0 * static_cast<double>(frames) /
                                  static_cast<double>(sampleRate));
        sample->SetSampleTime(audioTimestamp_);
        sample->SetSampleDuration(duration);
        audioTimestamp_ += duration;
        writer_->WriteSample(audioStream_, sample.Get());
    }

    std::uint32_t FpsNum() const {
        const double fps = config_.fps > 0 ? config_.fps : 25.0;
        return static_cast<std::uint32_t>(fps * 1000.0 + 0.5);
    }
    std::uint32_t FpsDen() const { return 1000; }

    RecordConfig config_{};
    ComPtr<IMFSinkWriter> writer_;
    std::unique_ptr<IAudioCapture> audio_;
    DWORD videoStream_ = 0;
    DWORD audioStream_ = 0;
    bool hasAudio_ = false;
    LONGLONG nextTimestamp_ = 0;
    LONGLONG audioTimestamp_ = 0;
    std::atomic<bool> recording_{false};
    std::string error_;
    std::mutex mutex_;
};

}  // namespace

RecorderPtr CreateMfRecorder() { return std::make_unique<MfRecorder>(); }

bool HardwareH264Available() {
    const MFT_REGISTER_TYPE_INFO inType{MFMediaType_Video, MFVideoFormat_RGB32};
    const MFT_REGISTER_TYPE_INFO outType{MFMediaType_Video, MFVideoFormat_H264};
    IMFActivate** activates = nullptr;
    UINT32 count = 0;
    const HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE, &inType,
                                 &outType, &activates, &count);
    if (SUCCEEDED(hr) && activates) {
        for (UINT32 i = 0; i < count; ++i) activates[i]->Release();
        CoTaskMemFree(activates);
    }
    return SUCCEEDED(hr) && count > 0;
}

}  // namespace fpv
