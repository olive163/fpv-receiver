// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/sdr/demod/demod_pipeline.hpp"

#include "fpv/sdr/demod/fft.hpp"

#include <algorithm>
#include <cstring>

namespace fpv::demod {

DemodPipeline::DemodPipeline() : DemodPipeline(Config{}) {}

DemodPipeline::DemodPipeline(Config config) : config_(config) {
    if (config_.width == 0) config_.width = 640;
    if (config_.height == 0) config_.height = 480;
    if (config_.fftSize < 64 || (config_.fftSize & (config_.fftSize - 1)) != 0) {
        config_.fftSize = 512;
    }
    bgra_.assign(static_cast<std::size_t>(config_.width) * config_.height * 4, 0);
    for (std::size_t i = 0; i < bgra_.size(); i += 4) {
        bgra_[i] = 32;  // B - dark blue background
        bgra_[i + 3] = 255;
    }
}

bool DemodPipeline::ProcessIq(const std::uint8_t* iq, std::size_t iqBytes) {
    if (!iq || iqBytes == 0) return false;
    level_ = IqPowerLevel(iq, iqBytes);
    const std::vector<float> db = PowerSpectrumDb(iq, iqBytes, config_.fftSize);
    PushRow(db);
    return true;
}

void DemodPipeline::PushRow(const std::vector<float>& db) {
    const std::uint32_t w = config_.width;
    const std::uint32_t h = config_.height;
    const std::size_t rowBytes = static_cast<std::size_t>(w) * 4;

    // Scroll the waterfall up by one scanline.
    std::memmove(bgra_.data(), bgra_.data() + rowBytes, rowBytes * (h - 1));
    std::uint8_t* dst = bgra_.data() + rowBytes * (h - 1);

    for (std::uint32_t x = 0; x < w; ++x) {
        const std::size_t bin = db.empty() ? 0 : (static_cast<std::size_t>(x) * db.size() / w);
        // -90 dB .. 0 dB -> 0 .. 1
        const float v = std::clamp((db[bin] + 90.0f) / 90.0f, 0.0f, 1.0f);
        // Simple heat map: black -> blue -> cyan -> green -> yellow -> red.
        std::uint8_t r = static_cast<std::uint8_t>(std::clamp(v * 3.0f - 1.5f, 0.0f, 1.0f) * 255);
        std::uint8_t g = static_cast<std::uint8_t>(
            std::clamp(std::min(v * 3.0f, 2.0f - v * 3.0f), 0.0f, 1.0f) * 255);
        std::uint8_t b = static_cast<std::uint8_t>(std::clamp(1.5f - v * 3.0f, 0.0f, 1.0f) * 255);
        dst[x * 4 + 0] = b;
        dst[x * 4 + 1] = g;
        dst[x * 4 + 2] = r;
        dst[x * 4 + 3] = 255;
    }
    ++row_;
}

const char* DemodPipeline::NotImplementedReason() noexcept {
    return "Full analogue TV demodulation is not implemented in the MVP: it needs "
           "FM/AM video demodulation of the 5.8 GHz composite signal, line/frame sync "
           "extraction, chroma subcarrier decoding (PAL 4.43 MHz / NTSC 3.58 MHz / "
           "SECAM FM) and deinterlacing. The IVideoSource seam and this DSP pipeline "
           "(FFT + RSSI + waterfall) are ready; raw I/Q can be dumped with --dump-iq.";
}

}  // namespace fpv::demod
