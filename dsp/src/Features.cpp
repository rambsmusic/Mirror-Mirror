#include "mm/Features.h"

#include <algorithm>
#include <cmath>

#include "mm/LoudnessMeter.h"

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;

    // Q of each section of an 8th-order Butterworth filter.
    constexpr double sectionQ[] = { 0.5097955791041592, 0.6013448869350453, 0.8999762231364156, 2.5629154477415055 };

    double correlationOf (double ll, double rr, double lr) noexcept
    {
        const double scale = std::sqrt (ll * rr);
        return scale > 1.0e-15 ? std::max (-1.0, std::min (1.0, lr / scale)) : 0.0;
    }
}

const char* bandName (int band) noexcept
{
    static const char* names[] = { "Sub", "Bass", "Low-mid", "Mid", "High-mid", "Air" };
    return band >= 0 && band < numBands ? names[band] : "";
}

const char* bandRangeText (int band) noexcept
{
    static const char* ranges[] = { "20-60 Hz", "60-200 Hz", "200-600 Hz", "0.6-2.5 kHz", "2.5-8 kHz", "8-20 kHz" };
    return band >= 0 && band < numBands ? ranges[band] : "";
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
    std::array<double, numBands> bandLL {}, bandRR {}, bandLR {};
    double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;

    for (size_t w = 0; w < numWindows; ++w)
    {
        if (windowEnergy[w] <= absoluteGate || windowEnergy[w] <= relativeGate)
            continue;

        gatedSum += windowEnergy[w];
        ++gated;

        for (size_t k = w; k < w + 4; ++k)
        {
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                bandSum[b] += blocks[k].bands[b];
                bandLL[b] += blocks[k].bandLeft[b];
                bandRR[b] += blocks[k].bandRight[b];
                bandLR[b] += blocks[k].bandCross[b];
            }
            sumLL += blocks[k].leftEnergy;
            sumRR += blocks[k].rightEnergy;
            sumLR += blocks[k].crossEnergy;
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
    {
        const double e = bandSum[(size_t) b];
        stats.tonalDb[(size_t) b] = total > 0.0 && e > 0.0 ? 10.0 * std::log10 (e / total) : -100.0;
        stats.bandDb[(size_t) b] = e > 0.0 ? std::max (-100.0, 10.0 * std::log10 (e / (4.0 * (double) gated))) : -100.0;
    }

    stats.correlation = correlationOf (sumLL, sumRR, sumLR);
    for (size_t b = 0; b < (size_t) numBands; ++b)
        stats.bandCorrelation[b] = correlationOf (bandLL[b], bandRR[b], bandLR[b]);

    stats.widthPercent = midSum + sideSum > 0.0 ? 100.0 * sideSum / (midSum + sideSum) : 0.0;

    float peak = 0.0f;
    for (size_t k = 0; k < count; ++k)
        peak = std::max (peak, blocks[k].peak);

    stats.peakDb = peak > 0.0f ? 20.0 * std::log10 ((double) peak) : -1.0e9;
    stats.plrDb = stats.peakDb - stats.integratedLufs;
    return stats;
}

std::array<double, numBands> tonalDifference (const FeatureStats& yours, const FeatureStats& theirs) noexcept
{
    static_assert (numBands % 2 == 0, "the median below averages the two middle values");

    std::array<double, numBands> diff {};
    for (size_t b = 0; b < diff.size(); ++b)
        diff[b] = yours.bandDb[b] - theirs.bandDb[b];

    auto sorted = diff;
    std::sort (sorted.begin(), sorted.end());
    const double offset = 0.5 * (sorted[numBands / 2 - 1] + sorted[numBands / 2]);

    for (auto& d : diff)
        d -= offset;
    return diff;
}

//==============================================================================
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

    // The lowest band keeps everything below 60 Hz and the top band everything above 8 kHz,
    // so the six bands together cover the whole spectrum.
    for (int b = 0; b < numBands; ++b)
    {
        hasHighPass[(size_t) b] = b > 0;
        hasLowPass[(size_t) b] = b < numBands - 1;

        for (int edge = 0; edge < 2; ++edge)
        {
            const double freq = std::min (bandEdges[(size_t) (b + edge)], 0.45 * sampleRate);
            const double k = std::tan (pi * freq / sampleRate);

            for (int i = 0; i < sectionsPerEdge; ++i)
            {
                auto& f = bandFilters[(size_t) b][(size_t) (edge * sectionsPerEdge + i)];
                const double norm = 1.0 / (1.0 + k / sectionQ[i] + k * k);
                f.b0 = edge == 0 ? norm : k * k * norm;
                f.b1 = edge == 0 ? -2.0 * norm : 2.0 * k * k * norm;
                f.b2 = f.b0;
                f.a1 = 2.0 * (k * k - 1.0) * norm;
                f.a2 = (1.0 - k / sectionQ[i] + k * k) * norm;
            }
        }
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

            current.leftEnergy += l * l;
            current.rightEnergy += r * r;
            current.crossEnergy += l * r;

            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                auto& f = bandFilters[b];
                double y[2] = { l, r };
                if (hasHighPass[b])
                    for (size_t k = 0; k < sectionsPerEdge; ++k)
                        f[k].run (y);
                if (hasLowPass[b])
                    for (size_t k = sectionsPerEdge; k < 2 * sectionsPerEdge; ++k)
                        f[k].run (y);

                current.bandLeft[b] += y[0] * y[0];
                current.bandRight[b] += y[1] * y[1];
                current.bandCross[b] += y[0] * y[1];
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
            current.leftEnergy *= scale;
            current.rightEnergy *= scale;
            current.crossEnergy *= scale;
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                current.bandLeft[b] *= scale;
                current.bandRight[b] *= scale;
                current.bandCross[b] *= scale;
                current.bands[b] = 0.5 * (current.bandLeft[b] + current.bandRight[b]);
            }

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
