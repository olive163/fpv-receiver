// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fpv::demod {

/// MVP SDR pipeline: turns raw RTL2832U I/Q into a live spectrum/waterfall preview
/// plus an RSSI estimate. Full analogue TV demodulation is intentionally NOT here
/// yet; see docs/ARCHITECTURE.md for the planned stages and native/demod/README.md.
class DemodPipeline {
public:
    struct Config {
        std::uint32_t width = 640;
        std::uint32_t height = 480;
        std::size_t fftSize = 512;
    };

    DemodPipeline();
    explicit DemodPipeline(Config config);

    /// Consume an I/Q block. Returns true when `Bgra()` changed and should be drawn.
    bool ProcessIq(const std::uint8_t* iq, std::size_t iqBytes);

    [[nodiscard]] const std::vector<std::uint8_t>& Bgra() const noexcept { return bgra_; }
    [[nodiscard]] std::uint32_t Width() const noexcept { return config_.width; }
    [[nodiscard]] std::uint32_t Height() const noexcept { return config_.height; }
    [[nodiscard]] float SignalLevel() const noexcept { return level_; }

    /// Explains (for the UI and README) exactly what is still missing.
    static const char* NotImplementedReason() noexcept;

private:
    void PushRow(const std::vector<float>& db);

    Config config_;
    std::vector<std::uint8_t> bgra_;
    float level_ = 0.0f;
    std::size_t row_ = 0;
};

}  // namespace fpv::demod
