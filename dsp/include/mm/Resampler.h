#pragma once

#include <cstddef>
#include <vector>

namespace mm
{

/**
    High-quality offline sample-rate conversion (Kaiser-windowed sinc).

    Used when a reference file's sample rate differs from the session's. When converting
    down, the filter cutoff follows the new Nyquist frequency so nothing aliases.
    Not real-time: it allocates. Run it on a background thread.
*/
std::vector<float> resample (const float* input, size_t numInputSamples, double inputRate, double outputRate);

} // namespace mm
