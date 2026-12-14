#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TestSignals.h"
#include "mm/LoudnessMeter.h"

using namespace mmtest;
using Catch::Approx;

// Expected values come from EBU Tech 3341 (minimum requirements test signals)
// and ITU-R BS.1770-4. Tolerance in EBU Tech 3341 is +/- 0.1 LU.

TEST_CASE ("Stereo 1 kHz sine reads its own level (EBU 3341 cases 1 and 2)", "[loudness]")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0);
    const double level = GENERATE (-23.0, -33.0);

    mm::LoudnessMeter meter;
    meter.prepare (sampleRate, 2);
    feed (meter, sine (sampleRate, 1000.0, level, 20.0), 512);

    INFO ("sample rate " << sampleRate << ", level " << level);
    CHECK (meter.getMomentaryLufs() == Approx (level).margin (0.1));
    CHECK (meter.getShortTermLufs() == Approx (level).margin (0.1));
    CHECK (meter.getIntegratedLufs() == Approx (level).margin (0.1));
}

TEST_CASE ("Mono full-scale 997 Hz sine reads -3.01 LUFS (BS.1770)", "[loudness]")
{
    mm::LoudnessMeter meter;
    meter.prepare (48000.0, 1);
    feed (meter, sine (48000.0, 997.0, 0.0, 10.0, 1), 480);

    CHECK (meter.getIntegratedLufs() == Approx (-3.01).margin (0.05));
}

TEST_CASE ("Relative gate ignores quiet parts (EBU 3341 case 3)", "[loudness]")
{
    const double sr = 48000.0;
    Signal s = sine (sr, 1000.0, -36.0, 10.0);
    s.append (sine (sr, 1000.0, -23.0, 60.0));
    s.append (sine (sr, 1000.0, -36.0, 10.0));

    mm::LoudnessMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, 1024);

    CHECK (meter.getIntegratedLufs() == Approx (-23.0).margin (0.1));
}

TEST_CASE ("Absolute and relative gates together (EBU 3341 case 4)", "[loudness]")
{
    const double sr = 48000.0;
    Signal s = sine (sr, 1000.0, -72.0, 10.0);
    s.append (sine (sr, 1000.0, -36.0, 10.0));
    s.append (sine (sr, 1000.0, -23.0, 60.0));
    s.append (sine (sr, 1000.0, -36.0, 10.0));
    s.append (sine (sr, 1000.0, -72.0, 10.0));

    mm::LoudnessMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, 1024);

    CHECK (meter.getIntegratedLufs() == Approx (-23.0).margin (0.1));
}

TEST_CASE ("Short-term follows the last 3 seconds", "[loudness]")
{
    const double sr = 48000.0;
    Signal s = sine (sr, 1000.0, -23.0, 5.0);
    s.append (sine (sr, 1000.0, -33.0, 3.0));

    mm::LoudnessMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, 256);

    CHECK (meter.getShortTermLufs() == Approx (-33.0).margin (0.1));
    CHECK (meter.getMomentaryLufs() == Approx (-33.0).margin (0.1));
    // Integrated still remembers the loud part.
    CHECK (meter.getIntegratedLufs() > -30.0);
}

TEST_CASE ("Result does not depend on the DAW buffer size", "[loudness]")
{
    const double sr = 48000.0;
    Signal s = sine (sr, 440.0, -18.0, 4.0);
    s.append (sine (sr, 3000.0, -30.0, 4.0));

    mm::LoudnessMeter reference;
    reference.prepare (sr, 2);
    feed (reference, s, 4096);

    const int blockSize = GENERATE (1, 37, 333, 4800, 8192);
    mm::LoudnessMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, blockSize);

    INFO ("block size " << blockSize);
    CHECK (meter.getIntegratedLufs() == Approx (reference.getIntegratedLufs()).margin (1.0e-6));
    CHECK (meter.getShortTermLufs() == Approx (reference.getShortTermLufs()).margin (1.0e-6));
}

// Magnitude response (dB) of the K-weighting filter using the 48 kHz coefficients
// printed in ITU-R BS.1770-4, tables 1 and 2. Independent of the meter's own maths.
static double publishedKWeightingDb (double freq)
{
    const double w = 2.0 * pi * freq / 48000.0;

    auto biquadMag = [w] (double b0, double b1, double b2, double a1, double a2)
    {
        const double cr = std::cos (w), ci = -std::sin (w);       // z^-1
        const double c2r = std::cos (2 * w), c2i = -std::sin (2 * w); // z^-2
        const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
        const double dr = 1.0 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    };

    const double shelf = biquadMag (1.53512485958697, -2.69169618940638, 1.19839281085285,
                                    -1.69065929318241, 0.73248077421585);
    const double highPass = biquadMag (1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621);
    return 20.0 * std::log10 (shelf * highPass);
}

TEST_CASE ("K-weighting matches the curve published in BS.1770", "[loudness]")
{
    const double sr = 48000.0;

    auto measure = [sr] (double freq)
    {
        mm::LoudnessMeter m;
        m.prepare (sr, 2);
        feed (m, sine (sr, freq, -20.0, 5.0), 512);
        return m.getIntegratedLufs();
    };

    const double at1k = measure (1000.0);

    for (double freq : { 30.0, 60.0, 200.0, 3000.0, 10000.0, 16000.0 })
    {
        INFO ("frequency " << freq);
        const double expected = publishedKWeightingDb (freq) - publishedKWeightingDb (1000.0);
        CHECK (measure (freq) - at1k == Approx (expected).margin (0.05));
    }
}

TEST_CASE ("Silence reads as silence and reset clears integrated", "[loudness]")
{
    const double sr = 48000.0;
    mm::LoudnessMeter meter;
    meter.prepare (sr, 2);

    feed (meter, silence (sr, 5.0), 512);
    CHECK (meter.getIntegratedLufs() == mm::LoudnessMeter::silence);
    CHECK (meter.getMomentaryLufs() == mm::LoudnessMeter::silence);

    // A few gating blocks straddle the silence/sine edge, so give it enough sine to dominate.
    feed (meter, sine (sr, 1000.0, -14.0, 20.0), 512);
    CHECK (meter.getIntegratedLufs() == Approx (-14.0).margin (0.1));

    meter.resetIntegrated();
    CHECK (meter.getIntegratedLufs() == mm::LoudnessMeter::silence);

    feed (meter, sine (sr, 1000.0, -30.0, 5.0), 512);
    CHECK (meter.getIntegratedLufs() == Approx (-30.0).margin (0.1));
}
