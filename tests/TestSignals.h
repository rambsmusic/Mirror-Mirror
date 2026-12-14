#pragma once

#include <cmath>
#include <vector>

namespace mmtest
{

constexpr double pi = 3.14159265358979323846;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

/** A multichannel test signal stored as one vector per channel. */
struct Signal
{
    std::vector<std::vector<float>> channels;

    int numChannels() const { return (int) channels.size(); }
    int numSamples() const { return channels.empty() ? 0 : (int) channels[0].size(); }

    void append (const Signal& other)
    {
        if (channels.empty())
            channels.resize (other.channels.size());

        for (size_t c = 0; c < channels.size(); ++c)
            channels[c].insert (channels[c].end(), other.channels[c].begin(), other.channels[c].end());
    }
};

/** Sine wave with the same content on every channel. levelDb is the peak level in dBFS. */
inline Signal sine (double sampleRate, double frequency, double levelDb, double seconds,
                    int numChannels = 2, double phaseRadians = 0.0)
{
    const auto n = (size_t) std::lround (sampleRate * seconds);
    const double amp = dbToGain (levelDb);

    Signal s;
    s.channels.assign ((size_t) numChannels, std::vector<float> (n));

    for (size_t i = 0; i < n; ++i)
    {
        const auto v = (float) (amp * std::sin (2.0 * pi * frequency * (double) i / sampleRate + phaseRadians));
        for (auto& ch : s.channels)
            ch[i] = v;
    }

    return s;
}

inline Signal silence (double sampleRate, double seconds, int numChannels = 2)
{
    Signal s;
    s.channels.assign ((size_t) numChannels, std::vector<float> ((size_t) std::lround (sampleRate * seconds), 0.0f));
    return s;
}

/** Feeds a signal to a meter in blocks of the given size, like a DAW would. */
template <typename Meter>
void feed (Meter& meter, const Signal& s, int blockSize)
{
    std::vector<const float*> ptrs ((size_t) s.numChannels());

    for (int pos = 0; pos < s.numSamples(); pos += blockSize)
    {
        const int len = std::min (blockSize, s.numSamples() - pos);
        for (int c = 0; c < s.numChannels(); ++c)
            ptrs[(size_t) c] = s.channels[(size_t) c].data() + pos;

        meter.process (ptrs.data(), s.numChannels(), len);
    }
}

} // namespace mmtest
