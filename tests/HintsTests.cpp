#include <catch2/catch_test_macros.hpp>

#include "mm/Hints.h"

namespace
{
    mm::HintEngine::Differences lowEndShort (double db)
    {
        mm::HintEngine::Differences d;
        d.valid = true;
        d.tonalDb[mm::sub] = db;
        d.tonalDb[mm::bass] = db;
        return d;
    }

    void run (mm::HintEngine& e, const mm::HintEngine::Differences& d, double seconds)
    {
        for (double t = 0; t < seconds - 1.0e-9; t += 0.1)
            e.update (d, 0.1);
    }
}

TEST_CASE ("A hint appears only after the difference holds for 2 seconds", "[hints]")
{
    mm::HintEngine e;
    run (e, lowEndShort (-3.0), 1.9);
    CHECK (e.getHints().empty());
    run (e, lowEndShort (-3.0), 0.2);
    REQUIRE (e.getHints().size() == 1);
    CHECK (e.getHints()[0].text.find ("Missing low end") == 0);
    CHECK (e.getHints()[0].text.find ("3.0 dB") != std::string::npos);
}

TEST_CASE ("Small or brief differences never show (no flicker)", "[hints]")
{
    mm::HintEngine e;
    run (e, lowEndShort (-1.5), 10.0);          // below threshold
    CHECK (e.getHints().empty());

    for (int i = 0; i < 20; ++i)                // big, but never 2 s in a row
    {
        run (e, lowEndShort (-5.0), 1.5);
        run (e, lowEndShort (0.0), 0.5);
    }
    CHECK (e.getHints().empty());
}

TEST_CASE ("A hint stays through a small dip and goes after it is gone for 2 s", "[hints]")
{
    mm::HintEngine e;
    run (e, lowEndShort (-4.0), 2.1);
    REQUIRE (e.getHints().size() == 1);
    run (e, lowEndShort (-1.5), 5.0);           // still above 60 % of the threshold
    CHECK (e.getHints().size() == 1);
    run (e, lowEndShort (-0.5), 1.0);
    CHECK (e.getHints().size() == 1);
    run (e, lowEndShort (-0.5), 1.1);
    CHECK (e.getHints().empty());
}

TEST_CASE ("At most 3 hints, biggest first", "[hints]")
{
    mm::HintEngine e;
    mm::HintEngine::Differences d;
    d.valid = true;
    d.tonalDb[mm::sub] = d.tonalDb[mm::bass] = -3.0;   // 1.5x threshold
    d.tonalDb[mm::highMid] = d.tonalDb[mm::air] = 6.0; // 3x
    d.plrDb = -5.0;                                    // 2.5x
    d.widthPercent = -10.0;                            // 1.25x
    run (e, d, 2.5);

    auto hints = e.getHints();
    REQUIRE (hints.size() == 3);
    CHECK (hints[0].topic == mm::HintEngine::topEnd);
    CHECK (hints[1].topic == mm::HintEngine::dynamics);
    CHECK (hints[2].topic == mm::HintEngine::lowEnd);
    CHECK (hints[1].text.find ("Less dynamic") == 0);
}

TEST_CASE ("Hints name what you compare against", "[hints]")
{
    mm::HintEngine e;
    e.setComparisonName ("the pre-master");
    mm::HintEngine::Differences d;
    d.valid = true;
    d.loudnessLu = 4.0;
    run (e, d, 2.5);
    REQUIRE (e.getHints().size() == 1);
    CHECK (e.getHints()[0].text == "Louder than the pre-master (4.0 LU)");
}

TEST_CASE ("Extra bass gives a bass hint, not hints about the bands that did not change", "[hints]")
{
    mm::FeatureStats ref, you;
    ref.valid = you.valid = true;
    ref.bandDb = { -13.0, -17.0, -29.0, -29.0, -31.0, -35.0 };
    you.bandDb = { -9.0, -13.0, -29.0, -29.0, -31.0, -35.0 };

    mm::HintEngine e;
    run (e, mm::HintEngine::Differences::between (you, ref), 3.0);
    REQUIRE (e.getHints().size() == 1);
    CHECK (e.getHints()[0].text.find ("More low end") == 0);
}
