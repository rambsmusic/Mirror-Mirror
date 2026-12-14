#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>

namespace mm
{

/**
    Single-producer / single-consumer multichannel ring buffer addressed by absolute
    sample index.

    The producer appends audio and bumps a running sample counter. The consumer asks for
    any range by absolute index; the read fails (returns false) if that range is not
    written yet or has already been overwritten. Used to pass the pre-master audio from
    the first copy of the plugin to the last one, and to hand audio to background analysis.

    Real-time safety: prepare() allocates. write(), read() and getWritten() never allocate
    or lock.
*/
class AudioRing
{
public:
    /** capacity is rounded up to a power of two. */
    void prepare (int numChannels, int capacity)
    {
        int size = 1;
        while (size < capacity)
            size <<= 1;

        mask = (uint64_t) size - 1;
        data.assign ((size_t) std::max (1, numChannels), std::vector<float> ((size_t) size, 0.0f));
        written.store (0);
    }

    int getNumChannels() const noexcept { return (int) data.size(); }
    int getCapacity() const noexcept    { return (int) (mask + 1); }

    /** Total samples written so far (the index one past the newest sample). */
    uint64_t getWritten() const noexcept { return written.load (std::memory_order_acquire); }

    /** Producer side. Channels the ring does not have are ignored; missing ones repeat the last given. */
    void write (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (data.empty() || numChannels <= 0 || numSamples <= 0)
            return;

        const uint64_t start = written.load (std::memory_order_relaxed);

        for (size_t c = 0; c < data.size(); ++c)
        {
            const float* src = channels[std::min ((int) c, numChannels - 1)];
            float* dst = data[c].data();

            for (int i = 0; i < numSamples; ++i)
                dst[(start + (uint64_t) i) & mask] = src[i];
        }

        written.store (start + (uint64_t) numSamples, std::memory_order_release);
    }

    /**
        Consumer side: copies samples [start, start + numSamples) into dest.
        Returns false (and leaves dest untouched or partly written) if that range is not
        available. A margin of one block is kept so the producer cannot overwrite
        the range while it is being copied.
    */
    bool read (float* const* dest, int numChannels, uint64_t start, int numSamples) const noexcept
    {
        if (data.empty() || numSamples <= 0)
            return numSamples == 0;

        if (! isAvailable (start, numSamples, getWritten()))
            return false;

        for (int c = 0; c < numChannels; ++c)
        {
            const float* src = data[(size_t) std::min (c, (int) data.size() - 1)].data();
            for (int i = 0; i < numSamples; ++i)
                dest[c][i] = src[(start + (uint64_t) i) & mask];
        }

        // The producer may have run ahead while we copied: check the oldest sample survived.
        return isAvailable (start, numSamples, getWritten());
    }

private:
    bool isAvailable (uint64_t start, int numSamples, uint64_t end) const noexcept
    {
        const uint64_t capacity = mask + 1;
        const uint64_t safety = capacity / 4; // room for the producer to keep writing during a copy

        return start + (uint64_t) numSamples <= end
            && end - start <= capacity - safety;
    }

    std::vector<std::vector<float>> data;
    uint64_t mask = 0;
    std::atomic<uint64_t> written { 0 };
};

} // namespace mm
