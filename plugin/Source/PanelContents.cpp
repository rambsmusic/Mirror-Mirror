#include "PanelContents.h"

namespace
{
    constexpr int slowTicks = 4; // numbers refresh about 8 times per second, so they stay readable

    juce::Colour diffColour (double diff, double threshold)
    {
        return std::abs (diff) <= threshold ? mmcolours::good : mmcolours::warn;
    }

    juce::String fixedText (double v, int decimals)
    {
        // juce::String (v, 0) prints every digit, so whole numbers go through int.
        return decimals > 0 ? juce::String (v, decimals) : juce::String (juce::roundToInt (v));
    }

    juce::String signedText (double v, int decimals = 1)
    {
        const auto t = fixedText (v, decimals);
        const bool zero = ! t.containsAnyOf ("123456789");
        return zero ? fixedText (0.0, decimals) : (v > 0.0 ? "+" : "") + t;
    }

    juce::String levelText (double v)
    {
        return v <= -70.0 ? juce::String ("--") : juce::String (v, 1);
    }

    /** A band's name with its range in Hz in small print below. */
    void drawBandName (juce::Graphics& g, int band, juce::Rectangle<int> area, juce::Justification just, bool withRange = true)
    {
        if (withRange)
        {
            auto range = area.removeFromBottom (area.getHeight() * 9 / 20);
            g.setColour (mmcolours::muted);
            g.setFont (uiFont (11.0f));
            g.drawFittedText (mm::bandRangeText (band), range,
                              just.getOnlyHorizontalFlags() | juce::Justification::top, 1, 0.75f);
            just = just.getOnlyHorizontalFlags() | juce::Justification::bottom;
        }
        g.setColour (mmcolours::text.withAlpha (0.9f));
        g.setFont (uiFont (14.0f));
        g.drawFittedText (mm::bandName (band), area, just, 1, 0.8f);
    }

    //==============================================================================
    /** One bar per band: up = more than the other one, down = less. */
    class TonalContent : public PanelContent
    {
    public:
        using PanelContent::PanelContent;

        void tick() override
        {
            const auto& yours = processor.getStats (Subject::track);
            const auto& theirs = processor.getStats (subject);
            const bool nowValid = yours.valid && theirs.valid;

            if (nowValid)
            {
                const auto diff = mm::tonalDifference (yours, theirs);
                for (size_t b = 0; b < diff.size(); ++b)
                {
                    bars[b] += 0.25f * ((float) diff[b] - bars[b]);
                    if (count % slowTicks == 0)
                        numbers[b] = diff[b];
                    usable[b] = yours.hasBand ((int) b) || theirs.hasBand ((int) b);
                }
            }
            valid = nowValid;
            ++count;
            if (count % 2 == 0)
                repaint();
        }

        void paint (juce::Graphics& g) override
        {
            if (! valid)
            {
                drawMessage (g, getLocalBounds(), missingText (true));
                return;
            }

            auto area = getLocalBounds();
            auto labels = area.removeFromBottom (34);
            area.removeFromBottom (4);
            const float mid = (float) area.getCentreY();
            const float room = juce::jmax (4.0f, (float) area.getHeight() * 0.5f - 20.0f);
            constexpr float fullScaleDb = 6.0f;
            const float colW = (float) area.getWidth() / (float) mm::numBands;

            // The zone that counts as "close".
            const float close = room * 2.0f / fullScaleDb;
            g.setColour (mmcolours::good.withAlpha (0.05f));
            g.fillRect (0.0f, mid - close, (float) getWidth(), 2.0f * close);

            g.setColour (mmcolours::muted.withAlpha (0.6f));
            g.fillRect (0.0f, mid - 0.5f, (float) getWidth(), 1.0f);

            for (int b = 0; b < mm::numBands; ++b)
            {
                const auto i = (size_t) b;
                const float x = colW * (float) b;
                drawBandName (g, b, labels.withX ((int) x).withWidth ((int) colW).reduced (1, 0), juce::Justification::horizontallyCentred);
                if (! usable[i])
                    continue;

                const auto colour = diffColour (numbers[i], 2.0);
                const float h = juce::jlimit (-room, room, bars[i] * room / fullScaleDb);
                const float w = juce::jmin (44.0f, colW * 0.55f);
                const juce::Rectangle<float> bar (x + (colW - w) * 0.5f, h > 0 ? mid - h : mid, w, juce::jmax (2.0f, std::abs (h)));
                g.setColour (colour);
                g.fillRoundedRectangle (bar, 3.0f);

                g.setFont (uiFont (15.0f, true));
                const auto text = juce::Rectangle<float> (x, h > 0 ? bar.getY() - 19.0f : bar.getBottom() + 1.0f, colW, 18.0f);
                g.drawText (signedText (numbers[i]), text, juce::Justification::centred);
            }
        }

