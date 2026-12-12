// SPDX-License-Identifier: GPL-3.0-or-later
// WASAPI shared-mode capture of the default microphone/line-in endpoint. This is
// what feeds the AAC track of the MP4 recording; no extra audio library needed.
#include "fpv/video/audio_capture.hpp"

#include "fpv/core/log.hpp"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

namespace fpv {

using Microsoft::WRL::ComPtr;

namespace {

class WasapiCapture final : public IAudioCapture {
public:
    ~WasapiCapture() override { Stop(); }

    bool Start(AudioFrameCallback callback) override {
        Stop();
        callback_ = std::move(callback);

        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                      CLSCTX_INPROC_SERVER, IID_PPV_ARGS(enumerator_.GetAddressOf()));
        if (FAILED(hr)) return Fail("MMDeviceEnumerator unavailable");
        hr = enumerator_->GetDefaultAudioEndpoint(eCapture, eMultimedia,
                                                  device_.GetAddressOf());
        if (FAILED(hr)) return Fail("no capture endpoint (microphone disconnected?)");
        hr = device_->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                               reinterpret_cast<void**>(client_.GetAddressOf()));
        if (FAILED(hr)) return Fail("IAudioClient activation failed");

        if (FAILED(client_->GetMixFormat(&mixFormat_)) || !mixFormat_) {
            return Fail("GetMixFormat failed");
        }
        if (!DecodeMixFormat()) return false;

        // 200 ms of buffer headroom; we drain it every few milliseconds.
        const REFERENCE_TIME buffer = 2000000;
        hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, buffer, 0, mixFormat_, nullptr);
        if (FAILED(hr)) return Fail("IAudioClient::Initialize failed");
        hr = client_->GetService(IID_PPV_ARGS(captureClient_.GetAddressOf()));
        if (FAILED(hr)) return Fail("IAudioCaptureClient unavailable");

        running_.store(true);
        thread_ = std::thread([this] { Run(); });
        client_->Start();
        FPV_LOGI_C("audio", "WASAPI capture: %u Hz, %u ch, %u bit", sampleRate_, channels_,
                   bitsPerSample_);
        return true;
    }

    void Stop() override {
        running_.store(false);
        if (thread_.joinable()) thread_.join();
        if (client_) client_->Stop();
        captureClient_.Reset();
        client_.Reset();
        device_.Reset();
        if (mixFormat_) {
            CoTaskMemFree(mixFormat_);
            mixFormat_ = nullptr;
        }
    }

    [[nodiscard]] bool IsRunning() const override { return running_.load(); }
    [[nodiscard]] std::uint32_t SampleRate() const override { return sampleRate_; }
    [[nodiscard]] std::uint32_t Channels() const override { return channels_; }
    [[nodiscard]] std::string LastError() const override { return error_; }

private:
    bool Fail(const char* message) {
        error_ = message;
        FPV_LOGW_C("audio", "%s", message);
        return false;
    }

    bool DecodeMixFormat() {
        WORD tag = mixFormat_->wFormatTag;
        bool isFloat = false;
        bitsPerSample_ = mixFormat_->wBitsPerSample;
        if (tag == WAVE_FORMAT_EXTENSIBLE) {
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mixFormat_);
            isFloat = IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
            const bool pcm = IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_PCM);
            if (!isFloat && !pcm) return Fail("unsupported WAVE_FORMAT_EXTENSIBLE sub-format");
        } else if (tag == WAVE_FORMAT_IEEE_FLOAT) {
            isFloat = true;
        } else if (tag != WAVE_FORMAT_PCM) {
            return Fail("unsupported mix format tag");
        }
        isFloat_ = isFloat;
        if (!(bitsPerSample_ == 16 || (isFloat && bitsPerSample_ == 32))) {
            return Fail("unsupported sample width");
        }
        sampleRate_ = mixFormat_->nSamplesPerSec;
        channels_ = mixFormat_->nChannels;
        return sampleRate_ > 0 && channels_ > 0 && channels_ <= 8;
    }

    void Run() {
        std::vector<std::int16_t> pcm;
        while (running_.load()) {
            UINT32 packetFrames = 0;
            if (FAILED(captureClient_->GetNextPacketSize(&packetFrames))) break;
            if (packetFrames == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            if (FAILED(captureClient_->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) {
                break;
            }
            const std::size_t samples = static_cast<std::size_t>(frames) * channels_;
            pcm.resize(samples, 0);
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && data) {
                if (isFloat_ && bitsPerSample_ == 32) {
                    const auto* src = reinterpret_cast<const float*>(data);
                    for (std::size_t i = 0; i < samples; ++i) {
                        const float v = src[i];
                        pcm[i] = static_cast<std::int16_t>(
                            std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
                    }
                } else {
                    const auto* src = reinterpret_cast<const std::int16_t*>(data);
                    std::memcpy(pcm.data(), src, samples * sizeof(std::int16_t));
                }
            }
            captureClient_->ReleaseBuffer(frames);

            if (callback_ && !pcm.empty()) {
                callback_(pcm.data(), frames, channels_, sampleRate_,
                          std::chrono::duration_cast<std::chrono::microseconds>(
                              std::chrono::steady_clock::now().time_since_epoch())
                              .count());
            }
        }
        running_.store(false);
    }

    ComPtr<IMMDeviceEnumerator> enumerator_;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> captureClient_;
    WAVEFORMATEX* mixFormat_ = nullptr;
    AudioFrameCallback callback_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::uint32_t sampleRate_ = 0;
    std::uint32_t channels_ = 0;
    std::uint32_t bitsPerSample_ = 0;
    bool isFloat_ = false;
    std::string error_;
};

}  // namespace

std::unique_ptr<IAudioCapture> CreateWasapiCapture() {
    return std::make_unique<WasapiCapture>();
}

}  // namespace fpv
