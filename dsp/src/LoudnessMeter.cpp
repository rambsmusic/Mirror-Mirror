#include "mm/LoudnessMeter.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
}

double LoudnessMeter::energyToLufs (double meanSquare) noexcept
{
    if (meanSquare <= 0.0)
        return silence;

    return -0.691 + 10.0 * std::log10 (meanSquare);
}

void LoudnessMeter::prepare (double sampleRate, int numChannels)
{
    // K-weighting filters. The analog prototypes below reproduce the coefficients
    // published in BS.1770 for 48 kHz exactly, and give the right curve at other rates.
    {
        const double f0 = 1681.974450955533;
        const double gainDb = 3.999843853973347;
        const double q = 0.7071752369554196;

        const double k = std::tan (pi * f0 / sampleRate);
        const double vh = std::pow (10.0, gainDb / 20.0);
        const double vb = std::pow (vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;

        shelf.b0 = (vh + vb * k / q + k * k) / a0;
        shelf.b1 = 2.0 * (k * k - vh) / a0;
        shelf.b2 = (vh - vb * k / q + k * k) / a0;
        shelf.a1 = 2.0 * (k * k - 1.0) / a0;
        shelf.a2 = (1.0 - k / q + k * k) / a0;
    }
    {
        const double f0 = 38.13547087602444;
        const double q = 0.5003270373238773;
        const double k = std::tan (pi * f0 / sampleRate);
        const double a0 = 1.0 + k / q + k * k;

        highPass.b0 = 1.0;
        highPass.b1 = -2.0;
        highPass.b2 = 1.0;
        highPass.a1 = 2.0 * (k * k - 1.0) / a0;
        highPass.a2 = (1.0 - k / q + k * k) / a0;
    }

    channelStates.assign ((size_t) std::max (numChannels, 1), ChannelState {});

    // BS.1770 channel weights: L, R, C = 1.0, surrounds = 1.41, LFE excluded.
    // Mirror Mirror only uses mono and stereo, where every weight is 1.0.
    channelWeights.assign (channelStates.size(), 1.0);

    subBlockLength = std::max (1, (int) std::lround (sampleRate * 0.1));

    histEnergy.assign ((size_t) histogramBins, 0.0);
    histCount.assign ((size_t) histogramBins, 0u);

    reset();
}

void LoudnessMeter::reset()
{
    for (auto& s : channelStates)
        s = ChannelState {};

    samplesInSubBlock = 0;
    subBlockEnergy = 0.0;
    ring.fill (0.0);
    ringPos = 0;
    momentaryLufs = silence;
    shortTermLufs = silence;

    resetIntegrated();
}

void LoudnessMeter::resetIntegrated()
{
    std::fill (histEnergy.begin(), histEnergy.end(), 0.0);
    std::fill (histCount.begin(), histCount.end(), 0u);
    subBlocksSinceIntegratedReset = 0;
    integratedLufs = silence;
}

void LoudnessMeter::process (const float* const* channels, int numChannels, int numSamples)
{
    numChannels = std::min (numChannels, (int) channelStates.size());

    int pos = 0;

    while (pos < numSamples)
    {
        const int todo = std::min (numSamples - pos, subBlockLength - samplesInSubBlock);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* in = channels[ch] + pos;
            auto& st = channelStates[(size_t) ch];
            double sum = 0.0;

            for (int i = 0; i < todo; ++i)
            {
                const double x = in[i];

                // Stage 1: high shelf
                const double y1 = shelf.b0 * x + st.s1a;
                st.s1a = shelf.b1 * x - shelf.a1 * y1 + st.s2a;
                st.s2a = shelf.b2 * x - shelf.a2 * y1;

                // Stage 2: RLB high-pass
                const double y2 = highPass.b0 * y1 + st.s1b;
                st.s1b = highPass.b1 * y1 - highPass.a1 * y2 + st.s2b;
                st.s2b = highPass.b2 * y1 - highPass.a2 * y2;

                sum += y2 * y2;
            }

            // Flush denormals in the filter state.
            if (std::abs (st.s1a) < 1.0e-30) st.s1a = 0.0;
            if (std::abs (st.s2a) < 1.0e-30) st.s2a = 0.0;
            if (std::abs (st.s1b) < 1.0e-30) st.s1b = 0.0;
            if (std::abs (st.s2b) < 1.0e-30) st.s2b = 0.0;

            subBlockEnergy += channelWeights[(size_t) ch] * sum;
        }

        samplesInSubBlock += todo;
        pos += todo;

        if (samplesInSubBlock == subBlockLength)
            finishSubBlock();
    }
}

void LoudnessMeter::finishSubBlock()
{
    ring[(size_t) ringPos] = subBlockEnergy;
    ringPos = (ringPos + 1) % subBlocksPerShortTerm;
    subBlockEnergy = 0.0;
    samplesInSubBlock = 0;

    auto sumLast = [this] (int count)
    {
        double total = 0.0;
        for (int i = 1; i <= count; ++i)
            total += ring[(size_t) ((ringPos - i + subBlocksPerShortTerm) % subBlocksPerShortTerm)];
        return total;
    };

    const double momentaryMs = sumLast (subBlocksPerMomentary) / (double) (subBlocksPerMomentary * subBlockLength);
    const double shortTermMs = sumLast (subBlocksPerShortTerm) / (double) (subBlocksPerShortTerm * subBlockLength);

    momentaryLufs = energyToLufs (momentaryMs);
    shortTermLufs = energyToLufs (shortTermMs);

    // A gating block is 400 ms long and a new one starts every 100 ms, so every finished
    // sub-block completes a gating block once at least 4 sub-blocks have been seen.
    if (++subBlocksSinceIntegratedReset >= subBlocksPerMomentary)
        addGatingBlock (momentaryMs);
}

void LoudnessMeter::addGatingBlock (double meanSquare)
{
    const double lufs = energyToLufs (meanSquare);

    if (lufs < histogramMinLufs) // absolute gate
        return;

    int bin = (int) ((lufs - histogramMinLufs) / histogramStep);
    bin = std::clamp (bin, 0, histogramBins - 1);

    histEnergy[(size_t) bin] += meanSquare;
    histCount[(size_t) bin] += 1;

    updateIntegrated();
}

void LoudnessMeter::updateIntegrated()
{
    double totalEnergy = 0.0;
    double totalCount = 0.0;

    for (int i = 0; i < histogramBins; ++i)
    {
        totalEnergy += histEnergy[(size_t) i];
        totalCount += histCount[(size_t) i];
    }

    if (totalCount <= 0.0)
    {
        integratedLufs = silence;
        return;
    }

    const double relativeGate = energyToLufs (totalEnergy / totalCount) - 10.0;
    const int firstBin = std::clamp ((int) std::ceil ((relativeGate - histogramMinLufs) / histogramStep), 0, histogramBins);

    double gatedEnergy = 0.0;
    double gatedCount = 0.0;

    for (int i = firstBin; i < histogramBins; ++i)
    {
        gatedEnergy += histEnergy[(size_t) i];
        gatedCount += histCount[(size_t) i];
    }

    integratedLufs = gatedCount > 0.0 ? energyToLufs (gatedEnergy / gatedCount) : silence;
}

} // namespace mm
