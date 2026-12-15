#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "mm/TruePeakMeter.h"

namespace mm
{

/** The six tonal bands, low to high. */
enum Band { sub = 0, bass, lowMid, mid, highMid, air, numBands };

/** Band edges in Hz: band b covers bandEdges[b] .. bandEdges[b + 1]. */
constexpr std::array<double, numBands + 1> bandEdges { 20.0, 60.0, 200.0, 600.0, 2500.0, 8000.0, 20000.0 };

const char* bandName (int band) noexcept;

/**
    Measurements of 100 ms of stereo audio. Energies are mean squares, so blocks can be
    averaged by simple addition.
*/
struct FeatureBlock
{
    double loudnessEnergy = 0.0;               // K-weighted, summed over channels (BS.1770)
    std::array<double, numBands> bands {};     // band energy of the mid signal (L+R)/2
    double midEnergy = 0.0, sideEnergy = 0.0;  // (L+R)/2 and (L-R)/2
    float peak = 0.0f;                         // highest true peak in the block, linear
};

/** Statistics over a stretch of blocks (a reference region, or your recent audio). */
struct FeatureStats
{
    bool valid = false;
    double integratedLufs = -1.0e9;            // BS.1770 gated loudness
    std::array<double, numBands> tonalDb {};    // each band relative to the sum of all bands, dB
    double plrDb = 0.0;                        // peak-to-loudness ratio: true peak - integrated
    double peakDb = -1.0e9;
    double widthPercent = 0.0;                 // side share of the energy: 0 mono, 50 wide, 100 out of phase

    /**
        Combines blocks [first, first + count) with BS.1770 gating: 400 ms windows
        (4 blocks, 75 % overlap), absolute gate -70 LUFS, relative gate -10 LU. Tonal
        balance and width are averaged over the windows that pass the gates, so quiet
        intros and breaks do not skew them.
    */
    static FeatureStats compute (const FeatureBlock* blocks, size_t count);
};

/**
    Turns a stream of audio into FeatureBlocks, one every 100 ms.

    Real-time safety: prepare() allocates; process() and reset() do not.
*/
class FeatureExtractor
{
public:
    void prepare (double sampleRate);
    void reset();

    /**
        Feeds audio (1 or 2 channels). Returns the number of blocks completed; they are
        written to `out` (capacity `maxOut`; extra ones are dropped).
    */
    int process (const float* const* channels, int numChannels, int numSamples, FeatureBlock* out, int maxOut);

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double s1 = 0, s2 = 0;
        double run (double x) noexcept
        {
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return y;
        }
        void clear() noexcept { s1 = s2 = 0; }
    };

    static Biquad lowPass (double sampleRate, double freq);
    static Biquad highPass (double sampleRate, double freq);

    // K-weighting per channel (pre-filter shelf + RLB high-pass).
    std::array<std::array<Biquad, 2>, 2> kFilters;
    // Per band: two high-pass then two low-pass stages (4th order each side).
    std::array<std::array<Biquad, 4>, numBands> bandFilters;
    std::array<bool, numBands> hasHighPass {}, hasLowPass {};

    TruePeakMeter truePeak;

    int blockLength = 4800, samplesInBlock = 0;
    FeatureBlock current;
};

} // namespace mm
