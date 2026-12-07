#include "Controls.h"
#include <VtFontData.h>

using namespace VtStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (VtFontData::SpaceGroteskRegular_ttf, VtFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (VtFontData::SpaceGroteskMedium_ttf, VtFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (VtFontData::MarcellusRegular_ttf, VtFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font VtStyle::font (float size, bool medium, float spacing)
{
    // Fonts are made once and kept (the panel asks for the same few sizes many times each frame; message thread only).
    // The list is never destroyed: destroying fonts while the host quits, after JUCE's own font store has gone, crashes.
    struct Entry { float size, spacing; bool medium; juce::Font font; };
    static auto& cache = *new std::vector<Entry>();
    for (const auto& e : cache)
        if (juce::exactlyEqual (e.size, size) && juce::exactlyEqual (e.spacing, spacing) && e.medium == medium) return e.font;
    cache.push_back ({ size, spacing, medium, make (medium ? faces().medium : faces().regular, size, spacing) });
    return cache.back().font;
}

juce::Font VtStyle::titleFont()
{
    return make (faces().title, titleSize, 8.0f);
}

// ------------------------------------------------------------------------------------------------ look

VtLookAndFeel::VtLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::PopupMenu::headerTextColourId, goldText());
    setColour (juce::ComboBox::textColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::Label::textColourId, text());
}

void VtLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                      juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one Continuo knob unit
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void VtLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (menu());
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 11.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 3.0f, cy - 1.5f);
    chevron.lineTo (cx, cy + 1.5f);
    chevron.lineTo (cx + 3.0f, cy - 1.5f);
    g.setColour (muted());
    g.strokePath (chevron, juce::PathStrokeType (1.0f));
    textIn (g, shortName (box.getText()).toUpperCase(), comboFont(), (float) (w - 10) * 0.5f, (float) h * 0.5f + 3.5f,
            muted(), juce::Justification::centred);
}

void VtLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (comboFont());
}

// ------------------------------------------------------------------------------------------------ knob

VtKnob::VtKnob (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setVelocityBasedMode (false);
    setMouseDragSensitivity (180);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}
