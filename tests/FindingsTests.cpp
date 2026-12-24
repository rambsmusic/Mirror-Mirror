#include <catch2/catch_test_macros.hpp>

#include <set>

#include "mm/Findings.h"

using mm::Finding;
using mm::FindingsTarget;

namespace
{
    mm::FeatureStats club()
    {
        mm::FeatureStats s;
        s.valid = true;
        s.integratedLufs = -8.0;
        s.bandDb = { -13.0, -17.0, -29.0, -29.0, -31.0, -35.0 };
        s.plrDb = 7.0;
        s.peakDb = -1.0;
        s.widthPercent = 10.0;
        s.correlation = 0.8;
        s.bandCorrelation = { 1.0, 0.95, 0.7, 0.7, 0.5, 0.4 };
        return s;
    }
}

TEST_CASE ("No differences, no findings", "[findings]")
{
    CHECK (mm::makeFindings (club(), club(), FindingsTarget::reference, false, 1).empty());
    CHECK (mm::makeFindings ({}, club(), FindingsTarget::reference, false, 1).empty());
}

TEST_CASE ("Missing bass: number, reason and advice", "[findings]")
{
    auto you = club();
    you.bandDb[mm::sub] -= 3.0;
    you.bandDb[mm::bass] -= 3.0;
    const auto f = mm::makeFindings (you, club(), FindingsTarget::reference, false, 1);
    REQUIRE (f.size() == 1);
    CHECK (f[0].topic == Finding::Topic::lowEnd);
    CHECK (f[0].title == "Low end: 3.0 dB under the reference");
    CHECK_FALSE (f[0].why.empty());
    CHECK_FALSE (f[0].tip.empty());
}

TEST_CASE ("Roast keeps the same findings and numbers, only the text changes", "[findings]")
{
    auto you = club();
    you.bandDb[mm::sub] -= 3.0;
    you.bandDb[mm::bass] -= 3.0;
    you.bandCorrelation[mm::sub] = -0.35;
    you.widthPercent = 27.0;
    you.plrDb = 4.0;
    you.integratedLufs = -5.0;
    you.peakDb = 0.6;
    you.bandDb[mm::lowMid] += 4.0;

    const auto a = mm::makeFindings (you, club(), FindingsTarget::reference, false, 7);
    const auto b = mm::makeFindings (you, club(), FindingsTarget::reference, true, 7);
    REQUIRE (a.size() == 5);
    REQUIRE (b.size() == 5);
    bool phase = false;
    for (size_t i = 0; i < a.size(); ++i)
    {
        CHECK (a[i].title == b[i].title);
        CHECK (a[i].why != b[i].why);
        if (i > 0)
            CHECK (a[i].severity <= a[i - 1].severity);
        phase = phase || a[i].title == "Sub is out of phase (correlation -0.35)";
    }
    CHECK (phase);
}

TEST_CASE ("Phase that the reference has too is not a finding", "[findings]")
{
    auto you = club(), ref = club();
    you.bandCorrelation[mm::air] = -0.1;
    ref.bandCorrelation[mm::air] = -0.15;
    CHECK (mm::makeFindings (you, ref, FindingsTarget::reference, false, 1).empty());
    ref.bandCorrelation[mm::air] = 0.6;
    CHECK (mm::makeFindings (you, ref, FindingsTarget::reference, false, 1).size() == 1);
}

TEST_CASE ("Before/after: being louder than the pre-master is expected", "[findings]")
{
    auto pre = club();
    pre.integratedLufs = -16.0;
    pre.plrDb = 10.0;
    CHECK (mm::makeFindings (club(), pre, FindingsTarget::premaster, false, 1).empty());
}

TEST_CASE ("Texts vary between tests", "[findings]")
{
    auto you = club();
    you.bandDb[mm::sub] -= 3.0;
    you.bandDb[mm::bass] -= 3.0;
    std::set<std::string> jokes;
    for (uint32_t seed = 0; seed < 6; ++seed)
        jokes.insert (mm::makeFindings (you, club(), FindingsTarget::reference, true, seed)[0].why);
    CHECK (jokes.size() >= 3);
}
