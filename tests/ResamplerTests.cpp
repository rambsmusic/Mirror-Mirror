#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

#include "TestSignals.h"
#include "mm/Resampler.h"

using namespace mmtest;

namespace
{
    // Largest difference from an ideal sine, ignoring the edges (the filter needs history).
    double worstErrorDb (const std::vector<float>& out, double rate, double freq, double amp)
    {
        double worst = 0.0;
        const size_t edge = (size_t) (rate * 0.01);
        for (size_t i = edge; i + edge < out.size(); ++i)
        {
            const double ideal = amp * std::sin (2.0 * pi * freq * (double) i / rate);
            worst = std::max (worst, std::abs (out[i] - ideal));
        }
        return 20.0 * std::log10 (worst + 1.0e-12);
    }

    double rmsDb (const std::vector<float>& s)
    {
        double sum = 0.0;
        const size_t edge = s.size() / 10;
        for (size_t i = edge; i + edge < s.size(); ++i)
            sum += (double) s[i] * s[i];
        return 10.0 * std::log10 (sum / (double) (s.size() - 2 * edge) + 1.0e-30);
    }
}

TEST_CASE ("Resampled sine matches the ideal sine at the new rate", "[resample]")
{
    const auto rates = GENERATE (std::pair<double, double> { 44100.0, 48000.0 },
                                 std::pair<double, double> { 48000.0, 44100.0 },
                                 std::pair<double, double> { 96000.0, 48000.0 },
                                 std::pair<double, double> { 44100.0, 96000.0 });
    const double freq = 1000.0, amp = 0.5;
    const auto in = sine (rates.first, freq, 20.0 * std::log10 (amp), 0.5, 1);

    const auto out = mm::resample (in.channels[0].data(), in.channels[0].size(), rates.first, rates.second);

    INFO (rates.first << " -> " << rates.second);
    CHECK ((double) out.size() == Catch::Approx (0.5 * rates.second).margin (2.0));
    CHECK (worstErrorDb (out, rates.second, freq, amp) < -70.0);
}

TEST_CASE ("Converting down removes content above the new Nyquist (no aliasing)", "[resample]")
{
    // 30 kHz cannot exist at 48 kHz: it must be filtered out, not folded down to 18 kHz.
    const auto in = sine (96000.0, 30000.0, -6.0, 0.5, 1);
    const auto out = mm::resample (in.channels[0].data(), in.channels[0].size(), 96000.0, 48000.0);
    CHECK (rmsDb (out) < -75.0);
}

TEST_CASE ("Same rate is a plain copy", "[resample]")
{
    const auto in = sine (48000.0, 440.0, -3.0, 0.1, 1);
    const auto out = mm::resample (in.channels[0].data(), in.channels[0].size(), 48000.0, 48000.0);
    REQUIRE (out.size() == in.channels[0].size());
    CHECK (out[123] == in.channels[0][123]);
}
