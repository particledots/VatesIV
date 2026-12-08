// The Vates IV panel, in the gold "sections" look of Anamnesis 0.3.1, as in the draft approved on 2026-12-07.
// Laid out at 980 x 800 units and scaled to the window by the Zoom menu (75 to 200 %).
//
// Drawing is split in two so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines) is a child component drawn once into a stored picture (again only when the window opens or the zoom changes);
//   - 30 times a second only the areas whose content changed are redrawn (lamps, notes, the keyboard, the chosen
//     settings). Nothing is drawn while the window is closed (the panel only exists while it is open).
//
// Everything clickable that is not a knob is an area of the panel (hits()); click() does what a mouse click there
// does, so the check program can use it without a mouse.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <juce_gui_basics/juce_gui_basics.h>

class VatesPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = VtStyle::panelW, H = VtStyle::panelH;
    explicit VatesPanel (VatesAudioProcessor&);
    ~VatesPanel() override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (int)> onZoomChosen;

    enum Kind
    {
        kSelect, kInputMenu, kOutOn, kOutMenu, kEditHarmony, kFollow, kHarmonySrc, kTransposeSrc, kPiano, kAllHarm,
        kRoot, kOctave, kTrig, kGate, kTrsp, kGroup, kShare, kHold, kControl, kCcRange,
        // milestone 2
        kArpOn, kArpMode, kSpread, kClock, kMicroNote, kMicroClear, kMidiMode, kInter, kBendRange, kSeed,
        kSlotCell, kSlotLoad, kSlotSave, kCopy, kPaste, kFactory
    };
    struct Hit { juce::Rectangle<float> r; Kind kind; int a; const char* name; };
    std::vector<Hit> hits() const;
    bool click (float x, float y);                 // panel units
    // Menus: what each pill's menu holds, and choosing an item (by its id) without opening it.
    juce::PopupMenu buildMenu (Kind kind, int a) const;
    void applyMenu (Kind kind, int a, int id);

    // For the check program
    struct Frame { float x, y, w, h; const char* title; };
    static const std::vector<Frame>& frames();
    // The areas that change while playing (redrawn when notes, lamps and gates change, up to 30 times a second) ...
    static juce::Array<juce::Rectangle<int>> liveAreas();
    // ... and every area that can change at all (also redrawn when the harmony, the transpose or a setting changes).
    static juce::Array<juce::Rectangle<int>> changeAreas();
    // What a change of harmony or settings actually redraws: one rectangle around all of them (one simple clip draws
    // much faster than twelve separate pieces).
    static juce::Rectangle<int> changeBounds();
    juce::Component& getBackdrop() { return backdrop; }
    juce::ComboBox& getZoomMenu() { return zoomMenu; }
    juce::Slider& getHarmonyKnob() { return *harmonyKnob; }
    juce::Slider& getTransposeKnob() { return *transposeKnob; }
    juce::Slider& getCentsKnob() { return centsKnob; }
    static juce::String headerRightText();
    // Every text drawn, with its box (panel units), recorded while recording is on (the check paints once with it on).
    struct Drawn { juce::String text; juce::Rectangle<float> box; float room; bool fixed; };
    static void setRecording (std::vector<Drawn>* sink);
    // Every value each changing text can take, with the room it has.
    struct Variant { juce::String text; float size, spacing; bool medium; float room; juce::String what; };
    static std::vector<Variant> textVariants();
    void refreshNow() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (VatesPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        VatesPanel& owner;
    };

    VatesAudioProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    VtLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::unique_ptr<VtKnob> harmonyKnob, transposeKnob;
    juce::ComboBox zoomMenu;
    juce::Slider centsKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };   // not a Logic control
    bool settingKnob = false;
    vates::Cell clip[vates::kChannels]; bool haveClip = false;   // Copy / Paste of a harmony

    // What is shown (refreshed by the timer)
    vates::State st;
    uint32_t stVersion = 0;
    VtDisplay::Snapshot snap;
    VatesAudioProcessor::ViewState shownView;
    bool on[4] { true, true, true, true };
    int lastHarmonyParam = -1, lastTransposeParam = -100, lastClock[4] { -1, -1, -1, -1 };
    VtDisplay::Snapshot shownSnap;

    int editHarmony() const;
    int slotTarget() const;
    void editCents (int cents);
    void timerCallback() override;
    void paintBackdrop (juce::Graphics&);
    void showMenu (const Hit&);
};

class VatesAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit VatesAudioProcessorEditor (VatesAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    VatesPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);
private:
    VatesAudioProcessor& proc;
    VatesPanel panel;
};
