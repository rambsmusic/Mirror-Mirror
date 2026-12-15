#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace mm
{

/**
    Fixed-size single-producer / single-consumer queue. push() and pop() never allocate
    or lock, so the audio thread can hand measurements to the UI thread.
    If the queue is full, push() drops the item and returns false.
*/
template <typename T, size_t Capacity>
class SpscQueue
{
public:
    bool push (const T& item) noexcept
    {
        const size_t w = writeIndex.load (std::memory_order_relaxed);
        const size_t next = (w + 1) % (Capacity + 1);
        if (next == readIndex.load (std::memory_order_acquire))
            return false;

        items[w] = item;
        writeIndex.store (next, std::memory_order_release);
        return true;
    }

    bool pop (T& item) noexcept
    {
        const size_t r = readIndex.load (std::memory_order_relaxed);
        if (r == writeIndex.load (std::memory_order_acquire))
            return false;

        item = items[r];
        readIndex.store ((r + 1) % (Capacity + 1), std::memory_order_release);
        return true;
    }

private:
    std::array<T, Capacity + 1> items {};
    std::atomic<size_t> writeIndex { 0 }, readIndex { 0 };
};

} // namespace mm
