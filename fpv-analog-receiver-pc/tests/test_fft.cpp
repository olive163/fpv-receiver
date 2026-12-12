// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/sdr/demod/fft.hpp"

#include <algorithm>
#include <complex>
#include <numeric>

using namespace fpv;

namespace {
std::vector<std::uint8_t> SyntheticIq(std::size_t samples, double cyclesPerSample,
                                      double amplitude = 100.0) {
    std::vector<std::uint8_t> iq(samples * 2);
    for (std::size_t n = 0; n < samples; ++n) {
        const double angle = 2.0 * 3.14159265358979323846 * cyclesPerSample *
                             static_cast<double>(n);
        iq[n * 2] = static_cast<std::uint8_t>(127.5 + amplitude * std::cos(angle));
        iq[n * 2 + 1] = static_cast<std::uint8_t>(127.5 + amplitude * std::sin(angle));
    }
    return iq;
}

std::size_t ArgMax(const std::vector<float>& v) {
    return static_cast<std::size_t>(
        std::distance(v.begin(), std::max_element(v.begin(), v.end())));
}
}  // namespace

TEST(Fft, ImpulseHasFlatSpectrum) {
    std::vector<std::complex<float>> data(64, {0.0f, 0.0f});
    data[0] = {1.0f, 0.0f};
    demod::FftInPlace(data);
    for (const auto& c : data) EXPECT_NEAR(std::abs(c), 1.0f, 1e-4);
}

TEST(Fft, SizeMustBePowerOfTwo) {
    std::vector<std::complex<float>> data(5, {1.0f, 1.0f});
    demod::FftInPlace(data);  // must not crash, just leave data alone
    EXPECT_NEAR(data[0].real(), 1.0f, 1e-6);
}

TEST(Fft, TonePeaksAtExpectedBin) {
    constexpr std::size_t kFft = 256;
    constexpr std::size_t kBin = 32;
    const auto iq = SyntheticIq(kFft, static_cast<double>(kBin) / kFft);
    const auto db = demod::PowerSpectrumDb(iq.data(), iq.size(), kFft);
    ASSERT_EQ(db.size(), kFft / 2);
    EXPECT_EQ(ArgMax(db), kBin);
}

TEST(Fft, DcPeaksAtBinZero) {
    constexpr std::size_t kFft = 256;
    const auto iq = SyntheticIq(kFft, 0.0);
    const auto db = demod::PowerSpectrumDb(iq.data(), iq.size(), kFft);
    EXPECT_EQ(ArgMax(db), static_cast<std::size_t>(0));
}

TEST(Fft, PowerLevelScaling) {
    std::vector<std::uint8_t> silence(2048, 127);
    EXPECT_LT(demod::IqPowerLevel(silence.data(), silence.size()), 0.01f);

    std::vector<std::uint8_t> full(2048);
    for (std::size_t i = 0; i < full.size(); i += 2) {
        full[i] = (i / 2) % 2 ? 255 : 0;
        full[i + 1] = (i / 2) % 2 ? 0 : 255;
    }
    EXPECT_NEAR(demod::IqPowerLevel(full.data(), full.size()), 1.0f, 0.01f);
    EXPECT_NEAR(demod::IqPowerLevel(nullptr, 0), 0.0f, 1e-6);
}
