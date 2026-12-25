#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <cmath>
#include <vector>

#include "TestSignals.h"
#include "mm/Listen.h"

using namespace mmtest;
using Catch::Approx;
using mm::ListenMode;
using mm::ListenProcessor;

namespace
{
    void run (ListenProcessor& p, Signal& s, ListenMode mode, int band, int from = 0, int to = -1)
    {
        const int end = to < 0 ? s.numSamples() : to;
        for (int pos = from; pos < end; pos += 256)
            p.process (s.channels[0].data() + pos, s.channels[1].data() + pos, std::min (256, end - pos), mode, band);
    }

    double levelDb (const std::vector<float>& x)    // second half only, after the fades
    {
        double sum = 0.0;
        for (size_t i = x.size() / 2; i < x.size(); ++i)
            sum += (double) x[i] * x[i];
        return 10.0 * std::log10 (2.0 * sum / (double) (x.size() - x.size() / 2) + 1.0e-20);
    }

    ListenProcessor make()
    {
        ListenProcessor p;
        p.prepare (48000.0);
        return p;
    }
}

TEST_CASE ("Stereo with all bands is bit-exact", "[listen]")
{
    auto p = make();
    auto s = sine (48000.0, 997.0, -3.0, 0.5);
    const auto before = s;
    run (p, s, ListenMode::stereo, ListenProcessor::allBands);
    CHECK (s.channels == before.channels);

    // And again after having been somewhere else.
    run (p, s, ListenMode::side, mm::bass);
    auto t = before;
    run (p, t, ListenMode::stereo, ListenProcessor::allBands);
    auto u = before;
    run (p, u, ListenMode::stereo, ListenProcessor::allBands);
    CHECK (u.channels == before.channels);
}

TEST_CASE ("Mono, mid and side", "[listen]")
{
    auto inverted = sine (48000.0, 500.0, -12.0, 1.0);
    for (auto& v : inverted.channels[1])
        v = -v;
    const auto same = sine (48000.0, 500.0, -12.0, 1.0);

    for (auto mode : { ListenMode::mono, ListenMode::mid })
    {
        auto p = make();
        auto a = inverted;
        run (p, a, mode, ListenProcessor::allBands);
        CHECK (levelDb (a.channels[0]) < -100.0);   // out of phase disappears

        auto q = make();
        auto b = same;
        run (q, b, mode, ListenProcessor::allBands);
        CHECK (levelDb (b.channels[0]) == Approx (-12.0).margin (0.05));
    }

    auto p = make();
    auto a = inverted;
    run (p, a, ListenMode::side, ListenProcessor::allBands);
    CHECK (levelDb (a.channels[0]) == Approx (-12.0).margin (0.05));
    CHECK (a.channels[0].back() == a.channels[1].back());

    auto q = make();
    auto b = same;
    run (q, b, ListenMode::side, ListenProcessor::allBands);
    CHECK (levelDb (b.channels[0]) < -100.0);
}

TEST_CASE ("A band plays alone", "[listen]")
{
    const double tones[] = { 35.0, 110.0, 350.0, 1200.0, 4500.0, 12000.0 };
    const int band = GENERATE (range (0, (int) mm::numBands));

    for (int t = 0; t < mm::numBands; ++t)
    {
        auto p = make();
        auto s = sine (48000.0, tones[t], -12.0, 1.0);
        run (p, s, ListenMode::stereo, band);
        INFO ("band " << band << " tone " << tones[t]);
        if (t == band)
            CHECK (levelDb (s.channels[0]) == Approx (-12.0).margin (0.5));
        else
            CHECK (levelDb (s.channels[0]) < -27.0);
    }
}

TEST_CASE ("Switching never clicks", "[listen]")
{
    auto p = make();
    auto s = sine (48000.0, 100.0, -6.0, 2.0);
    const int part = 4096;
    int pos = 0;
    for (auto mode : { ListenMode::mono, ListenMode::side, ListenMode::stereo, ListenMode::mid })
        for (int band : { (int) mm::bass, (int) ListenProcessor::allBands, (int) mm::air, (int) mm::sub })
        {
            run (p, s, mode, band, pos, pos + part);
            pos += part;
        }

    float biggest = 0.0f;
    for (int i = 1; i < pos; ++i)
        biggest = std::max (biggest, std::abs (s.channels[0][(size_t) i] - s.channels[0][(size_t) i - 1]));
    CHECK (biggest < 0.02f);    // the sine itself moves by up to 0.0066 per sample
}
