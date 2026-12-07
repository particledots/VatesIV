#include "PluginEditor.h"
#include "Parameters.h"

#include <cmath>

using namespace VtStyle;

namespace
{
    // ---------------------------------------------------------------------------------------------- layout (units)
    constexpr float kRows[4] = { 116.0f, 160.0f, 204.0f, 248.0f };
    // Inputs
    constexpr float kInPillX = 56.0f, kInPillW = 94.0f, kInLampX = 162.0f, kGateLampX = 186.0f;
    // Quantizer columns
    constexpr float kChLampX = 244.0f, kChNumX = 266.0f, kStripX = 288.0f, kStripKey = 13.0f;
    constexpr float kNoteX = 478.0f, kOctX = 518.0f, kRootX = 556.0f, kTrigX = 594.0f, kGateX = 630.0f, kTrspX = 670.0f,
                    kArpX = 708.0f, kGrpX = 742.0f;
    // Outputs
    constexpr float kOutLampX = 794.0f, kOutPillX = 846.0f, kOutPillW = 58.0f, kBendX = 938.0f;
    // Harmony section
    constexpr float kHarmX = 120.0f, kHarmY = 420.0f, kHarmRing = 34.0f, kHarmNumR = 49.0f;
    constexpr float kTrspKX = 226.0f, kTrspKY = 412.0f, kTrspRing = 24.0f;
    const juce::Rectangle<float> kHarmPill { 72.0f, 486.0f, 96.0f, 16.0f }, kTrspPill { 186.0f, 486.0f, 80.0f, 16.0f };
    constexpr float kCellsY = 526.0f;
    // Keyboard
    constexpr float kKbX = 333.0f, kKbY = 352.0f, kKbW = 38.0f, kKbH = 96.0f, kBlackW = 24.0f, kBlackH = 58.0f;
    constexpr float kRootCellX = 368.0f, kRootCellY = 466.0f;
    // Edit rows
    constexpr float kEditRowY[5] = { 348.0f, 380.0f, 412.0f, 444.0f, 476.0f };
    constexpr float kOctOptX = 748.0f, kOctStep = 31.0f;
    constexpr float kTrigOpt[2] = { 748.0f, 868.0f };
    constexpr float kGateOpt[3] = { 748.0f, 800.0f, 860.0f };
    constexpr float kTrspOpt[4] = { 748.0f, 794.0f, 860.0f, 906.0f };
    constexpr float kGroupOpt[3] = { 748.0f, 808.0f, 846.0f };
    // Options
    constexpr float kOptY[6] = { 596.0f, 624.0f, 652.0f, 680.0f, 708.0f, 736.0f };
    constexpr float kOptPillX = 688.0f, kOptPillW = 84.0f;

    const char* const kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int kWhite[7] = { 0, 2, 4, 5, 7, 9, 11 };
    const int kBlackPc[5] = { 1, 3, 6, 8, 10 }; const int kBlackPos[5] = { 1, 2, 4, 5, 6 };

    struct Range { int lo, hi; };
    const Range kCcRanges[] = { { 36, 96 }, { 48, 84 }, { 24, 120 }, { 48, 96 }, { 36, 72 }, { 60, 84 }, { 60, 72 }, { 0, 127 } };
    constexpr int kNumCcRanges = 8;

    juce::String noteName (int p) { return juce::String (kNames[((p % 12) + 12) % 12]) + juce::String (p / 12 - 2); }
    juce::String minus (int v) { return v < 0 ? juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (-v) : (v > 0 ? "+" + juce::String (v) : juce::String ("0")); }

    // ---------------------------------------------------------------------------------------------- text
    std::vector<VatesPanel::Drawn>* recording = nullptr;

    void txt (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size, int just = 0,
              float spacing = 1.2f, bool medium = false, bool fixed = false, float room = 0.0f)
    {
        const auto f = font (size, medium, spacing);
        const auto j = just == 0 ? juce::Justification::centredLeft : (just == 1 ? juce::Justification::centred : juce::Justification::centredRight);
        textIn (g, s, f, x, y, c, j);
        if (recording != nullptr)
        {
            const float w = widthOf (s, f);
            const float left = just == 0 ? x : (just == 1 ? x - w * 0.5f : x - w);
            recording->push_back ({ s, { left, y - f.getAscent() * 0.72f, w, f.getAscent() * 0.72f }, room, fixed });
        }
    }

