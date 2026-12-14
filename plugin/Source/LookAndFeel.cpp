#include "LookAndFeel.h"

MirrorLookAndFeel::MirrorLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, mmcolours::background);
    setColour (juce::TextButton::buttonColourId, mmcolours::panel);
    setColour (juce::TextButton::textColourOffId, mmcolours::accentSoft);
    setColour (juce::TextButton::textColourOnId, mmcolours::text);

    setColour (juce::ComboBox::backgroundColourId, mmcolours::panel);
    setColour (juce::ComboBox::outlineColourId, mmcolours::panelEdge.brighter (0.3f));
    setColour (juce::ComboBox::textColourId, mmcolours::accentSoft);
    setColour (juce::ComboBox::arrowColourId, mmcolours::accentSoft);
    setColour (juce::ComboBox::focusedOutlineColourId, mmcolours::accent);
    setColour (juce::PopupMenu::backgroundColourId, mmcolours::panel);
    setColour (juce::PopupMenu::textColourId, mmcolours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, mmcolours::accent.withAlpha (0.4f));
    setColour (juce::PopupMenu::highlightedTextColourId, mmcolours::text);
    setColour (juce::TooltipWindow::backgroundColourId, mmcolours::panel);
    setColour (juce::TooltipWindow::textColourId, mmcolours::text);
    setColour (juce::TooltipWindow::outlineColourId, mmcolours::panelEdge);
}

void MirrorLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                              bool isHighlighted, bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = bounds.getHeight() * 0.5f;

    auto fill = button.getToggleState() ? mmcolours::accent.withAlpha (0.35f) : mmcolours::panel;
    if (isHighlighted) fill = fill.brighter (0.12f);
    if (isDown)        fill = mmcolours::accent.withAlpha (0.35f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

    g.setColour (isHighlighted || button.getToggleState() ? mmcolours::accent : mmcolours::panelEdge.brighter (0.3f));
    g.drawRoundedRectangle (bounds, radius, 1.0f);
}

void MirrorLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool isHighlighted, bool)
{
    g.setColour (isHighlighted || button.getToggleState() ? mmcolours::text : mmcolours::accentSoft);
    g.setFont (juce::FontOptions (13.0f).withStyle ("Bold").withKerningFactor (0.06f));
    g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred);
}
