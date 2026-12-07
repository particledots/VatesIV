// The panel's fonts, the look of menus and pop-ups, and the knob (from Continuo, renamed).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"

class VtLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VtLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return comboFont(); }
    juce::Font getPopupMenuFont() override { return VtStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return VtStyle::font (11.0f, false, 1.0f); }

    static juce::Font comboFont() { return VtStyle::font (9.5f, false, 1.2f); }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the knob's square; the drawing scales with it (62 units = Continuo's size).
class VtKnob : public juce::Slider
{
public:
    VtKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