    // ---------------------------------------------------------------------------------------------- shapes
    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }

    void stroke (juce::Graphics& g, const juce::Path& p, bool dotted = false)
    {
        g.setColour (gold());
        if (! dotted) { g.strokePath (p, juce::PathStrokeType (0.9f)); return; }
        juce::Path d;
        const float dash[2] = { 2.0f, 2.5f };
        juce::PathStrokeType (0.9f).createDashedStroke (d, p, dash, 2);
        g.fillPath (d);
    }

    void frame (juce::Graphics& g, const VatesPanel::Frame& f)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const auto ff = font (11.0f, false, 2.0f);
        const float tw = widthOf (f.title, ff);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 6.0f, tw + 12.0f, 12.0f);
        txt (g, f.title, f.x + 18.0f, f.y + 4.0f, goldText(), 11.0f, 0, 2.0f, false, true, f.w - 36.0f);
    }

    void radio (juce::Graphics& g, float x, float y, const juce::String& label, bool chosen, float size = 10.5f, bool fixed = false)
    {
        drawLamp (g, x, y - 3.5f, chosen, chosen ? 3.2f : 3.0f);
        txt (g, label, x + 8.0f, y, chosen ? text() : muted(), size, 0, 1.2f, false, fixed);
    }

    void pillShape (juce::Graphics& g, juce::Rectangle<float> r, bool chevron)
    {
        g.setColour (menu());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (gold());
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
        if (chevron)
        {
            const float cx = r.getRight() - 11.0f, cy = r.getCentreY();
            juce::Path p;
            p.startNewSubPath (cx - 3.0f, cy - 1.5f); p.lineTo (cx, cy + 1.5f); p.lineTo (cx + 3.0f, cy - 1.5f);
            g.setColour (muted());
            g.strokePath (p, juce::PathStrokeType (1.0f));
        }
    }

    void pill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& s, bool chevron = true, float size = 9.5f, bool fixed = false)
    {
        pillShape (g, r, chevron);
        const float room = r.getWidth() - (chevron ? 22.0f : 10.0f);
        txt (g, s, chevron ? r.getX() + (r.getWidth() - 10.0f) * 0.5f : r.getCentreX(), r.getCentreY() + 3.5f, text(), size, 1, 1.2f, false, fixed, room);
    }

    void arc (juce::Graphics& g, float cx, float cy, float ring)
    {
        juce::Path p;
        p.addCentredArc (cx, cy, ring, ring, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f));
        const float d = ring * 0.70710678f;
        g.fillEllipse (cx - d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (cx + d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
    }

    // A strip of 12 small keys: lit = in the scale, bright = playing.
    void strip (juce::Graphics& g, float x, float y, float kw, float kh, unsigned mask, int playingPc)
    {
        for (int i = 0; i < 12; ++i)
        {
            const bool in = (mask >> i) & 1u, pl = i == playingPc;
            const bool black = i == 1 || i == 3 || i == 6 || i == 8 || i == 10;
            const auto r = juce::Rectangle<float> (x + (float) i * kw + 0.6f, y, kw - 1.2f, kh);
            g.setColour (pl ? lamp() : (in ? lampFill() : juce::Colour (black ? 0xFF0F0F11 : 0xFF18171A)));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour (in || pl ? lamp() : skirtLine());
            g.drawRoundedRectangle (r, 2.0f, 0.8f);
            if (pl)
            {
                g.setColour (lamp().withAlpha (0.18f));
                g.fillEllipse (r.getCentreX() - kw * 0.9f, r.getCentreY() - kw * 0.9f, kw * 1.8f, kw * 1.8f);
            }
        }
    }

    juce::Rectangle<float> radioHit (float x, float y, const juce::String& label, float size = 10.5f)
    {
        return { x - 6.0f, y - 11.0f, 16.0f + widthOf (label, font (size, false, 1.2f)), 15.0f };
    }

    const char* const kTrigLabels[2] = { "EVERY CHANGE", "LEGATO" };
    const char* const kGateLabels[3] = { "OFF", "HOLD", "RESET" };
    const char* const kTrspLabels[4] = { "OFF", "OCTAVE", "PRE", "POST" };
    const char* const kTrspShort[4] = { "OFF", "OCT", "PRE", "POST" };
    const char* const kGroupLabels[3] = { "NONE", "A", "B" };
    const char* const kShareLabels[3] = { "SCALES", "+ EDIT", "ALL" };
    const char* const kHoldLabels[2] = { "TRACK", "SAMPLE" };

    juce::String inputText (const vates::Routing& r, int k)
    {
        const juce::String where = r.listen[k] == 0 ? juce::String ("ANY") : juce::String (r.listen[k]);
        if (r.source[k] == vates::kSrcNotes) return "NOTES " + juce::String::fromUTF8 ("\xc2\xb7") + " " + where;
        if (r.source[k] == vates::kSrcCC) return "CC " + juce::String (r.cc[k]) + " " + juce::String::fromUTF8 ("\xc2\xb7") + " " + where;
        return "EMPTY";
    }
    juce::String ccText (int cc) { return cc < 0 ? juce::String ("KNOB") : "CC " + juce::String (cc); }
    juce::String rangeText (int lo, int hi) { return noteName (lo) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + noteName (hi); }
    juce::String controlText (int c) { return c == 0 ? juce::String ("OFF") : "CH " + juce::String (c); }
}

// ================================================================================================ fixed lists

const std::vector<VatesPanel::Frame>& VatesPanel::frames()
{
    static const std::vector<Frame> f = {
        { 14, 56, 196, 244, "INPUTS" }, { 222, 56, 544, 244, "QUANTIZER" }, { 778, 56, 188, 244, "OUTPUTS" },
        { 14, 312, 280, 236, "HARMONY" }, { 306, 312, 320, 236, "KEYBOARD" }, { 638, 312, 328, 236, "EDIT" },
        { 14, 560, 172, 230, "ARPEGGIATOR" }, { 198, 560, 172, 230, "MICROTUNING" }, { 382, 560, 176, 230, "MIDI (EXPAND)" },
        { 570, 560, 216, 230, "OPTIONS" }, { 798, 560, 168, 230, "SLOTS" } };
    return f;
}

juce::String VatesPanel::headerRightText() { return juce::String ("MIDI EFFECT ") + JucePlugin_VersionString; }

void VatesPanel::setRecording (std::vector<Drawn>* sink) { recording = sink; }

juce::Array<juce::Rectangle<int>> VatesPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 152, 100, 46, 164 });    // the inputs' IN and GATE lamps
    a.add ({ 236, 96, 262, 168 });    // the quantizer rows: lamps, strips, notes
    a.add ({ 326, 346, 284, 108 });   // the keyboard's keys
    return a;
}

juce::Array<juce::Rectangle<int>> VatesPanel::changeAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 52, 94, 154, 200 });     // 0 inputs: pills, lamps, caption
    a.add ({ 230, 94, 532, 200 });    // 1 quantizer rows and caption
    a.add ({ 786, 94, 176, 172 });    // 2 outputs
    a.add ({ 18, 330, 272, 216 });    // 3 harmony: numbers, value, pills, edit harmony
    a.add ({ 226, 286, 30, 108 });    // 4 the transpose flow line (dotted while no channel uses it)
    a.add ({ 310, 326, 312, 162 });   // 5 keyboard, caption, root
    a.add ({ 642, 334, 320, 210 });   // 6 edit rows and caption
    a.add ({ 684, 580, 92, 112 });    // 7 options pills
    return a;
}

std::vector<VatesPanel::Variant> VatesPanel::textVariants()
{
    std::vector<Variant> v;
    vates::Routing r;
    for (int s = 0; s < 3; ++s)
        for (int l = 0; l <= 16; ++l)
            for (int c : { 0, 7, 20, 31 })
            {
                r.source[0] = (uint8_t) s; r.listen[0] = (uint8_t) l; r.cc[0] = (uint8_t) c;
                v.push_back ({ inputText (r, 0), 9.5f, 1.2f, false, kInPillW - 22.0f, "input menu" });
            }
    for (int c = 1; c <= 16; ++c) v.push_back ({ "CH " + juce::String (c), 9.5f, 1.2f, false, kOutPillW - 22.0f, "output menu" });
    for (int p = 0; p < 128; ++p) v.push_back ({ noteName (p), 13.0f, 0.5f, true, 34.0f, "note" });
    for (int o = -3; o <= 3; ++o) v.push_back ({ minus (o), 11.0f, 0.5f, false, 28.0f, "octave" });
    for (int o = 0; o < 12; ++o) v.push_back ({ juce::String (o), 11.0f, 0.5f, false, 28.0f, "root" });
    for (auto* t : kTrspShort) v.push_back ({ t, 10.5f, 1.0f, false, 34.0f, "transpose mode" });
    for (auto* t : { "A", "B", "\xe2\x80\x93" }) v.push_back ({ juce::String::fromUTF8 (t), 11.0f, 0.0f, false, 24.0f, "group" });
    for (int c = -1; c < 32; ++c) { v.push_back ({ ccText (c), 9.5f, 1.2f, false, kHarmPill.getWidth() - 22.0f, "harmony from" });
                                    v.push_back ({ ccText (c), 9.5f, 1.2f, false, kTrspPill.getWidth() - 22.0f, "transpose from" }); }
    for (int t = -60; t <= 60; ++t) v.push_back ({ minus (t) + " ST", 10.0f, 1.0f, false, 84.0f, "transpose value" });
    for (int k = 1; k <= 4; ++k)
        for (int h = 1; h <= 8; ++h)
        {
            v.push_back ({ "CHANNEL " + juce::String (k) + juce::String::fromUTF8 (" \xc2\xb7 HARMONY ") + juce::String (h), 10.5f, 1.3f, false, 164.0f, "keyboard caption" });
            v.push_back ({ "SETTINGS OF CHANNEL " + juce::String (k) + " AT HARMONY " + juce::String (h), 9.5f, 1.1f, false, 300.0f, "edit caption" });
        }
    for (int h = 1; h <= 8; ++h)
    {
        v.push_back ({ "SCALES OF HARMONY " + juce::String (h), 9.5f, 1.2f, false, 230.0f, "quantizer caption" });
        v.push_back ({ "PLAYING " + juce::String (h), 9.5f, 1.0f, false, 96.0f, "harmony value" });
    }
    for (int c = 0; c <= 16; ++c) v.push_back ({ "CONTROL KEYS: " + controlText (c), 9.5f, 1.2f, false, 170.0f, "inputs caption" });
    for (auto* t : kShareLabels) v.push_back ({ t, 9.5f, 1.2f, false, kOptPillW - 22.0f, "groups share" });
    for (auto* t : kHoldLabels) v.push_back ({ t, 9.5f, 1.2f, false, kOptPillW - 22.0f, "hold" });
    for (int c = 0; c <= 16; ++c) v.push_back ({ controlText (c), 9.5f, 1.2f, false, kOptPillW - 22.0f, "control keys" });
    for (auto& rg : kCcRanges) v.push_back ({ rangeText (rg.lo, rg.hi), 9.5f, 1.2f, false, kOptPillW - 22.0f, "cc range" });
    return v;
}

