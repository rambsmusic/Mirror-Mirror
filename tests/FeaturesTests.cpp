#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <vector>

#include "TestSignals.h"
#include "mm/Features.h"

using namespace mmtest;
using Catch::Approx;

namespace
{
    std::vector<mm::FeatureBlock> extract (const Signal& s, double sr, int blockSize = 512)
    {
        mm::FeatureExtractor fx;
        fx.prepare (sr);
        std::vector<mm::FeatureBlock> blocks;
        mm::FeatureBlock out[8];
        std::vector<const float*> ptrs ((size_t) s.numChannels());

        for (int pos = 0; pos < s.numSamples(); pos += blockSize)
        {
            const int len = std::min (blockSize, s.numSamples() - pos);
            for (int c = 0; c < s.numChannels(); ++c)
                ptrs[(size_t) c] = s.channels[(size_t) c].data() + pos;
            const int n = fx.process (ptrs.data(), s.numChannels(), len, out, 8);
            blocks.insert (blocks.end(), out, out + n);
        }
        return blocks;
    }

    mm::FeatureStats stats (const Signal& s, double sr)
    {
        auto blocks = extract (s, sr);
        return mm::FeatureStats::compute (blocks.data(), blocks.size());
    }
}

TEST_CASE ("Feature blocks come every 100 ms", "[features]")
{
    auto blocks = extract (sine (48000.0, 1000.0, -20.0, 2.05), 48000.0, 333);
    CHECK (blocks.size() == 20);
}

TEST_CASE ("Integrated loudness over blocks matches BS.1770", "[features]")
{
    const double sr = GENERATE (44100.0, 48000.0);
    auto st = stats (sine (sr, 1000.0, -23.0, 10.0), sr);
    REQUIRE (st.valid);
    CHECK (st.integratedLufs == Approx (-23.0).margin (0.1));
}

TEST_CASE ("A tone lands in its own band", "[features]")
{
    const auto test = GENERATE (std::pair<double, int> { 35.0, mm::sub },
                                std::pair<double, int> { 110.0, mm::bass },
                                std::pair<double, int> { 350.0, mm::lowMid },
                                std::pair<double, int> { 1200.0, mm::mid },
                                std::pair<double, int> { 4500.0, mm::highMid },
                                std::pair<double, int> { 12000.0, mm::air });

    auto st = stats (sine (48000.0, test.first, -12.0, 4.0), 48000.0);
    REQUIRE (st.valid);
    INFO (test.first << " Hz");
    CHECK (st.tonalDb[(size_t) test.second] > -0.5);
    for (int b = 0; b < mm::numBands; ++b)
        if (std::abs (b - test.second) > 1)
            CHECK (st.tonalDb[(size_t) b] < -25.0);
}

TEST_CASE ("Stereo width: mono, one side, out of phase", "[features]")
{
    Signal mono = sine (48000.0, 500.0, -12.0, 3.0);
    CHECK (stats (mono, 48000.0).widthPercent == Approx (0.0).margin (0.01));

    Signal oneSide = mono;
    std::fill (oneSide.channels[1].begin(), oneSide.channels[1].end(), 0.0f);
    CHECK (stats (oneSide, 48000.0).widthPercent == Approx (50.0).margin (0.01));

    Signal inverted = mono;
    for (auto& v : inverted.channels[1])
        v = -v;
    CHECK (stats (inverted, 48000.0).widthPercent == Approx (100.0).margin (0.01));
}

TEST_CASE ("Peak-to-loudness ratio", "[features]")
{
    // Stereo sine at -20 dBFS peak reads -20 LUFS, so its PLR is 0 dB.
    auto st = stats (sine (48000.0, 997.0, -20.0, 5.0), 48000.0);
    CHECK (st.peakDb == Approx (-20.0).margin (0.05));
    CHECK (st.plrDb == Approx (0.0).margin (0.15));
}

TEST_CASE ("Quiet parts do not change the tonal balance (gating)", "[features]")
{
    Signal loud = sine (48000.0, 110.0, -10.0, 6.0);
    Signal mixed = sine (48000.0, 6000.0, -60.0, 6.0); // quiet intro in another band
    mixed.append (loud);

    auto a = stats (loud, 48000.0);
    auto b = stats (mixed, 48000.0);
    CHECK (b.tonalDb[mm::highMid] < -40.0);
    CHECK (b.integratedLufs == Approx (a.integratedLufs).margin (0.2));
}
