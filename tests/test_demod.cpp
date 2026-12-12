// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/sdr/demod/demod_pipeline.hpp"

#include <cstring>
#include <vector>

using namespace fpv;

TEST(DemodPipeline, BuildsWaterfallAndSignalLevel) {
    demod::DemodPipeline::Config cfg;
    cfg.width = 32;
    cfg.height = 16;
    cfg.fftSize = 64;
    demod::DemodPipeline pipe(cfg);

    EXPECT_EQ(pipe.Width(), 32u);
    EXPECT_EQ(pipe.Height(), 16u);
    EXPECT_EQ(pipe.Bgra().size(), static_cast<std::size_t>(32 * 16 * 4));

    std::vector<std::uint8_t> iq(128);
    for (std::size_t i = 0; i < iq.size(); ++i) iq[i] = static_cast<std::uint8_t>(i % 255);

    const bool changed = pipe.ProcessIq(iq.data(), iq.size());
    EXPECT_TRUE(changed);
    EXPECT_GE(pipe.SignalLevel(), 0.0f);
    EXPECT_LE(pipe.SignalLevel(), 1.0f);

    // Every pixel must be opaque BGRA after a row update.
    const auto& bgra = pipe.Bgra();
    for (std::size_t i = 3; i < bgra.size(); i += 4) EXPECT_EQ(static_cast<int>(bgra[i]), 255);
}

TEST(DemodPipeline, EmptyInputIsIgnored) {
    demod::DemodPipeline pipe;
    EXPECT_FALSE(pipe.ProcessIq(nullptr, 0));
}

TEST(DemodPipeline, FftSizeIsSanitised) {
    demod::DemodPipeline::Config cfg;
    cfg.width = 8;
    cfg.height = 8;
    cfg.fftSize = 77;  // not a power of two
    demod::DemodPipeline pipe(cfg);
    std::vector<std::uint8_t> iq(512, 128);
    EXPECT_TRUE(pipe.ProcessIq(iq.data(), iq.size()));
}

TEST(DemodPipeline, StatesTheMissingDemodulation) {
    const char* reason = demod::DemodPipeline::NotImplementedReason();
    ASSERT_TRUE(reason != nullptr);
    EXPECT_TRUE(std::strlen(reason) > 100);  // a real explanation, not a TODO tag
}
