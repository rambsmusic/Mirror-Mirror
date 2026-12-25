#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "LookAndFeel.h"

/** Small controls shared by the top bar and the dashboard windows. */

juce::Font uiFont (float size, bool bold = false);

/** A button that opens a menu: a text and a small arrow. */
class DropButton : public juce::Button
{
public:
    explicit DropButton (const juce::String& name, bool outlined = true);

    void setText (const juce::String&);
    /** Purple background, to show that something is switched on. */
    void setLit (bool);
    int getIdealWidth() const;

    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

private:
    juce::String text;
    bool outlined = true, lit = false;
};

/** One of the small window icons. */
class IconButton : public juce::Button
{
public:
    enum class Icon { duplicate, detach, dock, close };
    IconButton (const juce::String& tooltip, Icon);
    void setIcon (Icon, const juce::String& tooltip);
    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

private:
    Icon icon;
};

/** A row of joined buttons where one is selected. */
class SegmentedControl : public juce::Component
{
public:
    std::function<void (int)> onSelect;

    void setItems (const juce::StringArray&);
    void setSelected (int);
    void setDimmed (int index, bool);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> itemBounds (int) const;
    juce::StringArray items;
    juce::Array<bool> dimmed;
    int selected = 0;
};

/** An on/off switch with a label. */
class SwitchButton : public juce::Button
{
public:
    explicit SwitchButton (const juce::String& label);
    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;
};
