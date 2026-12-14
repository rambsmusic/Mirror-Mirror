#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace mm
{

/**
    Loudness meter following ITU-R BS.1770-4 / EBU R128.

    - K-weighting (pre-filter shelf + RLB high-pass), coefficients derived for any sample rate.
    - Momentary loudness: 400 ms sliding window, updated every 100 ms.
    - Short-term loudness: 3 s sliding window, updated every 100 ms.
    - Integrated loudness: 400 ms gating blocks with 75 % overlap, absolute gate at -70 LUFS
      and relative gate at -10 LU. Uses a fixed-size histogram, so it can run forever
      without allocating.

    Real-time safety: prepare() allocates. process(), reset(), resetIntegrated() and the
    getters never allocate or lock, so they are safe on the audio thread.
*/
class LoudnessMeter
{
public:
    /** Value returned when there is nothing to measure yet (or only silence). */
    static constexpr double silence = -1.0e9;

    void prepare (double sampleRate, int numChannels);

    /** Clears every reading, including the filter state. */
    void reset();

    /** Clears only the integrated measurement (the "Reset" button). */
    void resetIntegrated();

    void process (const float* const* channels, int numChannels, int numSamples);

    double getMomentaryLufs() const noexcept  { return momentaryLufs; }
    double getShortTermLufs() const noexcept  { return shortTermLufs; }
    double getIntegratedLufs() const noexcept { return integratedLufs; }

    /** Converts mean-square energy to LUFS (BS.1770 eq. 2). */
    static double energyToLufs (double meanSquare) noexcept;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    struct ChannelState
    {
        // Direct form II transposed, one pair of state variables per stage.
        double s1a = 0, s2a = 0, s1b = 0, s2b = 0;
    };

    static constexpr int subBlocksPerMomentary = 4;   // 4 x 100 ms = 400 ms
    static constexpr int subBlocksPerShortTerm = 30;  // 30 x 100 ms = 3 s
    static constexpr double histogramMinLufs = -70.0;
    static constexpr double histogramMaxLufs = 10.0;
    static constexpr double histogramStep = 0.01;     // LU per bin
    static constexpr int histogramBins = (int) ((histogramMaxLufs - histogramMinLufs) / histogramStep);

    void finishSubBlock();
    void addGatingBlock (double meanSquare);
    void updateIntegrated();

    Biquad shelf, highPass;
    std::vector<ChannelState> channelStates;
    std::vector<double> channelWeights;

    int subBlockLength = 4800;
    int samplesInSubBlock = 0;
    double subBlockEnergy = 0.0;                      // sum over samples of weighted squares

    std::array<double, subBlocksPerShortTerm> ring {}; // energy sums of the last 30 sub-blocks
    int ringPos = 0;
    int subBlocksSinceIntegratedReset = 0;

    std::vector<double> histEnergy;                   // sum of gating-block mean squares per bin
    std::vector<unsigned int> histCount;              // number of gating blocks per bin

    double momentaryLufs = silence;
    double shortTermLufs = silence;
    double integratedLufs = silence;
};

} // namespace mm