    private:
        std::array<float, mm::numBands> bars {};
        std::array<double, mm::numBands> numbers {};
        std::array<bool, mm::numBands> usable {};
        bool valid = false;
        int count = 0;
    };

    //==============================================================================
    /** Loudness, true peak, dynamics and width: you, them, difference. */
    class LevelsContent : public PanelContent
    {
    public:
        using PanelContent::PanelContent;

        void tick() override
        {
            if (++count % slowTicks == 0)
                repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto yours = processor.getStats (Subject::track);
            const auto theirs = processor.getStats (subject);
            auto area = getLocalBounds();

            // Your live meters below the table, when there is room for them.
            if (area.getHeight() >= 205)
                drawLive (g, area.removeFromBottom (52));

            const int w = area.getWidth();
            const int colW = juce::jmin (90, w * 21 / 100);
            auto cell = [&] (juce::Rectangle<int> row, int fromRight)
            {
                return row.withX (row.getRight() - colW * (fromRight + 1)).withWidth (colW);
            };

            auto header = area.removeFromTop (20);
            g.setColour (mmcolours::muted);
            g.setFont (uiFont (12.5f));
            g.drawText ("You", cell (header, 2), juce::Justification::centredRight);
            g.drawText (subject == Subject::premaster ? "Pre" : "Ref", cell (header, 1), juce::Justification::centredRight);
            g.drawText ("Diff", cell (header, 0), juce::Justification::centredRight);

            struct Row { const char* name; const char* unit; double you, them, limit; int decimals; };
            const Row rows[] = {
                { "Loudness",  "LUFS", yours.integratedLufs, theirs.integratedLufs, 2.0, 1 },
                { "True peak", "dBTP", yours.peakDb,         theirs.peakDb,         1.0, 1 },
                { "Dynamics",  "dB",   yours.plrDb,          theirs.plrDb,          2.0, 1 },
                { "Width",     "%",    yours.widthPercent,   theirs.widthPercent,   8.0, 0 } };

            const int rowH = juce::jlimit (22, 44, area.getHeight() / 4);
            for (const auto& r : rows)
            {
                auto row = area.removeFromTop (rowH);
                g.setColour (mmcolours::panelEdge);
                g.fillRect (row.removeFromTop (1));

                auto name = row.withTrimmedRight (colW * 3);
                g.setColour (mmcolours::text);
                g.setFont (uiFont (15.5f));
                g.drawFittedText (r.name, name.removeFromLeft (juce::jmin (76, name.getWidth())), juce::Justification::centredLeft, 1, 0.8f);
                if (name.getWidth() > 34)
                {
                    g.setColour (mmcolours::muted);
                    g.setFont (uiFont (11.0f));
                    g.drawText (r.unit, name, juce::Justification::centredLeft);
                }

                g.setFont (uiFont (15.5f));
                g.setColour (mmcolours::text);
                g.drawText (yours.valid ? fixedText (r.you, r.decimals) : "--", cell (row, 2), juce::Justification::centredRight);
                g.drawText (theirs.valid ? fixedText (r.them, r.decimals) : "--", cell (row, 1), juce::Justification::centredRight);

                if (yours.valid && theirs.valid)
                {
                    const double d = r.you - r.them;
                    g.setColour (diffColour (d, r.limit));
                    g.setFont (uiFont (15.5f, true));
                    g.drawText (signedText (d, r.decimals), cell (row, 0), juce::Justification::centredRight);
                }
            }
        }

