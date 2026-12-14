#include "PluginEditor.h"

namespace
{
    constexpr int frameRateHz = 30;
    constexpr float lufsBarMin = -36.0f, lufsBarMax = 0.0f;
    constexpr float peakBarMin = -24.0f, peakBarMax = 3.0f;
    constexpr float truePeakWarnDb = -1.0f; // common streaming ceiling

    bool isSilent (float lufs) { return lufs <= -70.0f; }

    juce::String formatLufs (float lufs)
    {
        return isSilent (lufs) ? juce::String ("--") : juce::String (lufs, 1);
    }

    juce::String formatPeak (float db)
    {
        if (db <= -100.0f)
            return "--";
        return (db > 0.0f ? "+" : "") + juce::String (db, 1);
    }

    float proportion (float value, float lo, float hi)
    {
        return juce::jlimit (0.0f, 1.0f, (value - lo) / (hi - lo));
    }
}

MirrorMirrorEditor::MirrorMirrorEditor (MirrorMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    resetButton.setTooltip ("Restart integrated loudness and the true-peak hold");
    resetButton.onClick = [this] { processor.requestReset(); };
    addAndMakeVisible (resetButton);

    shown = latest = processor.takeReadings();

    setSize (640, 440);
    startTimerHz (frameRateHz);
}

MirrorMirrorEditor::~MirrorMirrorEditor()
{
    setLookAndFeel (nullptr);
}

void MirrorMirrorEditor::timerCallback()
{
    latest = processor.takeReadings();

    // Bar falls at 20 dB per second but jumps up instantly.
    peakBarDb = juce::jmax (latest.truePeakRecentDb, peakBarDb - 20.0f / (float) frameRateHz);

    // Numbers change 10 times per second so they stay readable.
    if (++tick % 3 == 0)
        shown = latest;

    repaint();
}

void MirrorMirrorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (44); // header

    loudnessArea = area.removeFromTop (196);
    area.removeFromTop (12);
    truePeakArea = area.removeFromTop (100);
    area.removeFromTop (12);
    footerArea = area;

    resetButton.setBounds (footerArea.removeFromRight (96).withSizeKeepingCentre (96, 30));
}

void MirrorMirrorEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (mmcolours::background.brighter (0.04f), 0.0f, 0.0f,
                                             mmcolours::background, 0.0f, (float) getHeight(), false));
    g.fillAll();

    drawHeader (g, getLocalBounds().reduced (20).removeFromTop (36));
    drawLoudnessPanel (g, loudnessArea);
    drawTruePeakPanel (g, truePeakArea);

    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Audio passes through untouched.  Reset restarts Integrated and the peak hold.",
                footerArea.withTrimmedRight (110), juce::Justification::centredLeft);
}

void MirrorMirrorEditor::drawHeader (juce::Graphics& g, juce::Rectangle<int> area)
{
    // Small mirrored mark: two facing arcs.
    auto mark = area.removeFromLeft (28).toFloat().withSizeKeepingCentre (22.0f, 22.0f);
    g.setColour (mmcolours::accent);
    g.drawEllipse (mark.withTrimmedRight (8.0f), 1.6f);
    g.setColour (mmcolours::accentSoft.withAlpha (0.55f));
    g.drawEllipse (mark.withTrimmedLeft (8.0f), 1.6f);

    area.removeFromLeft (8);
    g.setColour (mmcolours::text);
    g.setFont (juce::FontOptions (18.0f).withStyle ("Bold").withKerningFactor (0.18f));
    g.drawText ("MIRROR MIRROR", area, juce::Justification::centredLeft);

    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (12.0f).withKerningFactor (0.05f));
    g.drawText ("by RBS Mastering", area, juce::Justification::centredRight);
}

void MirrorMirrorEditor::drawTile (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                                   const juce::String& value, const juce::String& unit, juce::Colour valueColour)
{
    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold").withKerningFactor (0.12f));
    g.drawText (label.toUpperCase(), area.removeFromTop (16), juce::Justification::centredLeft);

    auto unitArea = area.removeFromBottom (16);
    g.setColour (valueColour);
    g.setFont (juce::FontOptions (40.0f).withStyle ("Bold"));
    g.drawText (value, area, juce::Justification::centredLeft);

    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (unit, unitArea, juce::Justification::centredLeft);
}

