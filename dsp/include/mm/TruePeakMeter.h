#pragma once

#include <vector>

namespace mm
{

/**
    True-peak meter following ITU-R BS.1770-4 Annex 2.

    The signal is oversampled (4x below 96 kHz, 2x below 192 kHz) with a windowed-sinc
    polyphase interpolator and the largest absolute value is tracked. The plain sample
    peak is included too, so the reading is never below the sample peak.

    Real-time safety: prepare() allocates; everything else is allocation and lock free.
*/
class TruePeakMeter
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    /** Processes a block and returns the largest true peak (linear) found in it. */
    float process (const float* const* channels, int numChannels, int numSamples);

    /** Largest true peak since the last reset, linear (1.0 = 0 dBTP). */
    float getMaxTruePeak() const noexcept { return maxPeak; }

    int getOversamplingFactor() const noexcept { return factor; }

    static double linearToDb (double linear) noexcept;

private:
    int factor = 4;
    int tapsPerPhase = 16;
    std::vector<double> coefficients;       // [phase * tapsPerPhase + tap]
    std::vector<std::vector<double>> history; // per channel, size 2 * tapsPerPhase (mirrored ring)
    std::vector<int> writePos;
    float maxPeak = 0.0f;
};

} // namespace mm
