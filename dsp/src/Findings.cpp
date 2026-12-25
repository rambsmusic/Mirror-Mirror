#include "mm/Findings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mm
{

namespace
{
    using Topic = Finding::Topic;

    struct Phrase { const char* why; const char* tip; };

    /** Two or three phrases for one finding, normal and roast. */
    struct Bank { std::vector<Phrase> normal, roast; };

    const Bank& referenceBank (Topic topic, bool more)
    {
        static const Bank lowLess {
            { { "Kick and bass will feel small on a club system.", "Try a gentle boost around 60-100 Hz, or turn the bass up in the mix." },
              { "The track loses weight next to the reference.", "Check the kick and bass levels first, then add a little around 80 Hz." } },
            { { "Your bass is so shy it needs a permission slip.", "Try a gentle boost around 60-100 Hz before the club asks for a refund." },
              { "The subwoofer thinks it has the night off.", "Turn the kick and bass up a little around 60-100 Hz and put it back to work." },
              { "This low end is on a diet nobody asked for.", "Feed it: a small boost around 80 Hz, one dB at a time." } } };
        static const Bank lowMore {
            { { "Too much low end eats headroom and hides the rest of the mix.", "Try turning the bass down a little, or a small cut around 60-100 Hz." },
              { "On a big system the bass will cover everything else.", "Lower the bass a little, or cut a bit where kick and bass overlap." } },
            { { "Your bass moved in and threw everyone else out.", "Turn it down a little around 60-100 Hz so the rest can come home." },
              { "The neighbours three streets away already know the bassline.", "Try a small cut around 60-100 Hz. They need sleep too." },
              { "That is not low end, that is a weather warning.", "Lower the bass a little and let the kick through." } } };
        static const Bank lowMidLess {
            { { "The track can sound thin and cold.", "Try a small wide boost around 250-400 Hz." },
              { "The body of the synths and vocals is missing.", "Check for low-cuts set too high, then add a little around 300 Hz." } },
            { { "This mix is so thin you can see through it.", "Give it some body: a small wide boost around 250-400 Hz." },
              { "Somebody low-cut this until only the skeleton was left.", "Lower your low-cut filters and add a little around 300 Hz." },
              { "Warm? This track needs a sweater.", "Try a small wide boost around 250-400 Hz." } } };
        static const Bank lowMidMore {
            { { "This range makes a mix sound muddy.", "Try a small cut around 250-400 Hz on pads, synths or the busiest channel." },
              { "Kick and bass lose definition behind it.", "Low-cut the channels that do not need this range, then cut a little around 300 Hz." } },
            { { "There is enough mud here to open a spa.", "Try a small cut around 250-400 Hz on the pads and synths." },
              { "Your mix sounds like it is playing from under a blanket.", "Pull the blanket off: a small cut around 300 Hz." },
              { "Everyone in this mix is standing in the same doorway.", "Low-cut what does not need to be there, then cut a little around 300 Hz." } } };
        static const Bank midLess {
            { { "Lead and vocals step back, mostly on phones and small speakers.", "Turn the lead up a little, or try a small boost around 1-2 kHz." },
              { "The hook is harder to follow on small speakers.", "Try a small wide boost around 1-2 kHz." } },
            { { "Your lead is hiding behind the couch.", "Call it out with a small boost around 1-2 kHz." },
              { "On a phone this track becomes a rumour.", "Turn the lead up a little, or add some 1-2 kHz." },
              { "The hook is in witness protection.", "Bring it back with a small wide boost around 1-2 kHz." } } };
        static const Bank midMore {
            { { "It can sound boxy or nasal and tire the ear.", "Try a small cut around 800 Hz-1.5 kHz on the lead or vocals." },
              { "The middle pushes to the front and covers the drums.", "Turn the lead down a little, or make a small wide cut around 1 kHz." } },
            { { "This mix is talking through its nose.", "Try a small cut around 800 Hz-1.5 kHz." },
              { "Your lead grabbed the mic and will not give it back.", "Turn it down a little, or cut a bit around 1 kHz." },
              { "It sounds like the whole band is inside a telephone.", "Hang up: a small wide cut around 1 kHz." } } };
        static const Bank topLess {
            { { "Hats and details sound dull next to the reference.", "Try a small shelf boost above 8 kHz." },
              { "The track feels closed and far away.", "Turn the hats up a little, or add a gentle shelf above 8 kHz." } },
            { { "Did someone leave a pillow on the speakers?", "Take it off: a small shelf boost above 8 kHz." },
              { "Your hi-hats are whispering in a nightclub.", "Turn them up a little, or add a gentle shelf above 8 kHz." },
              { "This mix is wearing sunglasses indoors.", "Let some light in with a small shelf boost above 8 kHz." } } };
        static const Bank topMore {
            { { "It can get tiring at high volume.", "Try a small shelf cut above 8 kHz, or turn the hats down a little." },
              { "On a loud system this will feel harsh.", "Look for the harsh spot around 3-8 kHz and cut a little there." } },
            { { "Your hi-hats could open a tin can.", "Try a small shelf cut above 8 kHz. Dogs will thank you." },
              { "This top end should come with safety glasses.", "Turn the hats down a little, or cut a bit around 3-8 kHz." },
              { "Dentists use this frequency.", "Be kind: a small shelf cut above 8 kHz." } } };
        static const Bank dynLess {
            { { "The track is squashed harder, so the kick loses punch.", "Give the limiter 1-2 dB less input and listen to the kick." },
              { "It gets loud, but it stops hitting.", "Ease off the clipper or limiter a little." } },
            { { "Your limiter is working overtime and wants to talk to a lawyer.", "Give it 1-2 dB less input and let the kick breathe." },
              { "This waveform is a brick. You could build a house with it.", "Ease off the clipper or limiter by 1-2 dB." },
              { "The kick asked for some air. The limiter said no.", "Lower the limiter input by 1-2 dB." } } };
        static const Bank dynMore {
            { { "Peaks jump out more, so the track will sound quieter at the same peak level.", "Try a little clipping on the drums before the limiter." },
              { "It is punchy, but it has less density than the reference.", "Add gentle compression, or let the clipper catch the drum peaks." } },
            { { "Your drums jump out like a bad horror movie.", "Catch those peaks with a little clipping before the limiter." },
              { "The peaks are having a party and the rest of the mix was not invited.", "Try a little clipping on the drums, then the limiter." },
              { "Your limiter is on holiday. Nice for it.", "Call it back: a bit more clipping or limiting, 1-2 dB." } } };
        static const Bank wideLess {
            { { "The track feels smaller and less open.", "Widen pads, hats and effects. Keep the bass in the middle." },
              { "Everything sits in the middle and fights for the same spot.", "Pan or widen the high parts, and leave kick and bass in the centre." } },
            { { "This mix is so narrow it has to walk in sideways.", "Widen the pads and hats. Leave the bass in the middle." },
              { "You paid for two speakers. Try using both.", "Pan or widen the high parts, and keep kick and bass in the centre." },
              { "Everybody is squeezed onto one chair.", "Give the pads, hats and effects some room on the sides." } } };
        static const Bank wideMore {
            { { "Very wide mixes can lose power and parts in mono.", "Press MONO and hear what disappears, then narrow that part." },
              { "The centre can feel empty on a club system.", "Narrow the widest layers a little and check in MONO." } },
            { { "Your mix is so wide it takes two parking spots.", "Press MONO, hear what disappears, and narrow that part." },
              { "The left side and the right side are in different time zones.", "Narrow the widest layers a little and check in MONO." },
              { "There is a hole in the middle big enough for another track.", "Bring the widest layers in a little and check in MONO." } } };
        static const Bank loudLess {
            { { "Without loudness match it will feel weaker next to the reference.", "Fix the other points first, then raise the limiter input a little." },
              { "It will sound smaller when the two are played one after the other.", "Leave this for last: a bit more limiter input once the balance is right." } },
            { { "The reference is shouting and you are using your library voice.", "Fix the other points first, then raise the limiter input a little." },
              { "Your track is waiting politely for its turn to be loud.", "It is your turn: a bit more limiter input, but only after the balance is right." } } };
        static const Bank loudMore {
            { { "Streaming services will turn it down, and the squashing stays.", "Try 1-2 dB less limiter input and compare again." },
              { "Extra loudness usually costs punch.", "Lower the limiter input a little and check if the kick feels better." } },
            { { "Congratulations, you won the loudness war. Nobody is left to dance.", "Try 1-2 dB less limiter input and compare again." },
              { "Your track is yelling at someone who stands right next to it.", "Lower the limiter input a little and let the kick do the talking." } } };

        switch (topic)
        {
            case Topic::lowEnd:   return more ? lowMore : lowLess;
            case Topic::lowMids:  return more ? lowMidMore : lowMidLess;
            case Topic::mids:     return more ? midMore : midLess;
            case Topic::topEnd:   return more ? topMore : topLess;
            case Topic::dynamics: return more ? dynMore : dynLess;
            case Topic::width:    return more ? wideMore : wideLess;
            case Topic::loudness:
            default:              return more ? loudMore : loudLess;
        }
    }

    /** Master against its own pre-master: the question is what the mastering chain did. */
    const Bank& premasterBank (Topic topic, bool more)
    {
        static const Bank toneLess {
            { { "Your mastering chain took this away.", "If that was not the plan, bypass the plugins one by one to find which one does it." },
              { "This got lost on the way through the chain.", "Check the EQ, the clipper and the limiter input." } },
            { { "Your mastering chain ate it and is not even sorry.", "Bypass the plugins one by one until you catch the thief." },
              { "It went into the chain and never came out.", "Check the EQ, the clipper and the limiter input. Bring a flashlight." } } };
        static const Bank toneMore {
            { { "Your mastering chain added this.", "If that was not the plan, bypass the plugins one by one to find which one does it." },
              { "The chain pushes this range forward.", "Check the EQ first, then the clipper." } },
            { { "Your mastering chain got excited here.", "Bypass the plugins one by one and calm the guilty one down." },
              { "The mix did not ask for this. The chain insisted.", "Check the EQ first, then the clipper." } } };
        static const Bank dynLess {
            { { "Some of this is normal in mastering, but this much can cost punch.", "Compare the kick in both, then try 1-2 dB less into the clipper or limiter." } },
            { { "The peaks went into the limiter and only their ghosts came out.", "Try 1-2 dB less into the clipper or limiter." },
              { "Your clipper gave the kick a very short haircut.", "Try 1-2 dB less into it and compare the kick again." } } };
        static const Bank dynMore {
            { { "The master has bigger peaks than the mix.", "Check the attack times and any EQ boost after the limiter." } },
            { { "You mastered it and it got spikier. Bold move.", "Check the attack times and any EQ boost after the limiter." } } };

        switch (topic)
        {
            case Topic::dynamics: return more ? dynMore : dynLess;
            default:              return more ? toneMore : toneLess;
        }
    }

    const Bank& phaseBank (bool low)
    {
        static const Bank lowBand {
            { { "Part of your low end disappears in mono, and many club systems play the low end in mono.", "Make everything under 100-120 Hz mono, then test again." },
              { "Left and right push against each other down there.", "Look for a stereo effect on the bass and make the lows mono." } },
            { { "In mono your low end leaves the party without saying goodbye.", "Make everything under 100-120 Hz mono and lock the door." },
              { "Your left bass and right bass are not on speaking terms.", "Look for a stereo effect on the bass and make the lows mono." } } };
        static const Bank highBand {
            { { "This range gets much quieter in mono.", "Listen to this band alone, press MONO, and narrow the layer that disappears." },
              { "Left and right cancel each other here.", "Check wideners and short stereo delays on the parts in this range." } },
            { { "Press MONO and watch this part do a magic trick.", "Listen to this band alone, find what vanishes, and narrow it." },
              { "Left and right are arguing here, and mono is where they stop talking.", "Check wideners and short stereo delays in this range." } } };
        return low ? lowBand : highBand;
    }

    const Bank& truePeakBank()
    {
        static const Bank bank {
            { { "It can distort when the file is turned into MP3 or AAC.", "Set the limiter's ceiling to -1 dBTP with true peak on." } },
            { { "The peaks climbed over the fence.", "Set the limiter's ceiling to -1 dBTP with true peak on, before the MP3 version bites back." },
              { "Your peaks read the zero line as a suggestion.", "Set the limiter's ceiling to -1 dBTP with true peak on." } } };
        return bank;
    }

    std::string number (double v, int decimals = 1)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.*f", decimals, std::abs (v));
        return buf;
    }

    std::string signedNumber (double v, int decimals)
    {
        return (v < 0.0 ? "-" : "+") + number (v, decimals);
    }
}

