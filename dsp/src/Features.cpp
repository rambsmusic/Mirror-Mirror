#include "mm/Features.h"

#include <algorithm>
#include <cmath>

#include "mm/LoudnessMeter.h"

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double butterworthQ = 0.7071067811865476;
}

const char* bandName (int band) noexcept
{
    static const char* names[] = { "Sub", "Bass", "Low-mid", "Mid", "High-mid", "Air" };
    return band >= 0 && band < numBands ? names[band] : "";
}

//==============================================================================
FeatureStats FeatureStats::compute (const FeatureBlock* blocks, size_t count)
{
    FeatureStats stats;
    if (blocks == nullptr || count < 4)
        return stats;

    // 400 ms gating windows = 4 consecutive 100 ms blocks, stepped by one block.
    const size_t numWindows = count - 3;
    std::vector<double> windowEnergy (numWindows);

    for (size_t w = 0; w < numWindows; ++w)
        windowEnergy[w] = 0.25 * (blocks[w].loudnessEnergy + blocks[w + 1].loudnessEnergy
                                  + blocks[w + 2].loudnessEnergy + blocks[w + 3].loudnessEnergy);

    const double absoluteGate = std::pow (10.0, (-70.0 + 0.691) / 10.0);
    double sum = 0.0;
    size_t n = 0;
    for (double e : windowEnergy)
        if (e > absoluteGate) { sum += e; ++n; }

    if (n == 0)
        return stats;

    const double relativeGate = (sum / (double) n) * std::pow (10.0, -10.0 / 10.0);

    double gatedSum = 0.0;
    size_t gated = 0;
    std::array<double, numBands> bandSum {};
    double midSum = 0.0, sideSum = 0.0;

    for (size_t w = 0; w < numWindows; ++w)
    {
        if (windowEnergy[w] <= absoluteGate || windowEnergy[w] <= relativeGate)
            continue;

        gatedSum += windowEnergy[w];
        ++gated;

        for (size_t k = w; k < w + 4; ++k)
        {
            for (int b = 0; b < numBands; ++b)
                bandSum[(size_t) b] += blocks[k].bands[(size_t) b];
            midSum += blocks[k].midEnergy;
            sideSum += blocks[k].sideEnergy;
        }
    }

    if (gated == 0)
        return stats;

    stats.valid = true;
    stats.integratedLufs = LoudnessMeter::energyToLufs (gatedSum / (double) gated);

    double total = 0.0;
    for (double e : bandSum)
        total += e;

    for (int b = 0; b < numBands; ++b)
        stats.tonalDb[(size_t) b] = total > 0.0 && bandSum[(size_t) b] > 0.0
                                        ? 10.0 * std::log10 (bandSum[(size_t) b] / total) : -100.0;

    stats.widthPercent = midSum + sideSum > 0.0 ? 100.0 * sideSum / (midSum + sideSum) : 0.0;

    float peak = 0.0f;
    for (size_t k = 0; k < count; ++k)
        peak = std::max (peak, blocks[k].peak);

    stats.peakDb = peak > 0.0f ? 20.0 * std::log10 ((double) peak) : -1.0e9;
    stats.plrDb = stats.peakDb - stats.integratedLufs;
    return stats;
}

//==============================================================================
FeatureExtractor::Biquad FeatureExtractor::lowPass (double sampleRate, double freq)
{
    Biquad f;
    const double k = std::tan (pi * std::min (freq, 0.45 * sampleRate) / sampleRate);
    const double norm = 1.0 / (1.0 + k / butterworthQ + k * k);
    f.b0 = k * k * norm;
    f.b1 = 2.0 * f.b0;
    f.b2 = f.b0;
    f.a1 = 2.0 * (k * k - 1.0) * norm;
    f.a2 = (1.0 - k / butterworthQ + k * k) * norm;
    return f;
}

