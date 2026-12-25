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

namespace
{
    // One tone per band, with the heavy low end of club music.
    const std::vector<std::pair<double, double>> clubTones { { 40.0, -10.0 }, { 110.0, -14.0 }, { 350.0, -26.0 },
                                                             { 1200.0, -26.0 }, { 4500.0, -28.0 }, { 12000.0, -32.0 } };

    Signal chord (const std::vector<double>& gainsDb, double levelDb = 0.0)
    {
        Signal sum = silence (48000.0, 5.0);
        for (size_t t = 0; t < clubTones.size(); ++t)
        {
            const auto tone = sine (48000.0, clubTones[t].first, clubTones[t].second + gainsDb[t] + levelDb, 5.0);
            for (size_t c = 0; c < sum.channels.size(); ++c)
                for (size_t i = 0; i < sum.channels[c].size(); ++i)
                    sum.channels[c][i] += tone.channels[c][i];
        }
        return sum;
    }
}

TEST_CASE ("Boosting only the low end leaves the other bands at zero", "[features]")
{
    const double boost = GENERATE (4.0, -4.0);
    const double level = GENERATE (0.0, -6.0); // overall level must not matter
    const auto ref = stats (chord ({ 0, 0, 0, 0, 0, 0 }), 48000.0);
    const auto you = stats (chord ({ boost, boost, 0, 0, 0, 0 }, level), 48000.0);

    const auto d = mm::tonalDifference (you, ref);
    CHECK (d[mm::sub] == Approx (boost).margin (0.2));
    CHECK (d[mm::bass] == Approx (boost).margin (0.2));
    for (int b = mm::lowMid; b < mm::numBands; ++b)
        CHECK (d[(size_t) b] == Approx (0.0).margin (0.2));
}

TEST_CASE ("Sound that is only in the sides counts in the tonal balance", "[features]")
{
    const auto base = chord ({ 0, 0, 0, 0, 0, 0 });
    auto wide = base;
    const auto side = sine (48000.0, 12000.0, -26.0, 5.0);
    for (size_t i = 0; i < side.channels[0].size(); ++i)
    {
        wide.channels[0][i] += side.channels[0][i];
        wide.channels[1][i] -= side.channels[0][i];
    }

    const auto d = mm::tonalDifference (stats (wide, 48000.0), stats (base, 48000.0));
    CHECK (d[mm::air] == Approx (7.0).margin (0.2)); // -32 dB plus -26 dB = 7 dB more energy
    CHECK (d[mm::mid] == Approx (0.0).margin (0.2));
}

TEST_CASE ("Bands add up to the whole signal, also at the crossover points", "[features]")
{
    const double freq = GENERATE (40.0, 60.0, 200.0, 600.0, 2500.0, 8000.0);
    const auto blocks = extract (sine (48000.0, freq, -12.0, 2.0), 48000.0);
    double sum = 0.0;
    for (double e : blocks[10].bands)
        sum += e;
    INFO (freq << " Hz");
    CHECK (10.0 * std::log10 (sum / blocks[10].midEnergy) == Approx (0.0).margin (0.1));
}

TEST_CASE ("Correlation finds which band is out of phase", "[features]")
{
    // Sub inverted between the sides, everything else mono.
    auto s = chord ({ 0, 0, 0, 0, 0, 0 });
    const auto subTone = sine (48000.0, clubTones[0].first, clubTones[0].second, 5.0);
    for (size_t i = 0; i < subTone.channels[0].size(); ++i)
        s.channels[1][i] -= 2.0f * subTone.channels[0][i];

    const auto st = stats (s, 48000.0);
    CHECK (st.bandCorrelation[mm::sub] == Approx (-1.0).margin (0.02));
    for (int b = mm::bass; b < mm::numBands; ++b)
        CHECK (st.bandCorrelation[(size_t) b] > 0.95);
    CHECK (st.correlation < 0.0);   // the sub is the loudest part

    CHECK (stats (chord ({ 0, 0, 0, 0, 0, 0 }), 48000.0).correlation == Approx (1.0).margin (1e-6));
}