void MirrorMirrorEditor::drawLoudnessPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (mmcolours::panel);
    g.fillRoundedRectangle (area.toFloat(), 10.0f);
    g.setColour (mmcolours::panelEdge);
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 10.0f, 1.0f);

    auto inner = area.reduced (18, 14);

    // Three readouts.
    auto tiles = inner.removeFromTop (92);
    const int tileWidth = tiles.getWidth() / 3;
    drawTile (g, tiles.removeFromLeft (tileWidth), "Momentary", formatLufs (shown.momentaryLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles.removeFromLeft (tileWidth), "Short-term", formatLufs (shown.shortTermLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles, "Integrated", formatLufs (shown.integratedLufs), "LUFS", mmcolours::accentSoft);

    inner.removeFromTop (18);

    // Horizontal loudness bar: short-term fill, momentary line, integrated marker.
    auto bar = inner.removeFromTop (14).toFloat();
    g.setColour (mmcolours::track);
    g.fillRoundedRectangle (bar, 4.0f);

    if (! isSilent (latest.shortTermLufs))
    {
        auto fill = bar.withWidth (bar.getWidth() * proportion (latest.shortTermLufs, lufsBarMin, lufsBarMax));
        g.setGradientFill (juce::ColourGradient (mmcolours::accent.withAlpha (0.55f), bar.getX(), 0.0f,
                                                 mmcolours::accentSoft, bar.getRight(), 0.0f, false));
        g.fillRoundedRectangle (fill, 4.0f);
    }

    if (! isSilent (latest.momentaryLufs))
    {
        const float x = bar.getX() + bar.getWidth() * proportion (latest.momentaryLufs, lufsBarMin, lufsBarMax);
        g.setColour (mmcolours::text.withAlpha (0.9f));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f));
    }

    if (! isSilent (latest.integratedLufs))
    {
        const float x = bar.getX() + bar.getWidth() * proportion (latest.integratedLufs, lufsBarMin, lufsBarMax);
        juce::Path tri;
        tri.addTriangle (x - 5.0f, bar.getBottom() + 9.0f, x + 5.0f, bar.getBottom() + 9.0f, x, bar.getBottom() + 2.0f);
        g.setColour (mmcolours::accentSoft);
        g.fillPath (tri);
    }

    // Scale.
    auto scale = inner.removeFromTop (30).toFloat().withTrimmedTop (10.0f);
    g.setFont (juce::FontOptions (11.0f));
    for (float mark : { -36.0f, -30.0f, -23.0f, -18.0f, -14.0f, -9.0f, -6.0f, 0.0f })
    {
        const float x = bar.getX() + bar.getWidth() * proportion (mark, lufsBarMin, lufsBarMax);
        g.setColour (mmcolours::muted);
        g.drawText (juce::String ((int) mark), juce::Rectangle<float> (x - 20.0f, scale.getY(), 40.0f, 14.0f),
                    juce::Justification::centred);
    }

    g.setColour (mmcolours::muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("bar = short-term   |   line = momentary   |   triangle = integrated",
                inner, juce::Justification::centredLeft);
}

void MirrorMirrorEditor::drawTruePeakPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (mmcolours::panel);
    g.fillRoundedRectangle (area.toFloat(), 10.0f);
    g.setColour (mmcolours::panelEdge);
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 10.0f, 1.0f);

    auto inner = area.reduced (18, 12);

    const bool over = shown.truePeakMaxDb > truePeakWarnDb;
    drawTile (g, inner.removeFromLeft (200), "True peak (max)", formatPeak (shown.truePeakMaxDb), "dBTP",
              over ? mmcolours::warn : mmcolours::text);

    inner.removeFromLeft (10);
    auto barArea = inner.withSizeKeepingCentre (inner.getWidth(), 40);
    auto bar = barArea.removeFromTop (14).toFloat();

    g.setColour (mmcolours::track);
    g.fillRoundedRectangle (bar, 4.0f);

    // Zone above the warning ceiling.
    const float warnX = bar.getX() + bar.getWidth() * proportion (truePeakWarnDb, peakBarMin, peakBarMax);
    g.setColour (mmcolours::warn.withAlpha (0.12f));
    g.fillRect (bar.withLeft (warnX));

    if (peakBarDb > peakBarMin)
    {
        const float p = proportion (peakBarDb, peakBarMin, peakBarMax);
        g.setColour (peakBarDb > truePeakWarnDb ? mmcolours::warn : mmcolours::good.withAlpha (0.85f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * p), 4.0f);
    }

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (mmcolours::muted);
    auto scale = barArea.toFloat().withTrimmedTop (6.0f);
    for (float mark : { -24.0f, -18.0f, -12.0f, -6.0f, -3.0f, -1.0f, 0.0f, 3.0f })
    {
        const float x = bar.getX() + bar.getWidth() * proportion (mark, peakBarMin, peakBarMax);
        g.drawText (juce::String ((int) mark), juce::Rectangle<float> (x - 15.0f, scale.getY(), 30.0f, 14.0f),
                    juce::Justification::centred);
    }
}