    private:
        void drawLive (juce::Graphics& g, juce::Rectangle<int> area)
        {
            const auto now = processor.getMeters();
            g.setColour (mmcolours::panelEdge);
            g.fillRect (area.removeFromTop (1));
            area.removeFromTop (6);

            const std::pair<const char*, juce::String> tiles[] = {
                { "Momentary",  levelText (now.momentaryLufs) },
                { "Short-term", levelText (now.shortTermLufs) },
                { "Integrated", levelText (now.integratedLufs) },
                { "Max peak",   now.truePeakMaxDb <= -100.0f ? juce::String ("--") : juce::String (now.truePeakMaxDb, 1) } };

            const int tileW = area.getWidth() / 4;
            for (const auto& t : tiles)
            {
                auto tile = area.removeFromLeft (tileW);
                g.setColour (mmcolours::muted);
                g.setFont (uiFont (11.5f));
                g.drawFittedText (t.first, tile.removeFromTop (16), juce::Justification::centredLeft, 1, 0.8f);
                g.setColour (mmcolours::accentSoft);
                g.setFont (uiFont (17.0f, true));
                g.drawText (t.second, tile, juce::Justification::centredLeft);
            }
        }

        int count = 0;
    };

    //==============================================================================
    /** Phase correlation of one source, overall and per band. */
    class CorrelationContent : public PanelContent
    {
    public:
        using PanelContent::PanelContent;

        void tick() override
        {
            const auto& stats = processor.getRecentStats (subject);
            valid = stats.valid;
            if (valid)
                for (int r = 0; r <= mm::numBands; ++r)
                {
                    const auto i = (size_t) r;
                    const double v = r == 0 ? stats.correlation : stats.bandCorrelation[i - 1];
                    usable[i] = r == 0 || stats.hasBand (r - 1);
                    bars[i] += 0.3f * ((float) v - bars[i]);
                    if (count % slowTicks == 0)
                        numbers[i] = v;
                }
            if (++count % 2 == 0)
                repaint();
        }

        void paint (juce::Graphics& g) override
        {
            if (! valid)
            {
                drawMessage (g, getLocalBounds(), missingText (false));
                return;
            }

            auto area = getLocalBounds();
            const int rowH = juce::jmin (42, (area.getHeight() - 16) / (mm::numBands + 1));
            // The range in Hz goes below the name, or next to it when the rows are low.
            const bool below = rowH >= 32, beside = ! below && area.getWidth() >= 400;
            const int nameW = beside ? 146 : juce::jmin (92, area.getWidth() / 3), numberW = 50;
            {
                auto scale = area.removeFromTop (16).withTrimmedLeft (nameW).withTrimmedRight (numberW + 8);
                g.setColour (mmcolours::muted);
                g.setFont (uiFont (11.5f));
                g.drawText ("-1 cancels", scale, juce::Justification::centredLeft);
                g.drawText ("0", scale, juce::Justification::centred);
                g.drawText ("+1 mono", scale, juce::Justification::centredRight);
            }

            for (int r = 0; r <= mm::numBands; ++r)
            {
                const auto i = (size_t) r;
                auto row = area.removeFromTop (rowH);
                auto name = row.removeFromLeft (nameW);
                auto number = row.removeFromRight (numberW);
                row.removeFromRight (8);

                if (r == 0)
                {
                    g.setColour (mmcolours::text);
                    g.setFont (uiFont (14.5f, true));
                    g.drawText ("All", name, juce::Justification::centredLeft);
                }
                else
                {
                    if (beside)
                    {
                        g.setColour (mmcolours::muted);
                        g.setFont (uiFont (11.0f));
                        g.drawText (mm::bandRangeText (r - 1), name.withTrimmedLeft (66), juce::Justification::centredLeft);
                        name.setWidth (64);
                    }
                    drawBandName (g, r - 1, name, juce::Justification::centredLeft, below || (! beside && rowH >= 24));
                }

                const auto track = row.toFloat().withSizeKeepingCentre ((float) row.getWidth(), 10.0f);
                g.setColour (mmcolours::track);
                g.fillRoundedRectangle (track, 5.0f);

                if (usable[i])
                {
                    const float zero = track.getCentreX();
                    const float x = zero + bars[i] * track.getWidth() * 0.5f;
                    const auto colour = numbers[i] < 0.0 ? mmcolours::warn : mmcolours::good;
                    g.setColour (colour);
                    g.fillRoundedRectangle (track.withX (juce::jmin (zero, x)).withWidth (juce::jmax (2.0f, std::abs (x - zero))), 3.0f);
                    g.setFont (uiFont (14.5f, true));
                    g.drawText (signedText (numbers[i], 2), number, juce::Justification::centredRight);
                }
                else
                {
                    g.setColour (mmcolours::muted);
                    g.setFont (uiFont (14.5f));
                    g.drawText ("--", number, juce::Justification::centredRight);
                }

                g.setColour (mmcolours::muted.withAlpha (0.7f));
                g.fillRect (track.getCentreX() - 0.5f, track.getY() - 3.0f, 1.0f, track.getHeight() + 6.0f);
            }
        }

