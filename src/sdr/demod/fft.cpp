// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/sdr/demod/fft.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fpv::demod {

void FftInPlace(std::vector<std::complex<float>>& data) {
    const std::size_t n = data.size();
    if (n < 2 || (n & (n - 1)) != 0) return;  // power of two required

    // Bit-reversal permutation.
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }

    constexpr double kPi = 3.14159265358979323846;
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * kPi / static_cast<double>(len);
        const std::complex<float> wlen(static_cast<float>(std::cos(angle)),
                                       static_cast<float>(std::sin(angle)));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = data[i + k];
                const std::complex<float> v = data[i + k + len / 2] * w;
                data[i + k] = u + v;
                data[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

std::vector<float> PowerSpectrumDb(const std::uint8_t* iq, std::size_t iqBytes,
                                   std::size_t fftSize) {
    if (fftSize < 2 || (fftSize & (fftSize - 1)) != 0) fftSize = 512;
    std::vector<std::complex<float>> buf(fftSize, {0.0f, 0.0f});
    const std::size_t available = iq ? iqBytes / 2 : 0;
    const std::size_t count = std::min(available, fftSize);

    for (std::size_t k = 0; k < count; ++k) {
        const float real = (static_cast<float>(iq[k * 2]) - 127.5f) / 128.0f;
        const float imag = (static_cast<float>(iq[k * 2 + 1]) - 127.5f) / 128.0f;
        // Hann window reduces spectral leakage from the strong DC/LO component.
        const double w = 0.5 * (1.0 - std::cos(2.0 * 3.14159265358979323846 *
                                               static_cast<double>(k) /
                                               static_cast<double>(fftSize - 1)));
        buf[k] = {real * static_cast<float>(w), imag * static_cast<float>(w)};
    }
    FftInPlace(buf);

    std::vector<float> db(fftSize / 2);
    for (std::size_t k = 0; k < db.size(); ++k) {
        const float power = std::norm(buf[k]) / static_cast<float>(fftSize * fftSize);
        db[k] = 10.0f * std::log10(power + 1e-12f);
    }
    return db;
}

float IqPowerLevel(const std::uint8_t* iq, std::size_t iqBytes) noexcept {
    if (!iq || iqBytes < 2) return 0.0f;
    double sum = 0.0;
    const std::size_t samples = iqBytes / 2;
    for (std::size_t k = 0; k < samples; ++k) {
        const double re = (static_cast<double>(iq[k * 2]) - 127.5) / 128.0;
        const double im = (static_cast<double>(iq[k * 2 + 1]) - 127.5) / 128.0;
        sum += re * re + im * im;
    }
    const double mean = sum / static_cast<double>(samples);
    return static_cast<float>(std::min(1.0, mean * 4.0));
}

}  // namespace fpv::demod
