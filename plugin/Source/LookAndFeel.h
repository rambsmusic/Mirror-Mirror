#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** "Night studio" palette: dark background, purple accents, kept subtle. */
namespace mmcolours
{
    const juce::Colour background  { 0xff0d0b14 };
    const juce::Colour panel       { 0xff16121f };
    const juce::Colour panelEdge   { 0xff2a2338 };
    const juce::Colour track       { 0xff221c2e };
    const juce::Colour accent      { 0xff8b5cf6 };
    const juce::Colour accentSoft  { 0xffc4b5fd };
    const juce::Colour accentDeep  { 0xff6d43d8 };
    const juce::Colour outline     { 0xff3a3150 };
    const juce::Colour text        { 0xffece8f5 };
    const juce::Colour muted       { 0xffa29ab3 };
    const juce::Colour good        { 0xff34d399 };
    const juce::Colour warn        { 0xfff59e0b };
}

class MirrorLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MirrorLookAndFeel();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& background,
                               bool isHighlighted, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isHighlighted, bool isDown) override;
};