    private:
        std::array<float, mm::numBands + 1> bars {};
        std::array<double, mm::numBands + 1> numbers {};
        std::array<bool, mm::numBands + 1> usable {};
        bool valid = false;
        int count = 0;
    };

    //==============================================================================
    /** Where the sound sits between left and right. Outside the L and R lines = out of phase. */
    class PanoramaContent : public PanelContent
    {
    public:
        using PanelContent::PanelContent;

        void tick() override
        {
            std::array<float, scopeSize> l, r;
            const bool fresh = processor.readScope (subject, l.data(), r.data(), scopeSize, stamp);

            float framePeak = 0.0f;
            if (fresh)
                for (int i = 0; i < scopeSize; ++i)
                    framePeak = juce::jmax (framePeak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]));

            if (framePeak < 0.0003f)
            {
                // Silence or stopped: let the picture fade away.
                if (filled > 0)
                {
                    filled = juce::jmax (0, filled - pointsPerFrame);
                    repaint();
                }
                return;
            }

            peak = juce::jmax (framePeak, peak * 0.985f);
            for (int p = 0; p < pointsPerFrame; ++p)
            {
                const auto s = (size_t) (p * scopeSize / pointsPerFrame);
                // Straight up = centre, 45 degrees = hard left / right, flat = out of phase.
                float x = (r[s] - l[s]) * 0.7071f / peak, y = (l[s] + r[s]) * 0.7071f / peak;
                if (y < 0.0f) { x = -x; y = -y; }
                const float length = std::sqrt (x * x + y * y);
                const float shaped = juce::jmin (1.0f, std::sqrt (length / 1.4143f)); // opens up the quiet part
                if (length > 0.0f) { x *= shaped / length; y *= shaped / length; }
                points[(size_t) next] = { x, y };
                next = (next + 1) % maxPoints;
            }
            filled = juce::jmin (maxPoints, filled + pointsPerFrame);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto missing = missingText (false);
            if (missing.isNotEmpty() && filled == 0)
            {
                drawMessage (g, getLocalBounds(), missing);
                return;
            }

            auto area = getLocalBounds().toFloat();
            const auto labels = area.removeFromBottom (18.0f);
            area.removeFromTop (12.0f);
            const float radius = juce::jmax (10.0f, juce::jmin (area.getHeight(), area.getWidth() * 0.5f - 14.0f));
            const juce::Point<float> centre (area.getCentreX(), area.getBottom());

            juce::Path dome;
            dome.addPieSegment (centre.x - radius, centre.y - radius, 2.0f * radius, 2.0f * radius,
                                -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, 0.0f);
            g.setColour (mmcolours::track.withAlpha (0.6f));
            g.fillPath (dome);
            g.setColour (mmcolours::outline);
            g.strokePath (dome, juce::PathStrokeType (1.0f));

            const float d = radius * 0.7071f;
            g.drawLine (centre.x, centre.y, centre.x, centre.y - radius);
            g.drawLine (centre.x, centre.y, centre.x - d, centre.y - d);
            g.drawLine (centre.x, centre.y, centre.x + d, centre.y - d);

            for (int i = 0; i < filled; ++i)
            {
                const int index = (next - 1 - i + 2 * maxPoints) % maxPoints;
                const auto& p = points[(size_t) index];
                const float age = (float) i / (float) maxPoints;
                const bool outside = std::abs (p.x) > p.y;
                g.setColour ((outside ? mmcolours::warn : mmcolours::accentSoft).withAlpha (0.75f * (1.0f - age)));
                g.fillRect (centre.x + p.x * radius - 1.0f, centre.y - p.y * radius - 1.0f, 2.2f, 2.2f);
            }

