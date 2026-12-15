#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>
#include <vector>

#include "mm/SourceFader.h"

using Catch::Approx;

namespace
{
    // Mixes three constant "sources" (DC levels 1, -1 and 0.5) through the fader.
    std::vector<float> run (mm::SourceFader<3>& fader, int numSamples, int blockSize)
    {
        const float level[] = { 1.0f, -1.0f, 0.5f };
        std::vector<float> out, gain ((size_t) blockSize);

        for (int pos = 0; pos < numSamples; pos += blockSize)
        {
            const int n = std::min (blockSize, numSamples - pos);
            std::vector<float> mix ((size_t) n, 0.0f);
            for (int s = 0; s < 3; ++s)
            {
                fader.render (s, gain.data(), n);
                for (int i = 0; i < n; ++i)
                    mix[(size_t) i] += gain[(size_t) i] * level[s];
            }
            out.insert (out.end(), mix.begin(), mix.end());
        }
        return out;
    }
}

TEST_CASE ("Switch fades over the set time and lands exactly on the new source", "[fader]")
{
    mm::SourceFader<3> fader;
    fader.prepare (48000.0, 20.0); // 960 samples
    fader.snapTo (0);
    fader.select (1);

    auto out = run (fader, 2000, 128);
    CHECK (out.front() == Approx (1.0f).margin (0.01));
    CHECK (out[479] == Approx (0.0f).margin (0.01)); // half way: equal parts of +1 and -1
    CHECK (out[1000] == -1.0f);
    CHECK_FALSE (fader.isFading());
}

TEST_CASE ("Rapid switching never jumps (click-free)", "[fader]")
{
    mm::SourceFader<3> fader;
    fader.prepare (48000.0, 20.0);
    fader.snapTo (0);

    std::mt19937 rng (7);
    std::vector<float> all;
    float largestStep = 0.0f;
    float previous = 1.0f;

    for (int block = 0; block < 400; ++block)
    {
        if (rng() % 3 == 0)
            fader.select ((int) (rng() % 3));

        for (float v : run (fader, 64, 64))
        {
            largestStep = std::max (largestStep, std::abs (v - previous));
            previous = v;
        }
    }

    // Biggest possible move per sample: sum of the slopes of all sources (2 / 960 each at most).
    CHECK (largestStep <= 3.0f * 2.0f / 960.0f + 1.0e-6f);
}

TEST_CASE ("Skipped sources stay in step with rendered ones", "[fader]")
{
    mm::SourceFader<2> a, b;
    a.prepare (44100.0, 10.0);
    b.prepare (44100.0, 10.0);
    a.select (1);
    b.select (1);

    std::vector<float> gain (100);
    for (int i = 0; i < 3; ++i)
    {
        a.render (0, gain.data(), 100);
        b.skip (0, 100);
    }
    CHECK (a.getGain (0) == Approx (b.getGain (0)).margin (1.0e-4));
}

TEST_CASE ("Smoothed gain glides to its target", "[fader]")
{
    mm::SmoothedGain g;
    g.prepare (48000.0, 50.0);
    g.snap (1.0f);
    g.setTarget (0.5f);

    std::vector<float> out (48000);
    g.render (out.data(), (int) out.size());

    CHECK (out[0] > 0.99f);
    CHECK (out.back() == Approx (0.5f).margin (1.0e-4));
    for (size_t i = 1; i < out.size(); ++i)
        REQUIRE (out[i] <= out[i - 1]);
}