// ================================================================================================ panel

VatesPanel::VatesPanel (VatesAudioProcessor& p) : proc (p), apvts (p.getValueTreeState())
{
    setLookAndFeel (&lnf);

    backdrop.setBounds (0, 0, W, H);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    harmonyKnob = std::make_unique<VtKnob> (apvts, VtParams::harmony);
    harmonyKnob->setBounds ((int) kHarmX - 39, (int) kHarmY - 39, 78, 78);
    addAndMakeVisible (*harmonyKnob);
    transposeKnob = std::make_unique<VtKnob> (apvts, VtParams::transpose);
    transposeKnob->setBounds ((int) kTrspKX - 28, (int) kTrspKY - 28, 56, 56);
    addAndMakeVisible (*transposeKnob);

    for (int i = 0; i < VatesAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (VatesAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.view.zoom + 1, juce::dontSendNotification);
    zoomMenu.setBounds (866, 15, 94, 18);
    zoomMenu.onChange = [this] { const int z = zoomMenu.getSelectedId() - 1; if (z >= 0 && onZoomChosen) onZoomChosen (z); };
    addAndMakeVisible (zoomMenu);

    setSize (W, H);
    st = proc.getStateCopy();
    stVersion = proc.getStateVersion();
    proc.getDisplay().read (snap);
    shownView = proc.view;
    timerCallback();
    startTimerHz (30);
}

VatesPanel::~VatesPanel() { stopTimer(); setLookAndFeel (nullptr); }

int VatesPanel::editHarmony() const { return proc.view.follow ? snap.harmony : proc.view.editHarmony; }

void VatesPanel::timerCallback()
{
    const auto areas = changeAreas();
    VtDisplay::Snapshot s;
    bool displayChanged = false;
    if (proc.getDisplay().read (s) && ! (s == snap)) { snap = s; displayChanged = true; }
    bool settingsChanged = false;
    if (proc.getStateVersion() != stVersion) { stVersion = proc.getStateVersion(); st = proc.getStateCopy(); settingsChanged = true; }
    const auto& v = proc.view;
    if (v.channel != shownView.channel || v.editHarmony != shownView.editHarmony || v.follow != shownView.follow
        || v.allHarmonies != shownView.allHarmonies) { shownView = v; settingsChanged = true; }
    for (int k = 0; k < 4; ++k)
    {
        const bool o = apvts.getRawParameterValue (VtParams::onIds[k])->load() > 0.5f;
        if (o != on[k]) { on[k] = o; settingsChanged = true; }
    }
    const int hp = juce::roundToInt (apvts.getRawParameterValue (VtParams::harmony)->load());
    const int tp = juce::roundToInt (apvts.getRawParameterValue (VtParams::transpose)->load());
    if (hp != lastHarmonyParam || tp != lastTransposeParam) { lastHarmonyParam = hp; lastTransposeParam = tp; displayChanged = true; }

    // A control that does nothing at the moment is dimmed
    bool trspUsed = false;
    for (int k = 0; k < 4; ++k) trspUsed |= st.work.cell[k][snap.harmony].trsp != vates::kTrspOff;
    transposeKnob->setAlpha (trspUsed && st.routing.transposeCC < 0 ? 1.0f : dimAlpha);
    harmonyKnob->setAlpha (st.routing.harmonyCC < 0 ? 1.0f : dimAlpha);

    if (displayChanged && (snap.harmony != shownSnap.harmony || snap.transpose != shownSnap.transpose
                           || snap.harmonyFrom != shownSnap.harmonyFrom)) settingsChanged = true;
    if (settingsChanged) { for (auto& a : areas) repaint (a); shownSnap = snap; return; }
    if (displayChanged) { for (auto& a : liveAreas()) repaint (a); shownSnap = snap; }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void VatesPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header: the title between two ornament lines
    textIn (g, "VATES IV", titleFont(), titleCentre, titleBaseline, goldText(), juce::Justification::centred);
    if (recording != nullptr) recording->push_back ({ "VATES IV", { titleCentre - titleWidth() * 0.5f, 14.0f, titleWidth(), 20.0f }, titleRight - titleLeft, true });
    g.setColour (gold());
    g.fillRect (300.0f, 24.6f, ornamentLeftEnd - 300.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 680.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (298.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (678.2f, 23.2f, 3.6f, 3.6f);
    txt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, 0, 2.5f, false, true, 270.0f);
    txt (g, headerRightText(), 858.0f, 29.0f, muted(), 11.0f, 2, 2.5f, false, true, 170.0f);

    for (const auto& f : frames()) frame (g, f);

    // ---- Inputs
    txt (g, "SOURCE", 30.0f, 84.0f, goldText(), 11.0f, 0, 1.5f, false, true);
    txt (g, "IN", kInLampX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    txt (g, "GATE", 188.0f, 84.0f, goldText(), 10.0f, 1, 1.0f, false, true);
    for (int k = 0; k < 4; ++k) txt (g, "IN " + juce::String (k + 1), 30.0f, kRows[k] + 4.0f, text(), 11.0f, 0, 1.2f, true, true);

    // ---- Quantizer
    txt (g, "SCALE", kStripX, 84.0f, goldText(), 10.5f, 0, 1.3f, false, true);
    const std::pair<float, const char*> hdr[] = { { kNoteX, "NOTE" }, { kOctX, "OCT" }, { kRootX, "ROOT" }, { kTrigX, "TRIG" },
                                                  { kGateX, "GATE" }, { kTrspX, "TRSP" }, { kGrpX, "GRP" } };
    for (auto& [x, s] : hdr) txt (g, s, x, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.beginTransparencyLayer (dimAlpha);
        txt (g, "ARP", kArpX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
        for (float y : kRows) drawLamp (g, kArpX, y, false, 3.0f);
        g.endTransparencyLayer();
    }
    txt (g, "ARP: MILESTONE 2", 752.0f, 284.0f, muted(), 9.5f, 2, 1.2f, false, true);

    // ---- Outputs
    txt (g, "ON", kOutLampX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    txt (g, "MIDI", kOutPillX + kOutPillW * 0.5f, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.beginTransparencyLayer (dimAlpha);
        txt (g, "BEND", kBendX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
        for (float y : kRows) txt (g, juce::String::fromUTF8 ("0 \xc2\xa2"), kBendX, y + 4.0f, muted(), 10.5f, 1, 0.5f, false, true);
        g.endTransparencyLayer();
    }
    for (int k = 0; k < 4; ++k) txt (g, "OUT " + juce::String (k + 1), 806.0f, kRows[k] + 4.0f, text(), 10.5f, 0, 1.1f, true, true);
    txt (g, "BEND: MILESTONE 2", 794.0f, 284.0f, muted(), 9.5f, 0, 1.2f, false, true);

    // ---- Flow lines: each input into its quantizer row, each row out to its output
    for (float y : kRows)
    {
        juce::Path a; a.startNewSubPath (198.0f, y); a.lineTo (232.0f, y); stroke (g, a); node (g, 198.0f, y); node (g, 232.0f, y);
        juce::Path b; b.startNewSubPath (756.0f, y); b.lineTo (784.0f, y); stroke (g, b); node (g, 756.0f, y); node (g, 784.0f, y);
    }
    // the Harmony knob chooses the scales the quantizer plays
    {
        juce::Path p; p.startNewSubPath (kHarmX, 368.0f); p.lineTo (kHarmX, 306.0f); p.lineTo (252.0f, 306.0f); p.lineTo (252.0f, 292.0f);
        stroke (g, p.createPathWithRoundedCorners (4.0f)); node (g, kHarmX, 368.0f); node (g, 252.0f, 292.0f);
    }

    // ---- Harmony section
    arc (g, kHarmX, kHarmY, kHarmRing);
    arc (g, kTrspKX, kTrspKY, kTrspRing);
    txt (g, "HARMONY", kHarmX, 478.0f, text(), 11.0f, 1, 1.2f, false, true);
    txt (g, "TRANSPOSE", kTrspKX, 450.0f, text(), 11.0f, 1, 1.2f, false, true);
    txt (g, "EDIT HARMONY", 30.0f, 520.0f, goldText(), 10.5f, 0, 1.3f, false, true);

    // ---- Keyboard
    txt (g, "ROOT", 324.0f, 478.0f, goldText(), 10.5f, 0, 1.3f, false, true);
    txt (g, "CLICK A KEY TO ADD OR REMOVE IT", 324.0f, 506.0f, muted(), 9.5f, 0, 1.1f, false, true);
    txt (g, "EMPTY SCALE: THE CHANNEL IS SILENT", 324.0f, 522.0f, muted(), 9.5f, 0, 1.1f, false, true);
    txt (g, "ROOT: MOVES THE SCALE UP BY SEMITONES", 324.0f, 538.0f, muted(), 9.5f, 0, 1.1f, false, true);

    // ---- Edit
    const char* rowsT[5] = { "OCTAVE", "TRIGGER", "GATE", "TRANSPOSE", "GROUP" };
    for (int i = 0; i < 5; ++i) txt (g, rowsT[i], 656.0f, kEditRowY[i], goldText(), 10.5f, 0, 1.3f, false, true);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.beginTransparencyLayer (dimAlpha);
        radio (g, kGateOpt[2], kEditRowY[2], "RESET", false, 10.5f, true);
        g.endTransparencyLayer();
    }
    txt (g, "RESET (ARPEGGIATOR): MILESTONE 2", 656.0f, 528.0f, muted(), 9.5f, 0, 1.1f, false, true);

    // ---- Options
    const char* optT[6] = { "GROUPS SHARE", "HOLD", "CONTROL KEYS", "CC RANGE", "BEND RANGE", "ARP SEED" };
    for (int i = 0; i < 4; ++i) txt (g, optT[i], 586.0f, kOptY[i], goldText(), 10.5f, 0, 1.3f, false, true);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.beginTransparencyLayer (dimAlpha);
        txt (g, optT[4], 586.0f, kOptY[4], goldText(), 10.5f, 0, 1.3f, false, true);
        txt (g, optT[5], 586.0f, kOptY[5], goldText(), 10.5f, 0, 1.3f, false, true);
        pill (g, { kOptPillX, kOptY[4] - 14.0f, kOptPillW, 20.0f }, "48 ST", true, 9.5f, true);
        pill (g, { kOptPillX, kOptY[5] - 14.0f, kOptPillW, 20.0f }, "1", true, 9.5f, true);
        g.endTransparencyLayer();
    }
    txt (g, "BEND, SEED: MILESTONE 2", 586.0f, 778.0f, muted(), 9.5f, 0, 1.2f, false, true);

    // ---- The milestone 2 sections, dimmed
    auto m2 = [&] (float right) { txt (g, "MILESTONE 2", right, 778.0f, muted(), 9.5f, 2, 1.5f, false, true); };
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.beginTransparencyLayer (dimAlpha);
        // Arpeggiator
        radio (g, 30.0f, 590.0f, "ARP ON CHANNEL 1", false, 10.0f, true);
        txt (g, "MODE", 30.0f, 614.0f, goldText(), 10.5f, 0, 1.3f, false, true);
        radio (g, 30.0f, 634.0f, "UP", true, 10.0f, true); radio (g, 30.0f, 652.0f, "DOWN", false, 10.0f, true);
        radio (g, 30.0f, 670.0f, "PENDULUM", false, 10.0f, true);
        radio (g, 110.0f, 634.0f, "SPIRAL", false, 10.0f, true); radio (g, 110.0f, 652.0f, "RANDOM", false, 10.0f, true);
        txt (g, "SPREAD", 30.0f, 698.0f, goldText(), 10.5f, 0, 1.3f, false, true);
        for (int i = 0; i < 4; ++i) radio (g, 90.0f + 24.0f * (float) i, 698.0f, juce::String (i + 1), i == 0, 10.0f, true);
        txt (g, "CLOCK", 30.0f, 728.0f, goldText(), 10.5f, 0, 1.3f, false, true);
        pill (g, { 82.0f, 714.0f, 92.0f, 20.0f }, "IN NOTES", true, 9.5f, true);
        // Microtuning
        txt (g, juce::String::fromUTF8 ("CHANNEL 1 \xc2\xb7 HARMONY 1"), 214.0f, 588.0f, goldText(), 10.0f, 0, 1.2f, false, true);
        strip (g, 214.0f, 600.0f, 12.5f, 24.0f, 0u, -1);
        txt (g, "NOTE C", 214.0f, 640.0f, text(), 10.5f, 0, 1.2f, false, true);
        arc (g, 252.0f, 690.0f, 22.0f);
        {
            const float u = 40.0f / 62.0f;   // a small knob, drawn like the real ones
            g.setColour (skirt()); g.fillEllipse (252.0f - 22.0f * u, 690.0f - 22.0f * u, 44.0f * u, 44.0f * u);
            g.setColour (cap()); g.fillEllipse (252.0f - 16.0f * u, 690.0f - 16.0f * u, 32.0f * u, 32.0f * u);
            g.setColour (pointer()); g.fillRect (251.0f, 690.0f - 15.0f * u, 2.0f, 10.0f * u);
        }
        txt (g, "CENTS", 252.0f, 728.0f, text(), 10.5f, 1, 1.2f, false, true);
        txt (g, juce::String::fromUTF8 ("0 \xc2\xa2"), 252.0f, 742.0f, muted(), 10.0f, 1, 0.5f, false, true);
        pill (g, { 304.0f, 680.0f, 56.0f, 20.0f }, "CLEAR", false, 9.5f, true);
        // MIDI (Expand)
        txt (g, juce::String::fromUTF8 ("MODE \xc2\xb7 CHANNEL 1"), 398.0f, 590.0f, goldText(), 10.5f, 0, 1.3f, false, true);
        radio (g, 398.0f, 612.0f, "OFF", true, 10.0f, true); radio (g, 398.0f, 630.0f, "SCALE FROM MIDI", false, 10.0f, true);
        radio (g, 398.0f, 648.0f, "NOTES", false, 10.0f, true); radio (g, 398.0f, 666.0f, "NOTES + QUANTIZE", false, 10.0f, true);
        txt (g, "INTERACTION", 398.0f, 694.0f, goldText(), 10.5f, 0, 1.3f, false, true);
        radio (g, 398.0f, 714.0f, "NONE", true, 10.0f, true); radio (g, 458.0f, 714.0f, "SHIFT", false, 10.0f, true);
        radio (g, 398.0f, 732.0f, "NORMALISE", false, 10.0f, true);
        // Slots
        txt (g, "SLOT 1", 814.0f, 592.0f, text(), 13.0f, 0, 1.5f, true, true);
        txt (g, "SAVED", 950.0f, 592.0f, muted(), 9.5f, 2, 1.2f, false, true);
        for (int i = 0; i < 10; ++i)
        {
            const juce::Rectangle<float> r (814.0f + (float) (i % 5) * 28.0f, 604.0f + (float) (i / 5) * 26.0f, 24.0f, 20.0f);
            g.setColour (i == 0 ? lampFill() : menu()); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (i == 0 ? lamp() : skirtLine()); g.drawRoundedRectangle (r, 3.0f, 0.8f);
            txt (g, juce::String (i + 1), r.getCentreX(), r.getY() + 14.0f, i == 0 ? text() : muted(), 10.0f, 1, 0.0f, false, true);
        }
        pill (g, { 814.0f, 662.0f, 64.0f, 20.0f }, "LOAD", false, 9.5f, true); pill (g, { 886.0f, 662.0f, 64.0f, 20.0f }, "SAVE", false, 9.5f, true);
        pill (g, { 814.0f, 690.0f, 64.0f, 20.0f }, "COPY", false, 9.5f, true); pill (g, { 886.0f, 690.0f, 64.0f, 20.0f }, "PASTE", false, 9.5f, true);
        pill (g, { 814.0f, 718.0f, 136.0f, 20.0f }, "FACTORY TABLES", false, 9.5f, true);
        g.endTransparencyLayer();
    }
    m2 (176.0f); m2 (360.0f); m2 (548.0f); m2 (956.0f);
}

// ------------------------------------------------------------------------------------------------ live drawing

void VatesPanel::paintOverChildren (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto areas = changeAreas();
    auto in = [&] (int i) { return clip.intersects (areas[i]); };
    const auto& r = st.routing;
    const int harm = snap.harmony;
    const int sel = proc.view.channel;
    const int eh = editHarmony();

    if (in (0))   // Inputs
    {
        for (int k = 0; k < 4; ++k)
        {
            pill (g, { kInPillX, kRows[k] - 10.0f, kInPillW, 20.0f }, inputText (r, k), true, 9.5f);
            drawLamp (g, kInLampX, kRows[k], snap.inActive[k], snap.inActive[k] ? 3.2f : 3.0f);
            drawLamp (g, kGateLampX, kRows[k], snap.gate[k], snap.gate[k] ? 3.2f : 3.0f);
        }
        txt (g, "CONTROL KEYS: " + controlText (r.control), 30.0f, 284.0f, muted(), 9.5f, 0, 1.2f, false, false, 170.0f);
    }

    if (in (1))   // Quantizer rows
    {
        g.setColour (gold().withAlpha (0.55f));
        g.drawRoundedRectangle (238.0f, kRows[sel] - 17.0f, 512.0f, 34.0f, 7.0f, 0.8f);
        for (int k = 0; k < 4; ++k)
        {
            const float y = kRows[k];
            const auto& c = st.work.cell[k][harm];
            const bool sounding = snap.outPitch[k] >= 0;
            drawLamp (g, kChLampX, y, sounding, sounding ? 3.2f : 3.0f);
            g.setColour (skirt()); g.fillEllipse (kChNumX - 10.0f, y - 10.0f, 20.0f, 20.0f);
            g.setColour (k == sel ? gold() : skirtLine()); g.drawEllipse (kChNumX - 10.0f, y - 10.0f, 20.0f, 20.0f, 1.0f);
            txt (g, juce::String (k + 1), kChNumX, y + 4.0f, on[k] ? text() : muted(), 11.0f, 1, 0.0f, true);
            strip (g, kStripX, y - 11.0f, kStripKey, 22.0f, vates::heardMask (c), sounding ? snap.outPitch[k] % 12 : -1);
            txt (g, sounding ? noteName (snap.outPitch[k]) : juce::String::fromUTF8 ("\xe2\x80\x93"), kNoteX, y + 5.0f,
                 sounding ? text() : muted(), 13.0f, 1, 0.5f, true, false, 34.0f);
            txt (g, minus (c.octave), kOctX, y + 4.0f, text(), 11.0f, 1, 0.5f, false, false, 28.0f);
            txt (g, juce::String ((int) c.root), kRootX, y + 4.0f, text(), 11.0f, 1, 0.5f, false, false, 28.0f);
            drawLamp (g, kTrigX, y, c.trig == vates::kTrigEvery, c.trig == vates::kTrigEvery ? 3.2f : 3.0f);
            drawLamp (g, kGateX, y, c.gate == vates::kGateHold, c.gate == vates::kGateHold ? 3.2f : 3.0f);
            txt (g, kTrspShort[c.trsp], kTrspX, y + 4.0f, c.trsp == vates::kTrspOff ? muted() : text(), 10.5f, 1, 1.0f, false, false, 34.0f);
            txt (g, c.group == 0 ? juce::String::fromUTF8 ("\xe2\x80\x93") : juce::String (kGroupLabels[c.group]), kGrpX, y + 4.0f,
                 c.group == 0 ? muted() : text(), 11.0f, 1, 0.0f, false, false, 24.0f);
        }
        txt (g, "SCALES OF HARMONY " + juce::String (harm + 1), kStripX, 284.0f, muted(), 9.5f, 0, 1.2f, false, false, 230.0f);
    }

    if (in (2))   // Outputs
        for (int k = 0; k < 4; ++k)
        {
            drawLamp (g, kOutLampX, kRows[k], on[k], on[k] ? 3.2f : 3.0f);
            pill (g, { kOutPillX, kRows[k] - 10.0f, kOutPillW, 20.0f }, "CH " + juce::String ((int) r.out[k]), true, 9.5f);
        }

    if (in (3))   // Harmony: the playing number lit, where it comes from, the transpose amount, edit harmony
    {
        for (int i = 0; i < 8; ++i)
        {
            const float a = juce::degreesToRadians (-135.0f + 270.0f * (float) i / 7.0f);
            const float x = kHarmX + kHarmNumR * std::sin (a), y = kHarmY - kHarmNumR * std::cos (a) + 4.0f;
            txt (g, juce::String (i + 1), x, y, i == harm ? lampText() : muted(), i == harm ? 11.0f : 10.5f, 1, 0.0f, i == harm);
        }
        pill (g, kHarmPill, ccText (r.harmonyCC), true, 9.5f);
        txt (g, minus (snap.transpose) + " ST", kTrspKX, 466.0f, muted(), 10.0f, 1, 1.0f, false, false, 84.0f);
        pill (g, kTrspPill, ccText (r.transposeCC), true, 9.5f);
        drawLamp (g, 206.0f, 516.5f, proc.view.follow, proc.view.follow ? 3.2f : 3.0f);
        txt (g, "FOLLOW", 214.0f, 520.0f, proc.view.follow ? text() : muted(), 10.0f, 0, 1.2f);
        for (int i = 0; i < 8; ++i)
        {
            const juce::Rectangle<float> c (30.0f + 31.0f * (float) i, kCellsY, 25.0f, 15.0f);
            const bool edited = i == eh, playing = i == harm;
            g.setColour (playing ? lampFill() : menu()); g.fillRoundedRectangle (c, 3.0f);
            g.setColour (edited ? text() : (playing ? lamp() : skirtLine())); g.drawRoundedRectangle (c, 3.0f, edited ? 1.1f : 0.8f);
            txt (g, juce::String (i + 1), c.getCentreX(), c.getY() + 11.0f, edited || playing ? text() : muted(), 10.0f, 1, 0.0f);
        }
    }

    if (in (4))   // Transpose line: solid when a channel uses it at this harmony, dotted otherwise; it hops over the Harmony line
    {
        bool used = false;
        for (int k = 0; k < 4; ++k) used |= st.work.cell[k][harm].trsp != vates::kTrspOff;
        juce::Path p;
        p.startNewSubPath (236.0f, 386.0f); p.lineTo (236.0f, 311.0f);
        p.addCentredArc (236.0f, 306.0f, 5.0f, 5.0f, 0.0f, juce::MathConstants<float>::pi, 0.0f);
        p.lineTo (236.0f, 292.0f);
        stroke (g, p, ! used);
        node (g, 236.0f, 386.0f); node (g, 236.0f, 292.0f);
    }

    if (in (5))   // Keyboard of the selected channel at the edit harmony
    {
        const auto& c = st.work.cell[sel][eh];
        const unsigned mask = vates::heardMask (c);
        const int playPc = (eh == harm && snap.outPitch[sel] >= 0) ? snap.outPitch[sel] % 12 : -1;
        txt (g, "CHANNEL " + juce::String (sel + 1) + juce::String::fromUTF8 (" \xc2\xb7 HARMONY ") + juce::String (eh + 1),
             324.0f, 340.0f, goldText(), 10.5f, 0, 1.3f, false, false, 164.0f);
        drawLamp (g, 498.0f, 336.5f, proc.view.allHarmonies, proc.view.allHarmonies ? 3.2f : 3.0f);
        txt (g, "ALL HARMONIES", 506.0f, 340.0f, proc.view.allHarmonies ? text() : muted(), 10.0f, 0, 1.1f);
        for (int i = 0; i < 7; ++i)
        {
            const int pc = kWhite[i];
            const bool lit = (mask >> pc) & 1u, pl = pc == playPc;
            const juce::Rectangle<float> k (kKbX + kKbW * (float) i + 1.0f, kKbY, kKbW - 2.0f, kKbH);
            if (pl) { g.setColour (lamp().withAlpha (0.3f)); g.drawRoundedRectangle (k.expanded (3.0f), 5.0f, 3.0f); }
            g.setColour (pl ? juce::Colour (0xFF2F6FC4) : (lit ? lampFill() : juce::Colour (0xFF1A191C)));
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (lit || pl ? lamp() : skirtLine());
            g.drawRoundedRectangle (k, 3.0f, pl ? 1.4f : 0.9f);
            txt (g, kNames[pc], k.getCentreX(), kKbY + kKbH - 9.0f, lit ? text() : muted(), 10.0f, 1, 0.0f, pl);
        }
        for (int i = 0; i < 5; ++i)
        {
            const int pc = kBlackPc[i];
            const bool lit = (mask >> pc) & 1u, pl = pc == playPc;
            const juce::Rectangle<float> k (kKbX + kKbW * (float) kBlackPos[i] - kBlackW * 0.5f, kKbY, kBlackW, kBlackH);
            g.setColour (pl ? juce::Colour (0xFF2F6FC4) : (lit ? lampFill() : juce::Colour (0xFF080809)));
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (lit || pl ? lamp() : skirtLine());
            g.drawRoundedRectangle (k, 3.0f, pl ? 1.4f : 0.9f);
        }
        for (int i = 0; i < 12; ++i)
        {
            const juce::Rectangle<float> rc (kRootCellX + 20.0f * (float) i, kRootCellY, 18.0f, 17.0f);
            const bool chosen = i == c.root;
            g.setColour (chosen ? lampFill() : menu()); g.fillRoundedRectangle (rc, 3.0f);
            g.setColour (chosen ? lamp() : skirtLine()); g.drawRoundedRectangle (rc, 3.0f, 0.8f);
            txt (g, juce::String (i), rc.getCentreX(), rc.getY() + 12.5f, chosen ? text() : muted(), 9.0f, 1, 0.0f);
        }
    }

    if (in (6))   // Edit rows
    {
        const auto& c = st.work.cell[sel][eh];
        for (int i = 0; i < 7; ++i) radio (g, kOctOptX + kOctStep * (float) i, kEditRowY[0], minus (i - 3), c.octave == i - 3, 10.0f);
        for (int i = 0; i < 2; ++i) radio (g, kTrigOpt[i], kEditRowY[1], kTrigLabels[i], c.trig == i);
        for (int i = 0; i < 2; ++i) radio (g, kGateOpt[i], kEditRowY[2], kGateLabels[i], c.gate == i);
        for (int i = 0; i < 4; ++i) radio (g, kTrspOpt[i], kEditRowY[3], kTrspLabels[i], c.trsp == i);
        for (int i = 0; i < 3; ++i) radio (g, kGroupOpt[i], kEditRowY[4], kGroupLabels[i], c.group == i);
        txt (g, "SETTINGS OF CHANNEL " + juce::String (sel + 1) + " AT HARMONY " + juce::String (eh + 1), 656.0f, 512.0f,
             muted(), 9.5f, 0, 1.1f, false, false, 300.0f);
    }

    if (in (7))   // Options
    {
        pill (g, { kOptPillX, kOptY[0] - 14.0f, kOptPillW, 20.0f }, kShareLabels[st.work.share], true, 9.5f);
        pill (g, { kOptPillX, kOptY[1] - 14.0f, kOptPillW, 20.0f }, kHoldLabels[st.work.hold], true, 9.5f);
        pill (g, { kOptPillX, kOptY[2] - 14.0f, kOptPillW, 20.0f }, controlText (r.control), true, 9.5f);
        pill (g, { kOptPillX, kOptY[3] - 14.0f, kOptPillW, 20.0f }, rangeText (r.ccLow, r.ccHigh), true, 9.5f);
    }
}

// ------------------------------------------------------------------------------------------------ clicks and menus

std::vector<VatesPanel::Hit> VatesPanel::hits() const
{
    std::vector<Hit> h;
    for (int k = 0; k < 4; ++k)
    {
        h.push_back ({ { kInPillX, kRows[k] - 10.0f, kInPillW, 20.0f }, kInputMenu, k, "input menu" });
        h.push_back ({ { 238.0f, kRows[k] - 16.0f, 512.0f, 32.0f }, kSelect, k, "channel row" });
        h.push_back ({ { 788.0f, kRows[k] - 9.0f, 54.0f, 18.0f }, kOutOn, k, "channel on" });
        h.push_back ({ { kOutPillX, kRows[k] - 10.0f, kOutPillW, 20.0f }, kOutMenu, k, "output menu" });
    }
    for (int i = 0; i < 8; ++i) h.push_back ({ { 30.0f + 31.0f * (float) i, kCellsY, 25.0f, 15.0f }, kEditHarmony, i, "edit harmony" });
    h.push_back ({ { 199.0f, 509.0f, 70.0f, 14.0f }, kFollow, 0, "follow" });
    h.push_back ({ kHarmPill, kHarmonySrc, 0, "harmony from" });
    h.push_back ({ kTrspPill, kTransposeSrc, 0, "transpose from" });
    for (int i = 0; i < 5; ++i)   // black keys first: they lie on top of the white ones
        h.push_back ({ { kKbX + kKbW * (float) kBlackPos[i] - kBlackW * 0.5f, kKbY, kBlackW, kBlackH }, kPiano, kBlackPc[i], "black key" });
    for (int i = 0; i < 7; ++i)
        h.push_back ({ { kKbX + kKbW * (float) i + 1.0f, kKbY, kKbW - 2.0f, kKbH }, kPiano, kWhite[i], "white key" });
    h.push_back ({ { 491.0f, 329.0f, 118.0f, 14.0f }, kAllHarm, 0, "all harmonies" });
    for (int i = 0; i < 12; ++i) h.push_back ({ { kRootCellX + 20.0f * (float) i, kRootCellY, 18.0f, 17.0f }, kRoot, i, "root" });
    for (int i = 0; i < 7; ++i) h.push_back ({ radioHit (kOctOptX + kOctStep * (float) i, kEditRowY[0], minus (i - 3), 10.0f).withWidth (28.0f), kOctave, i - 3, "octave" });
    for (int i = 0; i < 2; ++i) h.push_back ({ radioHit (kTrigOpt[i], kEditRowY[1], kTrigLabels[i]), kTrig, i, "trigger" });
    for (int i = 0; i < 2; ++i) h.push_back ({ radioHit (kGateOpt[i], kEditRowY[2], kGateLabels[i]), kGate, i, "gate" });
    for (int i = 0; i < 4; ++i) h.push_back ({ radioHit (kTrspOpt[i], kEditRowY[3], kTrspLabels[i]), kTrsp, i, "transpose" });
    for (int i = 0; i < 3; ++i) h.push_back ({ radioHit (kGroupOpt[i], kEditRowY[4], kGroupLabels[i]), kGroup, i, "group" });
    const Kind optK[4] = { kShare, kHold, kControl, kCcRange };
    for (int i = 0; i < 4; ++i) h.push_back ({ { kOptPillX, kOptY[i] - 14.0f, kOptPillW, 20.0f }, optK[i], 0, "option" });
    return h;
}

bool VatesPanel::click (float x, float y)
{
    for (const auto& h : hits())
        if (h.r.contains (x, y))
        {
            const int sel = proc.view.channel, eh = editHarmony();
            const bool all = proc.view.allHarmonies;
            switch (h.kind)
            {
                case kSelect: proc.view.channel = h.a; break;
                case kOutOn:
                {
                    auto* p = apvts.getParameter (VtParams::onIds[h.a]);
                    p->beginChangeGesture(); p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f); p->endChangeGesture();
                    break;
                }
                case kEditHarmony: proc.view.editHarmony = h.a; proc.view.follow = false; break;
                case kFollow: proc.view.follow = ! proc.view.follow; if (! proc.view.follow) proc.view.editHarmony = snap.harmony; break;
                case kAllHarm: proc.view.allHarmonies = ! proc.view.allHarmonies; break;
                case kPiano:  proc.editState ([&] (vates::State& s) { vates::edit::toggleNote (s.work, sel, eh, h.a, all); }); break;
                case kRoot:   proc.editState ([&] (vates::State& s) { vates::edit::setRoot (s.work, sel, eh, h.a, all); }); break;
                case kOctave: proc.editState ([&] (vates::State& s) { vates::edit::setOctave (s.work, sel, eh, h.a, all); }); break;
                case kTrig:   proc.editState ([&] (vates::State& s) { vates::edit::setTrig (s.work, sel, eh, h.a, all); }); break;
                case kGate:   proc.editState ([&] (vates::State& s) { vates::edit::setGate (s.work, sel, eh, h.a, all); }); break;
                case kTrsp:   proc.editState ([&] (vates::State& s) { vates::edit::setTrsp (s.work, sel, eh, h.a, all); }); break;
                case kGroup:  proc.editState ([&] (vates::State& s) { vates::edit::setGroup (s.work, sel, eh, h.a, all); }); break;
                default: showMenu (h); break;
            }
            timerCallback();
            return true;
        }
    return false;
}

void VatesPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;   // panel units (the panel is scaled by a transform)
    click (p.x, p.y);
}

juce::PopupMenu VatesPanel::buildMenu (Kind kind, int a) const
{
    juce::PopupMenu m;
    const auto& r = st.routing;
    auto ccMenu = [] (int current, int base) {
        juce::PopupMenu c;
        for (int i = 0; i < 32; ++i) c.addItem (base + i, "CC " + juce::String (i) + " (fine " + juce::String (i + 32) + ")", true, current == i);
        return c;
    };
    switch (kind)
    {
        case kInputMenu:
            m.addSectionHeader ("Input " + juce::String (a + 1));
            m.addItem (1, "Notes", true, r.source[a] == vates::kSrcNotes);
            m.addItem (2, "CC (14-bit pair)", true, r.source[a] == vates::kSrcCC);
            m.addItem (3, "Empty", true, r.source[a] == vates::kSrcEmpty);
            {
                juce::PopupMenu l;
                l.addItem (100, "Any", true, r.listen[a] == 0);
                for (int c = 1; c <= 16; ++c) l.addItem (100 + c, juce::String (c), true, r.listen[a] == c);
                m.addSubMenu ("Listen on MIDI channel", l);
            }
            m.addSubMenu ("CC number", ccMenu (r.cc[a], 200));
            break;
        case kOutMenu:
            m.addSectionHeader ("Output " + juce::String (a + 1) + ": MIDI channel");
            for (int c = 1; c <= 16; ++c) m.addItem (c, juce::String (c), true, r.out[a] == c);
            break;
        case kHarmonySrc:
        case kTransposeSrc:
        {
            const int cur = kind == kHarmonySrc ? r.harmonyCC : r.transposeCC;
            m.addSectionHeader (kind == kHarmonySrc ? "Harmony from" : "Transpose from (keys are added)");
            m.addItem (1, "Knob", true, cur < 0);
            m.addSubMenu ("CC", ccMenu (cur, 100));
            break;
        }
        case kShare:
            m.addSectionHeader ("Grouped channels share");
            m.addItem (1, "Scales", true, st.work.share == 0);
            m.addItem (2, "Scales and Edit settings", true, st.work.share == 1);
            m.addItem (3, "Everything (also microtuning and arpeggiator)", true, st.work.share == 2);
            break;
        case kHold:
            m.addSectionHeader ("Gate hold");
            m.addItem (1, "Track & Hold", true, st.work.hold == 0);
            m.addItem (2, "Sample & Hold", true, st.work.hold == 1);
            break;
        case kControl:
            m.addSectionHeader ("Control keys (gates, harmony, transpose)");
            m.addItem (100, "Off", true, r.control == 0);
            for (int c = 1; c <= 16; ++c) m.addItem (100 + c, "Channel " + juce::String (c), true, r.control == c);
            break;
        case kCcRange:
            m.addSectionHeader ("CC range");
            for (int i = 0; i < kNumCcRanges; ++i)
                m.addItem (i + 1, rangeText (kCcRanges[i].lo, kCcRanges[i].hi), true, r.ccLow == kCcRanges[i].lo && r.ccHigh == kCcRanges[i].hi);
            break;
        default: break;
    }
    return m;
}

void VatesPanel::applyMenu (Kind kind, int a, int id)
{
    if (id <= 0) return;
    proc.editState ([&] (vates::State& s) {
        auto& r = s.routing;
        switch (kind)
        {
            case kInputMenu:
                if (id >= 1 && id <= 3) r.source[a] = (uint8_t) (id - 1);
                else if (id >= 100 && id <= 116) r.listen[a] = (uint8_t) (id - 100);
                else if (id >= 200 && id < 232) r.cc[a] = (uint8_t) (id - 200);
                break;
            case kOutMenu: if (id >= 1 && id <= 16) r.out[a] = (uint8_t) id; break;
            case kHarmonySrc: r.harmonyCC = (int8_t) (id == 1 ? -1 : (id >= 100 && id < 132 ? id - 100 : r.harmonyCC)); break;
            case kTransposeSrc: r.transposeCC = (int8_t) (id == 1 ? -1 : (id >= 100 && id < 132 ? id - 100 : r.transposeCC)); break;
            case kShare: vates::edit::setShare (s.work, id - 1); break;
            case kHold: vates::edit::setHold (s.work, id - 1); break;
            case kControl: if (id >= 100 && id <= 116) r.control = (uint8_t) (id - 100); break;
            case kCcRange: if (id >= 1 && id <= kNumCcRanges) { r.ccLow = (uint8_t) kCcRanges[id - 1].lo; r.ccHigh = (uint8_t) kCcRanges[id - 1].hi; } break;
            default: break;
        }
    });
    timerCallback();
}

void VatesPanel::showMenu (const Hit& h)
{
    auto m = buildMenu (h.kind, h.a);
    const auto area = localAreaToGlobal (h.r.getSmallestIntegerContainer());
    juce::Component::SafePointer<VatesPanel> safe (this);
    const Kind kind = h.kind; const int a = h.a;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (nullptr),
                     [safe, kind, a] (int id) { if (safe != nullptr) safe->applyMenu (kind, a, id); });
}

// ================================================================================================ editor

VatesAudioProcessorEditor::VatesAudioProcessorEditor (VatesAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, VatesPanel::W, VatesPanel::H);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.view.zoom);
}

void VatesAudioProcessorEditor::applyZoom (int z)
{
    proc.view.zoom = juce::jlimit (0, VatesAudioProcessor::kNumZooms - 1, z);
    const float s = VatesAudioProcessor::kZooms[proc.view.zoom];
    panel.getZoomMenu().setSelectedId (proc.view.zoom + 1, juce::dontSendNotification);
    setSize (juce::roundToInt ((float) VatesPanel::W * s), juce::roundToInt ((float) VatesPanel::H * s));
}

void VatesAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (VtStyle::window()); }

void VatesAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) VatesPanel::W;
    panel.setTransform (juce::AffineTransform::scale (s));
}
