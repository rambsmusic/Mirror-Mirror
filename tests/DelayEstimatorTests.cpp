#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <random>
#include <vector>

#include "TestSignals.h"
#include "mm/DelayEstimator.h"

namespace
{
    // Music-like test signal: low-passed noise plus a bass sine.
    std::vector<float> musicLike (int n, unsigned seed, bool withBass = true)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<float> noise (0.0f, 0.3f);
        std::vector<float> s ((size_t) n);
        float lp = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            lp += 0.2f * (noise (rng) - lp);
            s[(size_t) i] = lp + (withBass ? 0.3f : 0.0f) * (float) std::sin (2.0 * mmtest::pi * 55.0 * i / 48000.0);
        }
        return s;
    }

    // Rough stand-in for a mastering chain: gain, soft clipping, then latency.
    std::vector<float> master (const std::vector<float>& in, int latency)
    {
        std::vector<float> out (in.size(), 0.0f);
        for (size_t i = (size_t) latency; i < in.size(); ++i)
            out[i] = std::tanh (2.5f * in[i - (size_t) latency]) * 0.8f;
        return out;
    }
}

TEST_CASE ("Finds the latency of a mastering chain", "[delay]")
{
    const int latency = GENERATE (0, 1, 64, 441, 2048, 5000);
    const auto pre = musicLike (24000, 3);
    const auto post = master (pre, latency);

    const auto e = mm::estimateDelay (pre.data(), post.data(), (int) pre.size(), 6000);
    INFO ("latency " << latency);
    CHECK (e.lag == latency);
    CHECK (e.confidence > 0.8);
}

TEST_CASE ("Unrelated audio gives low confidence", "[delay]")
{
    const auto a = musicLike (16000, 1, false);
    const auto b = musicLike (16000, 99, false);
    const auto e = mm::estimateDelay (a.data(), b.data(), 16000, 2000);
    CHECK (e.confidence < mm::DelayTracker::minConfidence);
}

TEST_CASE ("Tracker needs two agreeing estimates before it changes", "[delay]")
{
    mm::DelayTracker t;
    CHECK_FALSE (t.update ({ 100, 0.9 }));
    CHECK_FALSE (t.isLocked());
    CHECK (t.update ({ 100, 0.9 }));
    CHECK (t.getDelay() == 100);

    CHECK_FALSE (t.update ({ 300, 0.2 })); // not confident: ignored
    CHECK_FALSE (t.update ({ 300, 0.9 })); // first sighting
    CHECK (t.getDelay() == 100);
    CHECK (t.update ({ 300, 0.9 }));
    CHECK (t.getDelay() == 300);
}
