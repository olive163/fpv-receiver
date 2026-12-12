// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace fpv {

/// PCM16 interleaved audio, delivered from the WASAPI capture thread.
using AudioFrameCallback =
    std::function<void(const std::int16_t* pcm, std::size_t frames, std::uint32_t channels,
                       std::uint32_t sampleRate, std::int64_t timestampUs)>;

class IAudioCapture {
public:
    virtual ~IAudioCapture() = default;
    virtual bool Start(AudioFrameCallback callback) = 0;
    virtual void Stop() = 0;
    [[nodiscard]] virtual bool IsRunning() const = 0;
    [[nodiscard]] virtual std::uint32_t SampleRate() const = 0;
    [[nodiscard]] virtual std::uint32_t Channels() const = 0;
    [[nodiscard]] virtual std::string LastError() const = 0;
};

std::unique_ptr<IAudioCapture> CreateWasapiCapture();

}  // namespace fpv
