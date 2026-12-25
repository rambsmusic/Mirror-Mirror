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

/** The band's range as text, e.g. "200-600 Hz". */
const char* bandRangeText (int band) noexcept;

/**
    Measurements of 100 ms of stereo audio. Energies are mean squares, so blocks can be
    averaged by simple addition.
*/
struct FeatureBlock
{
    double loudnessEnergy = 0.0;               // K-weighted, summed over channels (BS.1770)
    std::array<double, numBands> bands {};     // band energy, average of left and right (so wide sounds count too)
    std::array<double, numBands> bandLeft {}, bandRight {}, bandCross {}; // L*L, R*R and L*R per band, for correlation
    double midEnergy = 0.0, sideEnergy = 0.0;  // (L+R)/2 and (L-R)/2
    double leftEnergy = 0.0, rightEnergy = 0.0, crossEnergy = 0.0; // L*L, R*R and L*R
    float peak = 0.0f;                         // highest true peak in the block, linear
};

/** Statistics over a stretch of blocks (a reference region, or your recent audio). */
struct FeatureStats
{
    bool valid = false;
    double integratedLufs = -1.0e9;            // BS.1770 gated loudness
    std::array<double, numBands> tonalDb {};    // each band relative to the sum of all bands, dB (for drawing)
    std::array<double, numBands> bandDb {};     // absolute band level, dB (for comparing, see tonalDifference)
    double plrDb = 0.0;                        // peak-to-loudness ratio: true peak - integrated
    double peakDb = -1.0e9;
    double widthPercent = 0.0;                 // side share of the energy: 0 mono, 50 wide, 100 out of phase

    /**
        Phase correlation, -1..+1, overall and per band: +1 is mono, 0 is unrelated sides
        (or one side only), below 0 means that part gets quieter or vanishes in mono.
    */
    double correlation = 0.0;
    std::array<double, numBands> bandCorrelation {};

    /** False when a band is practically silent, so its correlation means nothing. */
    bool hasBand (int band) const noexcept { return valid && bandDb[(size_t) band] > -75.0; }

    /**
        Combines blocks [first, first + count) with BS.1770 gating: 400 ms windows
        (4 blocks, 75 % overlap), absolute gate -70 LUFS, relative gate -10 LU. Tonal
        balance and width are averaged over the windows that pass the gates, so quiet
        intros and breaks do not skew them.
    */
    static FeatureStats compute (const FeatureBlock* blocks, size_t count);
};

/**
    Tonal difference per band in dB (yours minus theirs), independent of overall level.

    The overall level offset is the median of the six band differences. Comparing each
    band's share of the total instead would be wrong: bass holds most of the energy in club
    music, so boosting only the bass would make every other band look quieter.
*/
std::array<double, numBands> tonalDifference (const FeatureStats& yours, const FeatureStats& theirs) noexcept;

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

    // K-weighting per channel (pre-filter shelf + RLB high-pass).
    std::array<std::array<Biquad, 2>, 2> kFilters;
    // One filter section running left and right side by side (same coefficients).
    struct StereoBiquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double s1[2] {}, s2[2] {};
        void run (double (&x)[2]) noexcept
        {
            for (int c = 0; c < 2; ++c)
            {
                const double y = b0 * x[c] + s1[c];
                s1[c] = b1 * x[c] - a1 * y + s2[c];
                s2[c] = b2 * x[c] - a2 * y;
                x[c] = y;
            }
        }
        void clear() noexcept { s1[0] = s1[1] = s2[0] = s2[1] = 0; }
    };

    // Per band: an 8th-order Butterworth high-pass, then an 8th-order low-pass. Steep, so a
    // loud bass does not leak into the neighbouring bands, and the bands' energies add up to
    // the whole signal at the crossover points.
    static constexpr int sectionsPerEdge = 4;
    std::array<std::array<StereoBiquad, 2 * sectionsPerEdge>, numBands> bandFilters;
    std::array<bool, numBands> hasHighPass {}, hasLowPass {};

    TruePeakMeter truePeak;

    int blockLength = 4800, samplesInBlock = 0;
    FeatureBlock current;
};

} // namespace mm
