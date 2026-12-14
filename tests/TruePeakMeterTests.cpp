#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TestSignals.h"
#include "mm/TruePeakMeter.h"

using namespace mmtest;
using Catch::Approx;

static double maxSamplePeakDb (const Signal& s)
{
    float peak = 0.0f;
    for (auto& ch : s.channels)
        for (float v : ch)
            peak = std::max (peak, std::abs (v));
    return mm::TruePeakMeter::linearToDb (peak);
}

TEST_CASE ("Inter-sample peak is found (sine at fs/4, 45 degree phase)", "[truepeak]")
{
    // Every sample lands at +/-0.707 (-3.01 dBFS) but the waveform between
    // samples reaches 1.0 (0 dBTP). A sample-peak meter would miss 3 dB.
    const double sr = GENERATE (44100.0, 48000.0, 96000.0);
    const Signal s = sine (sr, sr / 4.0, 0.0, 1.0, 2, pi / 4.0);

    mm::TruePeakMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, 512);

    INFO ("sample rate " << sr);
    CHECK (maxSamplePeakDb (s) == Approx (-3.01).margin (0.01));
    // EBU Tech 3341 allows +0.2 / -0.4 dB for true-peak readings.
    const double tp = mm::TruePeakMeter::linearToDb (meter.getMaxTruePeak());
    CHECK (tp <= 0.2);
    CHECK (tp >= -0.4);
}

TEST_CASE ("Low frequency sine reads its peak level", "[truepeak]")
{
    const double sr = 48000.0;
    const double level = GENERATE (-6.0, -1.0, -20.0);

    mm::TruePeakMeter meter;
    meter.prepare (sr, 2);
    feed (meter, sine (sr, 997.0, level, 2.0), 333);

    CHECK (mm::TruePeakMeter::linearToDb (meter.getMaxTruePeak()) == Approx (level).margin (0.1));
}

TEST_CASE ("True peak is never below the sample peak", "[truepeak]")
{
    const double sr = 48000.0;
    Signal s = silence (sr, 0.5);
    s.channels[1][1000] = -0.9f; // a single click on the right channel

    mm::TruePeakMeter meter;
    meter.prepare (sr, 2);
    feed (meter, s, 128);

    CHECK (meter.getMaxTruePeak() >= 0.9f);
}

TEST_CASE ("Oversampling factor follows the sample rate", "[truepeak]")
{
    mm::TruePeakMeter meter;
    meter.prepare (44100.0, 2);  CHECK (meter.getOversamplingFactor() == 4);
    meter.prepare (96000.0, 2);  CHECK (meter.getOversamplingFactor() == 2);
    meter.prepare (192000.0, 2); CHECK (meter.getOversamplingFactor() == 1);
}

TEST_CASE ("Reset clears the held peak", "[truepeak]")
{
    const double sr = 48000.0;
    mm::TruePeakMeter meter;
    meter.prepare (sr, 2);
    feed (meter, sine (sr, 500.0, -3.0, 0.5), 512);
    CHECK (meter.getMaxTruePeak() > 0.5f);

    meter.reset();
    CHECK (meter.getMaxTruePeak() == 0.0f);

    feed (meter, silence (sr, 0.5), 512);
    CHECK (meter.getMaxTruePeak() == 0.0f);
}

TEST_CASE ("Full-scale sines at many frequencies read close to 0 dBTP", "[truepeak]")
{
    const double sr = 48000.0;
    const double freq = GENERATE (100.0, 1234.5, 5000.0, 9876.0, 11025.0, 15000.0, 17000.0);
    const double phase = GENERATE (0.0, 0.3, 1.1);

    const Signal s = sine (sr, freq, 0.0, 1.0, 1, phase);

    mm::TruePeakMeter meter;
    meter.prepare (sr, 1);

    // Skip the first 100 ms: a sine that starts abruptly is a click, and the click
    // genuinely overshoots between samples. We want the steady-state reading.
    const int skip = 4800, blockSize = 480;
    float steadyPeak = 0.0f;

    for (int pos = 0; pos < s.numSamples(); pos += blockSize)
    {
        const float* ptr = s.channels[0].data() + pos;
        const float blockPeak = meter.process (&ptr, 1, std::min (blockSize, s.numSamples() - pos));
        if (pos >= skip)
            steadyPeak = std::max (steadyPeak, blockPeak);
    }

    INFO ("frequency " << freq << ", phase " << phase);
    const double tp = mm::TruePeakMeter::linearToDb (steadyPeak);
    CHECK (tp <= 0.2);
    CHECK (tp >= -0.4);
}