            g.setColour (mmcolours::text.withAlpha (0.85f));
            g.setFont (uiFont (13.5f, true));
            g.drawText ("L", juce::Rectangle<float> (20, 16).withCentre ({ centre.x - d - 9.0f, centre.y - d - 7.0f }), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (20, 16).withCentre ({ centre.x + d + 9.0f, centre.y - d - 7.0f }), juce::Justification::centred);
            g.setColour (mmcolours::muted);
            g.setFont (uiFont (11.5f));
            const auto row = juce::Rectangle<float> (centre.x - radius, labels.getY() + 2.0f, 2.0f * radius, 15.0f);
            g.drawText ("out of phase", row, juce::Justification::centredLeft);
            g.drawText ("center", row, juce::Justification::centred);
            g.drawText ("out of phase", row, juce::Justification::centredRight);
        }

    private:
        void subjectChanged() override { filled = 0; stamp = 0; peak = 0.0f; }

        static constexpr int scopeSize = 1536, pointsPerFrame = 128, maxPoints = 1280;
        std::array<juce::Point<float>, maxPoints> points;
        int next = 0, filled = 0;
        float peak = 0.0f;
        int64_t stamp = 0;
    };

    //==============================================================================
    /** The TEST button, the ROAST MODE switch and the list of notes. */
    class NotesContent : public PanelContent
    {
    public:
        NotesContent (MirrorMirrorProcessor& p, Subject s) : PanelContent (p, s)
        {
            for (juce::Button* b : { (juce::Button*) &testButton, (juce::Button*) &copyButton, (juce::Button*) &clearButton })
            {
                b->setWantsKeyboardFocus (false);
                b->setMouseClickGrabsKeyboardFocus (false);
                addAndMakeVisible (b);
            }
            testButton.setClickingTogglesState (false);
            testButton.onClick = [this]
            {
                if (processor.getTestStatus().state == MirrorMirrorProcessor::TestState::listening)
                    processor.stopTest();
                else
                    processor.startTest();
                refresh();
            };
            copyButton.setTooltip ("Copy the notes as text");
            copyButton.onClick = [this] { copyNotes(); };
            clearButton.setTooltip ("Remove the notes and go back to the live hints");
            clearButton.onClick = [this] { processor.clearTest(); refresh(); };

            roastSwitch.setTooltip ("Same numbers, same advice, less mercy");
            roastSwitch.onClick = [this] { processor.setRoastMode (roastSwitch.getToggleState()); refresh(); };
            addAndMakeVisible (roastSwitch);

            viewport.setViewedComponent (&body, false);
            viewport.setScrollBarsShown (true, false);
            viewport.setScrollBarThickness (8);
            addAndMakeVisible (viewport);
            refresh();
        }

        void tick() override
        {
            if (++count % slowTicks == 0)
                refresh();
        }

        void resized() override
        {
            auto area = getLocalBounds();
            auto top = area.removeFromTop (36);
            area.removeFromTop (8);
            testButton.setBounds (top.removeFromLeft (110));
            top.removeFromLeft (12);
            const bool small = getWidth() < 430;
            roastSwitch.setBounds (top.removeFromLeft (small ? 142 : 150));
            clearButton.setBounds (top.removeFromRight (small ? 0 : 62).reduced (0, 3));
            top.removeFromRight (6);
            copyButton.setBounds (top.removeFromRight (juce::jmin (70, juce::jmax (0, top.getWidth()))).reduced (0, 3));
            viewport.setBounds (area);
            layoutBody();
        }

    private:
        struct Item { juce::String title, text, tip; bool numbered = true; };

        class Body : public juce::Component
        {
        public:
            std::vector<Item> items;
            double progress = -1.0; // 0..1 while a test runs

            int layout (int width)
            {
                layouts.clear();
                int y = progress >= 0.0 ? 22 : 0;
                for (const auto& item : items)
                {
                    juce::AttributedString s;
                    s.setLineSpacing (3.0f);
                    if (item.title.isNotEmpty())
                        s.append (item.title + (item.text.isNotEmpty() ? "\n" : ""), uiFont (15.5f, true), mmcolours::text);
                    if (item.text.isNotEmpty())
                        s.append (item.text, uiFont (14.5f), mmcolours::text.withAlpha (0.78f));
                    if (item.tip.isNotEmpty())
                        s.append (" " + item.tip, uiFont (14.5f, true), mmcolours::good);

                    juce::TextLayout t;
                    t.createLayout (s, (float) juce::jmax (40, width - indent - 8));
                    layouts.push_back ({ std::move (t), y });
                    y += (int) std::ceil (layouts.back().text.getHeight()) + 20;
                }
                return y;
            }

            void paint (juce::Graphics& g) override
            {
                if (progress >= 0.0)
                {
                    const auto bar = juce::Rectangle<float> (0.0f, 2.0f, (float) getWidth() - 8.0f, 8.0f);
                    g.setColour (mmcolours::track);
                    g.fillRoundedRectangle (bar, 4.0f);
                    g.setColour (mmcolours::accent);
                    g.fillRoundedRectangle (bar.withWidth (juce::jmax (8.0f, bar.getWidth() * (float) progress)), 4.0f);
                }

                for (size_t i = 0; i < layouts.size(); ++i)
                {
                    const auto& l = layouts[i];
                    if (i > 0)
                    {
                        g.setColour (mmcolours::panelEdge);
                        g.fillRect (0, l.y - 5, getWidth() - 8, 1);
                    }
                    const float top = (float) l.y + 5.0f;
                    if (items[i].numbered)
                    {
                        const juce::Rectangle<float> dot (0.0f, top - 2.0f, 24.0f, 24.0f);
                        g.setColour (mmcolours::accentDeep.withAlpha (0.4f));
                        g.fillEllipse (dot);
                        g.setColour (mmcolours::accentSoft);
                        g.setFont (uiFont (13.5f, true));
                        g.drawText (juce::String ((int) i + 1), dot, juce::Justification::centred);
                    }
                    l.text.draw (g, { items[i].numbered ? (float) indent : 0.0f, top, l.text.getWidth(), l.text.getHeight() });
                }
            }

        private:
            static constexpr int indent = 36;
            struct Laid { juce::TextLayout text; int y; };
            std::vector<Laid> layouts;
        };

        void subjectChanged() override { shownKey.clear(); refresh(); }

        void refresh()
        {
            using State = MirrorMirrorProcessor::TestState;
            const auto status = processor.getTestStatus();
            const bool roast = processor.isRoastMode();
            const bool listening = status.state == State::listening;

            roastSwitch.setToggleState (roast, juce::dontSendNotification);
            testButton.setButtonText (listening ? "STOP" : (roast ? "ROAST ME" : "TEST"));
            testButton.setColour (juce::TextButton::buttonColourId, roast ? mmcolours::warn : mmcolours::accent);
            copyButton.setVisible (status.state == State::done);
            clearButton.setVisible (status.state == State::done);

            std::vector<Item> items;
            const juce::String other = subject == Subject::premaster ? "the pre-master" : "the reference";

            if (listening)
            {
                const auto seconds = juce::String ((int) status.seconds) + " of " + juce::String (juce::roundToInt (status.targetSeconds)) + " s";
                if (status.hearing)
                    items.push_back ({ "Listening: " + seconds,
                                       roast ? "Keep playing. I am taking notes, and they are not kind." : "Keep playing the part you want to compare, ideally the drop.", {}, false });
                else
                    items.push_back ({ "Press play in your DAW", "The test listens while your track plays (" + seconds + ").", {}, false });
            }
            else if (status.state == State::done)
            {
                if (! processor.testHas (subject))
                {
                    items.push_back ({ "Nothing to compare with",
                                       subject == Subject::premaster ? "The pre-master was not connected during the test. See Setup, then test again."
                                                                     : "Load a reference, then test again.", {}, false });
                }
                else
                {
                    for (const auto& f : processor.getFindings (subject, roast))
                        items.push_back ({ f.title, f.why, f.tip });

                    if (items.empty())
                        items.push_back ({ "Very close to " + other,
                                           roast ? "I came here to roast you and you gave me nothing. Rude. Nice work."
                                                 : "No big differences in tone, dynamics, stereo or phase. Nice work.", {}, false });
                }
            }
            else
            {
                for (const auto& h : processor.getHints (subject))
                    items.push_back ({ {}, juce::String (h.text), {} });

                items.push_back ({ items.empty() ? "Compare your track with " + other : juce::String(),
                                   "Play your track and press " + juce::String (roast ? "ROAST ME" : "TEST")
                                       + " for up to 5 notes: what is different and what to try. It listens for up to 30 seconds. "
                                         "Best on the drop, with a loop on the drop of the reference.", {}, false });
            }

            // Lay out again only when something changed.
            juce::String key;
            for (const auto& i : items)
                key << i.title << i.text << i.tip << (i.numbered ? "1" : "0") << "|";
            const double progress = listening ? status.seconds / status.targetSeconds : -1.0;

            if (key != shownKey || std::abs (progress - body.progress) > 1.0e-6)
            {
                shownKey = key;
                body.items = std::move (items);
                body.progress = progress;
                layoutBody();
            }
        }

        void layoutBody()
        {
            const int w = juce::jmax (60, viewport.getWidth());
            body.setSize (w, juce::jmax (viewport.getHeight(), body.layout (w)));
            body.repaint();
        }

        void copyNotes()
        {
            juce::String text;
            int n = 0;
            for (const auto& i : body.items)
                text << (i.numbered ? juce::String (++n) + ". " : juce::String()) << i.title << "\n"
                     << i.text << (i.tip.isNotEmpty() ? " " + i.tip : juce::String()) << "\n\n";
            text << (processor.isRoastMode() ? "Roasted by Mirror Mirror (RBS Mastering)" : "Mirror Mirror by RBS Mastering");
            juce::SystemClipboard::copyTextToClipboard (text);
        }

        class FilledButton : public juce::TextButton
        {
        public:
            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                auto fill = findColour (juce::TextButton::buttonColourId);
                g.setColour (over || down ? fill.brighter (0.15f) : fill);
                g.fillRoundedRectangle (getLocalBounds().toFloat(), 9.0f);
                g.setColour (fill == mmcolours::warn ? juce::Colour (0xff1a1000) : juce::Colours::white);
                g.setFont (uiFont (15.0f, true));
                g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
            }
        };

        FilledButton testButton;
        SwitchButton roastSwitch { "ROAST MODE" };
        juce::TextButton copyButton { "Copy" }, clearButton { "Clear" };
        juce::Viewport viewport;
        Body body;
        juce::String shownKey;
        int count = 0;
    };
}

