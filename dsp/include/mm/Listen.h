#pragma once

#include <array>

#include "mm/Features.h"

namespace mm
{

/** What part of the stereo picture you hear. */
enum class ListenMode { stereo = 0, mono, mid, side };

/**
    Listening tools on the output: mono / mid / side and a single frequency band.

    Changes are crossfaded so they never click. With stereo and all bands selected the audio
    passes through bit for bit.

    Real-time safety: prepare() computes the filters; everything else is allocation free.
*/
class ListenProcessor
{
public:
    static constexpr int allBands = -1;

    void prepare (double sampleRate);
    void reset() noexcept;

    /** Processes stereo audio in place. `band` is an mm::Band or allBands. */
    void process (float* left, float* right, int numSamples, ListenMode mode, int band) noexcept;

private:
    struct Section { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    using Filter = std::array<Section, 4>;                  // 4th-order high-pass + 4th-order low-pass
    struct State { double s1[2] {}, s2[2] {}; };

    struct Path                                             // one selectable sound: all, or one band
    {
        int band = allBands;
        std::array<State, 4> state {};
    };

    void run (Path&, double& l, double& r) const noexcept;

    std::array<Filter, numBands> filters {};
    Path current, previous;
    float bandFade = 1.0f;                                  // 0 = previous path, 1 = current path

    // Output = matrix * input. Entries glide in straight lines.
    std::array<float, 4> matrix { 1, 0, 0, 1 };
    float step = 0.001f;
};

} // namespace mm
