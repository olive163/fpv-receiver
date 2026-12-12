// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fpv::demod {

/// In-place iterative radix-2 Cooley-Tukey FFT. `data.size()` must be a power of 2.
/// No external DSP library: keeps the portable distribution tiny.
void FftInPlace(std::vector<std::complex<float>>& data);

/// Hann-windowed power spectrum in dB from interleaved unsigned 8-bit I/Q
/// (RTL2832U native format, DC at 127.5). Returns `fftSize/2` bins.
std::vector<float> PowerSpectrumDb(const std::uint8_t* iq, std::size_t iqBytes,
                                   std::size_t fftSize);

/// Mean power of an I/Q block, normalised to 0..1. Used for the OSD signal bar.
float IqPowerLevel(const std::uint8_t* iq, std::size_t iqBytes) noexcept;

}  // namespace fpv::demod