FeatureExtractor::Biquad FeatureExtractor::highPass (double sampleRate, double freq)
{
    Biquad f;
    const double k = std::tan (pi * std::min (freq, 0.45 * sampleRate) / sampleRate);
    const double norm = 1.0 / (1.0 + k / butterworthQ + k * k);
    f.b0 = norm;
    f.b1 = -2.0 * norm;
    f.b2 = norm;
    f.a1 = 2.0 * (k * k - 1.0) * norm;
    f.a2 = (1.0 - k / butterworthQ + k * k) * norm;
    return f;
}

void FeatureExtractor::prepare (double sampleRate)
{
    // K-weighting, same analog prototypes as LoudnessMeter (BS.1770).
    Biquad shelf, rlb;
    {
        const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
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
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double k = std::tan (pi * f0 / sampleRate);
        const double a0 = 1.0 + k / q + k * k;
        rlb.b0 = 1.0; rlb.b1 = -2.0; rlb.b2 = 1.0;
        rlb.a1 = 2.0 * (k * k - 1.0) / a0;
        rlb.a2 = (1.0 - k / q + k * k) / a0;
    }
    for (auto& ch : kFilters)
        ch = { shelf, rlb };

    // Each band: 4th-order high-pass at its low edge and 4th-order low-pass at its high edge.
    // The lowest band keeps everything below 60 Hz and the top band everything above 8 kHz,
    // so the six bands together cover the whole spectrum.
    for (int b = 0; b < numBands; ++b)
    {
        auto& f = bandFilters[(size_t) b];
        hasHighPass[(size_t) b] = b > 0;
        hasLowPass[(size_t) b] = b < numBands - 1;
        f[0] = f[1] = highPass (sampleRate, bandEdges[(size_t) b]);
        f[2] = f[3] = lowPass (sampleRate, bandEdges[(size_t) b + 1]);
    }

    truePeak.prepare (sampleRate, 2);
    blockLength = std::max (1, (int) std::lround (sampleRate * 0.1));
    reset();
}

void FeatureExtractor::reset()
{
    for (auto& ch : kFilters)
        for (auto& f : ch)
            f.clear();

    for (auto& band : bandFilters)
        for (auto& f : band)
            f.clear();

    truePeak.reset();
    samplesInBlock = 0;
    current = {};
}

int FeatureExtractor::process (const float* const* channels, int numChannels, int numSamples, FeatureBlock* out, int maxOut)
{
    if (numChannels <= 0 || numSamples <= 0)
        return 0;

    const float* left = channels[0];
    const float* right = channels[std::min (numChannels, 2) - 1];
    const int loudnessChannels = std::min (numChannels, 2);
    int produced = 0;

    for (int pos = 0; pos < numSamples;)
    {
        const int run = std::min (numSamples - pos, blockLength - samplesInBlock);

        // True peak for this stretch.
        const float* tp[] = { left + pos, right + pos };
        current.peak = std::max (current.peak, truePeak.process (tp, loudnessChannels, run));

        for (int i = pos; i < pos + run; ++i)
        {
            const double l = left[i], r = right[i];

            for (int c = 0; c < loudnessChannels; ++c)
            {
                const double x = c == 0 ? l : r;
                const double k = kFilters[(size_t) c][1].run (kFilters[(size_t) c][0].run (x));
                current.loudnessEnergy += k * k;
            }

            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            current.midEnergy += m * m;
            current.sideEnergy += s * s;

            for (int b = 0; b < numBands; ++b)
            {
                auto& f = bandFilters[(size_t) b];
                double y = m;
                if (hasHighPass[(size_t) b]) y = f[1].run (f[0].run (y));
                if (hasLowPass[(size_t) b])  y = f[3].run (f[2].run (y));
                current.bands[(size_t) b] += y * y;
            }
        }

        samplesInBlock += run;
        pos += run;

        if (samplesInBlock >= blockLength)
        {
            const double scale = 1.0 / blockLength;
            current.loudnessEnergy *= scale;
            current.midEnergy *= scale;
            current.sideEnergy *= scale;
            for (auto& e : current.bands)
                e *= scale;

            if (produced < maxOut)
                out[produced] = current;
            ++produced;

            current = {};
            samplesInBlock = 0;
        }
    }

    return std::min (produced, maxOut);
}

} // namespace mm
