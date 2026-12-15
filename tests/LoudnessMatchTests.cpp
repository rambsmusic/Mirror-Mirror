#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mm/LoudnessMatch.h"

using Catch::Approx;

TEST_CASE ("The louder signal is turned down, never the quieter one up", "[match]")
{
    auto louderTrack = mm::LoudnessMatch::compute (-8.0, -11.5);
    CHECK (louderTrack.trackDb == Approx (-3.5));
    CHECK (louderTrack.otherDb == 0.0);

    auto louderReference = mm::LoudnessMatch::compute (-14.0, -9.0);
    CHECK (louderReference.trackDb == 0.0);
    CHECK (louderReference.otherDb == Approx (-5.0));

    auto equal = mm::LoudnessMatch::compute (-10.0, -10.0);
    CHECK (equal.trackDb == 0.0);
    CHECK (equal.otherDb == 0.0);
}

TEST_CASE ("No reading yet means no correction", "[match]")
{
    auto g = mm::LoudnessMatch::compute (-1.0e9, -9.0);
    CHECK (g.trackDb == 0.0);
    CHECK (g.otherDb == 0.0);
}

TEST_CASE ("Correction is limited", "[match]")
{
    auto g = mm::LoudnessMatch::compute (-5.0, -60.0);
    CHECK (g.trackDb == Approx (-mm::LoudnessMatch::maxCutDb));
}
