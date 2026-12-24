#include "Controls.h"

juce::Font uiFont (float size, bool bold)
{
    return juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
}

namespace
{
    void quiet (juce::Button& b)
    {
        // Clicks must not take the keyboard away from the A/B shortcuts.
        b.setWantsKeyboardFocus (false);
        b.setMouseClickGrabsKeyboardFocus (false);
    }

    float textWidth (const juce::Font& font, const juce::String& text)
    {
        return juce::GlyphArrangement::getStringWidth (font, text);
    }
}

//==============================================================================
DropButton::DropButton (const juce::String& name, bool o) : Button (name), text (name), outlined (o)
{
    quiet (*this);
}

void DropButton::setText (const juce::String& t)
{
    if (t != text)
    {
        text = t;
        repaint();
    }
}

void DropButton::setLit (bool l)
{
    if (l != lit)
    {
        lit = l;
        repaint();
    }
}

int DropButton::getIdealWidth() const
{
    return (int) std::ceil (textWidth (uiFont (14.0f, true), text)) + 38;
}

void DropButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    auto fill = lit ? mmcolours::accentDeep : (outlined ? mmcolours::background : mmcolours::track);
    if (isHighlighted || isDown)
        fill = fill.brighter (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 8.0f);

    if (outlined)
    {
        g.setColour (isHighlighted ? mmcolours::accent : mmcolours::outline);
        g.drawRoundedRectangle (bounds, 8.0f, 1.0f);
    }

    auto inner = getLocalBounds().reduced (11, 0);
    auto arrow = inner.removeFromRight (10).toFloat().withSizeKeepingCentre (9.0f, 6.0f);
    juce::Path p;
    p.addTriangle (arrow.getTopLeft(), arrow.getTopRight(), { arrow.getCentreX(), arrow.getBottom() });
    g.setColour (lit ? mmcolours::text : mmcolours::accent);
    g.fillPath (p);

    g.setColour (outlined && ! lit ? mmcolours::accentSoft : mmcolours::text);
    g.setFont (uiFont (14.0f, true));
    g.drawText (text, inner.withTrimmedRight (5), juce::Justification::centredLeft, true);
}

//==============================================================================
IconButton::IconButton (const juce::String& tip, Icon i) : Button (tip), icon (i)
{
    setTooltip (tip);
    quiet (*this);
}

void IconButton::setIcon (Icon i, const juce::String& tip)
{
    icon = i;
    setTooltip (tip);
    repaint();
}

void IconButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    if (isHighlighted || isDown)
    {
        g.setColour (mmcolours::track.brighter (isDown ? 0.25f : 0.1f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    }

    const auto box = getLocalBounds().toFloat().withSizeKeepingCentre (14.0f, 14.0f);
    const float x = box.getX(), y = box.getY();
    juce::Path p;

    switch (icon)
    {
        case Icon::duplicate:
            p.addRoundedRectangle (x, y + 4.0f, 10.0f, 10.0f, 2.0f);
            p.startNewSubPath (x + 4.0f, y + 1.0f);
            p.lineTo (x + 13.0f, y + 1.0f);
            p.lineTo (x + 13.0f, y + 10.0f);
            break;

        case Icon::detach:
        case Icon::dock:
        {
            p.startNewSubPath (x + 6.0f, y + 2.0f);
            p.lineTo (x + 1.0f, y + 2.0f);
            p.lineTo (x + 1.0f, y + 13.0f);
            p.lineTo (x + 12.0f, y + 13.0f);
            p.lineTo (x + 12.0f, y + 8.0f);
            const bool out = icon == Icon::detach;
            p.startNewSubPath (x + 6.0f, y + 8.0f);
            p.lineTo (x + 13.0f, y + 1.0f);
            if (out)
            {
                p.startNewSubPath (x + 9.0f, y + 1.0f);
                p.lineTo (x + 13.0f, y + 1.0f);
                p.lineTo (x + 13.0f, y + 5.0f);
            }
            else
            {
                p.startNewSubPath (x + 6.0f, y + 4.0f);
                p.lineTo (x + 6.0f, y + 8.0f);
                p.lineTo (x + 10.0f, y + 8.0f);
            }
            break;
        }

        case Icon::close:
            p.startNewSubPath (x + 2.0f, y + 2.0f);
            p.lineTo (x + 12.0f, y + 12.0f);
            p.startNewSubPath (x + 12.0f, y + 2.0f);
            p.lineTo (x + 2.0f, y + 12.0f);
            break;
    }

    g.setColour (isHighlighted ? mmcolours::text : mmcolours::muted);
    g.strokePath (p, juce::PathStrokeType (1.5f));
}

//==============================================================================
void SegmentedControl::setItems (const juce::StringArray& i)
{
    items = i;
    dimmed.clear();
    dimmed.insertMultiple (0, false, items.size());
    repaint();
}

void SegmentedControl::setSelected (int i)
{
    if (i != selected)
    {
        selected = i;
        repaint();
    }
}

void SegmentedControl::setDimmed (int i, bool d)
{
    if (dimmed[i] != d)
    {
        dimmed.set (i, d);
        repaint();
    }
}

juce::Rectangle<int> SegmentedControl::itemBounds (int i) const
{
    const int n = juce::jmax (1, items.size());
    const int x0 = getWidth() * i / n, x1 = getWidth() * (i + 1) / n;
    return { x0, 0, x1 - x0, getHeight() };
}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    juce::Path outline;
    outline.addRoundedRectangle (bounds, 8.0f);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (outline);
        for (int i = 0; i < items.size(); ++i)
        {
            const bool on = i == selected;
            if (on)
            {
                g.setColour (mmcolours::accentDeep);
                g.fillRect (itemBounds (i));
            }
            g.setColour (on ? mmcolours::text : mmcolours::muted.withAlpha (dimmed[i] ? 0.5f : 1.0f));
            g.setFont (uiFont (13.5f, true));
            g.drawText (items[i], itemBounds (i), juce::Justification::centred);
        }
    }

    g.setColour (mmcolours::outline);
    g.strokePath (outline, juce::PathStrokeType (1.0f));
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < items.size(); ++i)
        if (itemBounds (i).contains (e.getPosition()) && onSelect)
        {
            onSelect (i);
            return;
        }
}

//==============================================================================
SwitchButton::SwitchButton (const juce::String& label) : Button (label)
{
    setClickingTogglesState (true);
    quiet (*this);
}

void SwitchButton::paintButton (juce::Graphics& g, bool isHighlighted, bool)
{
    const bool on = getToggleState();
    auto area = getLocalBounds();
    const auto body = area.removeFromLeft (40).toFloat().withSizeKeepingCentre (38.0f, 21.0f);

    g.setColour (on ? mmcolours::warn.withAlpha (0.45f) : mmcolours::outline);
    g.fillRoundedRectangle (body, body.getHeight() * 0.5f);
    g.setColour (on ? mmcolours::warn : mmcolours::muted);
    g.fillEllipse (body.withWidth (body.getHeight()).withX (on ? body.getRight() - body.getHeight() : body.getX()).reduced (3.0f));

    g.setColour (on ? mmcolours::warn : (isHighlighted ? mmcolours::text : mmcolours::muted));
    g.setFont (uiFont (13.5f, true));
    g.drawText (getName(), area.withTrimmedLeft (8), juce::Justification::centredLeft, true);
}