std::vector<Finding> makeFindings (const FeatureStats& yours, const FeatureStats& theirs,
                                   FindingsTarget target, bool roast, uint32_t seed, int maxFindings)
{
    std::vector<Finding> found;
    if (! yours.valid || ! theirs.valid)
        return found;

    const bool vsPre = target == FindingsTarget::premaster;
    const std::string other = vsPre ? "the pre-master" : "the reference";

    auto add = [&] (Topic topic, double severity, std::string title, const Bank& bank)
    {
        if (severity < 1.0)
            return;
        const auto& phrases = roast ? bank.roast : bank.normal;
        // Topics step through their phrases at different speeds, so texts mix well.
        const auto pick = (seed / (1u + (uint32_t) topic % 3u) + (uint32_t) topic) % (uint32_t) phrases.size();
        found.push_back ({ topic, severity, std::move (title), phrases[pick].why, phrases[pick].tip });
    };

    auto bankFor = [vsPre] (Topic t, bool more) -> const Bank& { return vsPre ? premasterBank (t, more) : referenceBank (t, more); };

    // Tone. Silent bands on either side say nothing.
    const auto tone = tonalDifference (yours, theirs);
    auto addTone = [&] (Topic topic, const char* name, std::vector<int> bands)
    {
        double diff = 0.0;
        for (int b : bands)
        {
            if (! yours.hasBand (b) && ! theirs.hasBand (b))
                return;
            diff += tone[(size_t) b] / (double) bands.size();
        }
        add (topic, std::abs (diff) / 1.5,
             std::string (name) + ": " + number (diff) + " dB " + (diff > 0 ? "over " : "under ") + other,
             bankFor (topic, diff > 0));
    };
    addTone (Topic::lowEnd,  "Low end",  { sub, bass });
    addTone (Topic::lowMids, "Low-mids", { lowMid });
    addTone (Topic::mids,    "Mids",     { mid });
    addTone (Topic::topEnd,  "Top end",  { highMid, air });

    // Dynamics. Mastering is expected to reduce them, so before/after needs a bigger change.
    const double plr = yours.plrDb - theirs.plrDb;
    add (Topic::dynamics, std::abs (plr) / (vsPre ? 4.0 : 1.5),
         std::string (plr > 0 ? "More" : "Less") + " dynamic than " + other + " (" + number (plr) + " dB)",
         bankFor (Topic::dynamics, plr > 0));

    // Phase: the worst band that is out of phase, unless the other side does the same.
    int worst = -1;
    for (int b = 0; b < numBands; ++b)
    {
        const bool low = b <= bass;
        const double limit = low ? 0.3 : 0.0;
        const double c = yours.bandCorrelation[(size_t) b];
        const bool sameThere = theirs.hasBand (b) && theirs.bandCorrelation[(size_t) b] < c + 0.2;
        if (yours.hasBand (b) && c < limit && ! sameThere
            && (worst < 0 || c < yours.bandCorrelation[(size_t) worst]))
            worst = b;
    }
    if (worst >= 0)
    {
        const double c = yours.bandCorrelation[(size_t) worst];
        add (Topic::phase, 1.5 + 2.0 * ((worst <= bass ? 0.3 : 0.0) - c),
             std::string (bandName (worst)) + (c < 0.0 ? " is out of phase" : " is too wide")
                 + " (correlation " + signedNumber (c, 2) + ")",
             phaseBank (worst <= bass));
    }

    const double width = yours.widthPercent - theirs.widthPercent;
    add (Topic::width, std::min (3.0, std::abs (width) / 6.0),   // capped: a phase problem behind it comes first
         std::string (width > 0 ? "Wider" : "Narrower") + " than " + other + " (" + number (yours.widthPercent, 0) + "% vs "
             + number (theirs.widthPercent, 0) + "%)",
         bankFor (Topic::width, width > 0));

    // A master is always louder than its pre-master, so that is not a finding.
    if (! vsPre)
    {
        const double lu = yours.integratedLufs - theirs.integratedLufs;
        add (Topic::loudness, std::abs (lu) / 2.0,
             std::string (lu > 0 ? "Louder" : "Quieter") + " than " + other + " (" + number (lu) + " LU)",
             referenceBank (Topic::loudness, lu > 0));
    }

    if (yours.peakDb > 0.0 && yours.peakDb > theirs.peakDb + 0.3)
        add (Topic::truePeak, 1.2 + yours.peakDb, "True peak goes over zero (" + signedNumber (yours.peakDb, 1) + " dBTP)", truePeakBank());

    std::stable_sort (found.begin(), found.end(), [] (const Finding& a, const Finding& b) { return a.severity > b.severity; });
    if ((int) found.size() > maxFindings)
        found.resize ((size_t) std::max (0, maxFindings));

    return found;
}

} // namespace mm
