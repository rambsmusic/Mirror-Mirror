#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "mm/AudioRing.h"

TEST_CASE ("Ring returns exactly what was written, by absolute position", "[ring]")
{
    mm::AudioRing ring;
    ring.prepare (2, 1000); // rounds up to 1024
    REQUIRE (ring.getCapacity() == 1024);

    std::vector<float> left (300), right (300);
    uint64_t counter = 0;

    for (int block = 0; block < 20; ++block)
    {
        for (int i = 0; i < 300; ++i)
        {
            left[(size_t) i] = (float) (counter + (uint64_t) i);
            right[(size_t) i] = -(float) (counter + (uint64_t) i);
        }
        const float* in[] = { left.data(), right.data() };
        ring.write (in, 2, 300);
        counter += 300;
    }

    REQUIRE (ring.getWritten() == counter);

    std::vector<float> a (100), b (100);
    float* out[] = { a.data(), b.data() };
    const uint64_t start = counter - 250;
    REQUIRE (ring.read (out, 2, start, 100));
    for (int i = 0; i < 100; ++i)
    {
        CHECK (a[(size_t) i] == (float) (start + (uint64_t) i));
        CHECK (b[(size_t) i] == -(float) (start + (uint64_t) i));
    }
}

TEST_CASE ("Ring refuses ranges that are not written yet or already gone", "[ring]")
{
    mm::AudioRing ring;
    ring.prepare (1, 1024);

    std::vector<float> block (512, 1.0f);
    const float* in[] = { block.data() };
    for (int i = 0; i < 4; ++i)
        ring.write (in, 1, 512); // 2048 written

    std::vector<float> out (64);
    float* o[] = { out.data() };
    CHECK_FALSE (ring.read (o, 1, 2048 - 32, 64)); // runs past the newest sample
    CHECK_FALSE (ring.read (o, 1, 0, 64));         // overwritten long ago
    CHECK (ring.read (o, 1, 2048 - 64, 64));
}

TEST_CASE ("Mono input fills every ring channel", "[ring]")
{
    mm::AudioRing ring;
    ring.prepare (2, 64);
    std::vector<float> mono (8, 0.5f);
    const float* in[] = { mono.data() };
    ring.write (in, 1, 8);

    std::vector<float> a (8), b (8);
    float* out[] = { a.data(), b.data() };
    REQUIRE (ring.read (out, 2, 0, 8));
    CHECK (b[7] == 0.5f);
}

#include "mm/SpscQueue.h"

TEST_CASE ("Queue keeps order and refuses to overflow", "[ring]")
{
    mm::SpscQueue<int, 4> q;
    for (int i = 0; i < 4; ++i)
        REQUIRE (q.push (i));
    CHECK_FALSE (q.push (99));

    int v = -1;
    for (int i = 0; i < 4; ++i)
    {
        REQUIRE (q.pop (v));
        CHECK (v == i);
    }
    CHECK_FALSE (q.pop (v));
    CHECK (q.push (5));
}