//==============================================================================
juce::String getPanelName (PanelKind k)
{
    switch (k)
    {
        case PanelKind::tonal:       return "Tonal balance";
        case PanelKind::levels:      return "Levels";
        case PanelKind::correlation: return "Correlation";
        case PanelKind::panorama:    return "Panorama";
        case PanelKind::notes:       return "Notes";
        case PanelKind::numKinds:
        default:                     return {};
    }
}

bool isComparison (PanelKind k)
{
    return k == PanelKind::tonal || k == PanelKind::levels || k == PanelKind::notes;
}

std::unique_ptr<PanelContent> PanelContent::create (PanelKind kind, MirrorMirrorProcessor& p, Subject s)
{
    switch (kind)
    {
        case PanelKind::levels:      return std::make_unique<LevelsContent> (p, s);
        case PanelKind::correlation: return std::make_unique<CorrelationContent> (p, s);
        case PanelKind::panorama:    return std::make_unique<PanoramaContent> (p, s);
        case PanelKind::notes:       return std::make_unique<NotesContent> (p, s);
        case PanelKind::tonal:
        case PanelKind::numKinds:
        default:                     return std::make_unique<TonalContent> (p, s);
    }
}

juce::String PanelContent::missingText (bool comparing) const
{
    if (subject == Subject::reference && ! processor.getStats (Subject::reference).valid)
        return processor.getNumReferences() > 0 ? "Loading the reference..." : "Drop a reference track here (WAV, AIFF or MP3)";
    if (subject == Subject::premaster && ! processor.getStatus().premasterLinked)
        return "The pre-master is not connected. Put a second Mirror Mirror first on the master bus and choose Setup > Start of chain in it.";
    if ((comparing || subject == Subject::track) && ! processor.getStats (Subject::track).valid)
        return "Play your track";
    if (subject == Subject::premaster && ! processor.getStats (Subject::premaster).valid)
        return "Play your track";
    return {};
}

void PanelContent::drawMessage (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text)
{
    g.setColour (mmcolours::muted);
    g.setFont (uiFont (14.0f));
    g.drawFittedText (text, area.reduced (12), juce::Justification::centred, 4, 1.0f);
}
