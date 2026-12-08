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

    // ---------------------------------------------------------------------------------------------- milestone 2
    const char* const kArpLabels[5] = { "UP", "DOWN", "PENDULUM", "SPIRAL", "RANDOM" };
    const float kArpModeX[5] = { 30.0f, 30.0f, 30.0f, 110.0f, 110.0f }, kArpModeY[5] = { 634.0f, 652.0f, 670.0f, 634.0f, 652.0f };
    const char* const kMidiLabels[4] = { "OFF", "SCALE FROM MIDI", "NOTES", "NOTES + QUANTIZE" };
    const char* const kInterLabels[3] = { "NONE", "NORMALISE", "SHIFT" };
    const float kInterX[3] = { 398.0f, 398.0f, 458.0f }, kInterY[3] = { 714.0f, 732.0f, 714.0f };
    const juce::Rectangle<float> kClockPill { 82.0f, 714.0f, 92.0f, 20.0f }, kClearPill { 304.0f, 680.0f, 56.0f, 20.0f };
    const juce::Rectangle<float> kLoadPill { 814.0f, 662.0f, 64.0f, 20.0f }, kSavePill { 886.0f, 662.0f, 64.0f, 20.0f },
                                 kCopyPill { 814.0f, 690.0f, 64.0f, 20.0f }, kPastePill { 886.0f, 690.0f, 64.0f, 20.0f },
                                 kFactoryPill { 814.0f, 718.0f, 136.0f, 20.0f };
    constexpr float kMicroX = 214.0f, kMicroY = 600.0f, kMicroKey = 12.5f, kCentsX = 252.0f, kCentsY = 690.0f;
    juce::Rectangle<float> slotCell (int i) { return { 814.0f + (float) (i % 5) * 28.0f, 604.0f + (float) (i / 5) * 26.0f, 24.0f, 20.0f }; }
    const int kSeeds = 32;

    juce::String cents (int c) { return minus (c) + juce::String::fromUTF8 (" \xc2\xa2"); }
    juce::String bendText (int i) { return vates::kBendRanges[i] == 0 ? juce::String ("OFF") : juce::String (vates::kBendRanges[i]) + " ST"; }
    juce::String clockText (int i) { return VtParams::clockNames[juce::jlimit (0, vates::kNumClocks - 1, i)].toUpperCase(); }
    juce::String bendCaption (int i)
    {
        return vates::kBendRanges[i] == 0 ? juce::String ("PITCH BEND OFF")
                                          : "PITCH BEND " + juce::String::fromUTF8 ("\xc2\xb1") + juce::String (vates::kBendRanges[i]) + " ST";
    }
    juce::String arpHint (bool arp, int mode, int clock)
    {
        if (mode == vates::kMidiNotes) return "NOT IN MIDI NOTES MODE";
        if (! arp) return "OFF: IT QUANTIZES";
        return clock == 0 ? "EACH INPUT NOTE IS A STEP" : "STEPS WHILE LOGIC PLAYS";
    }
    juce::String microHint (int bendRange, int mode)
    {
        if (mode == vates::kMidiNotes) return "NOT IN MIDI NOTES MODE";
        if (vates::kBendRanges[bendRange] == 0) return "BEND RANGE IS OFF";
        return "SENT AS PITCH BEND";
    }
    juce::String midiHint (const vates::Slot& w, int k, int gate)
    {
        const int m = w.midiMode[k];
        if (m == vates::kMidiScale) return "MIDI CH " + juce::String (k + 1) + " SETS THE SCALE";
        if (m != vates::kMidiOff) return "PLAYS MIDI CH " + juce::String (k + 1);
        if (k == 0) return "CHANNEL 1: NO INTERACTION";
        if (w.interaction[k] == vates::kInterShift) return gate == vates::kGateHold ? "SHIFTS ON GATE 1" : "SHIFT NEEDS GATE: HOLD";
        if (w.interaction[k] == vates::kInterNormalise) return "FOLLOWS WHEN SILENT";
        return "MIDI CH 1-4 = CHANNELS 1-4";
    }
    juce::String upper (const char* t) { return juce::String (t).toUpperCase(); }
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
    a.add ({ 916, 100, 46, 164 });    // the pitch bend (cents) of the sounding notes
    return a;
}

juce::Array<juce::Rectangle<int>> VatesPanel::changeAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 52, 94, 154, 200 });     // 0 inputs: pills, lamps, caption
    a.add ({ 230, 94, 532, 200 });    // 1 quantizer rows and caption
    a.add ({ 786, 94, 176, 200 });    // 2 outputs, bend and its caption
    a.add ({ 18, 330, 272, 216 });    // 3 harmony: numbers, value, pills, edit harmony
    a.add ({ 226, 286, 30, 108 });    // 4 the transpose flow line (dotted while no channel uses it)
    a.add ({ 310, 326, 312, 162 });   // 5 keyboard, caption, root
    a.add ({ 642, 334, 320, 210 });   // 6 edit rows and caption
    a.add ({ 684, 580, 92, 164 });    // 7 options pills
    a.add ({ 18, 574, 164, 210 });    // 8 arpeggiator
    a.add ({ 202, 574, 164, 210 });   // 9 microtuning
    a.add ({ 386, 574, 168, 210 });   // 10 MIDI
    a.add ({ 802, 574, 160, 210 });   // 11 slots
    return a;
}

juce::Rectangle<int> VatesPanel::changeBounds()
{
    juce::Rectangle<int> u;
    for (const auto& a : changeAreas()) u = u.isEmpty() ? a : u.getUnion (a);
    return u;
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
    // milestone 2
    for (int k = 1; k <= 4; ++k)
    {
        v.push_back ({ "MIDI CH " + juce::String (k), 9.5f, 1.2f, false, kInPillW - 22.0f, "input menu (MIDI mode)" });
        v.push_back ({ "ARP ON CHANNEL " + juce::String (k), 10.0f, 1.2f, false, 140.0f, "arp on" });
        v.push_back ({ "MODE " + juce::String::fromUTF8 ("\xc2\xb7") + " CHANNEL " + juce::String (k), 10.5f, 1.3f, false, 150.0f, "midi caption" });
        for (int h = 1; h <= 8; ++h)
            v.push_back ({ "CHANNEL " + juce::String (k) + juce::String::fromUTF8 (" \xc2\xb7 HARMONY ") + juce::String (h), 10.0f, 1.2f, false, 146.0f, "microtuning caption" });
    }
    for (int i = 0; i < vates::kNumClocks; ++i) v.push_back ({ clockText (i), 9.5f, 1.2f, false, kClockPill.getWidth() - 22.0f, "clock" });
    for (int c = -50; c <= 50; ++c) { v.push_back ({ cents (c), 10.0f, 0.5f, false, 60.0f, "cents" }); v.push_back ({ cents (c), 10.5f, 0.5f, false, 50.0f, "bend column" }); }
    for (int i = 0; i < vates::kNumBendRanges; ++i)
    {
        v.push_back ({ bendText (i), 9.5f, 1.2f, false, kOptPillW - 22.0f, "bend range" });
        v.push_back ({ bendCaption (i), 9.5f, 1.2f, false, 160.0f, "bend caption" });
        for (int m = 0; m < 4; ++m) v.push_back ({ microHint (i, m), 9.0f, 1.1f, false, 146.0f, "microtuning hint" });
    }
    for (int sd : { 1, 32, 999, 9999 }) v.push_back ({ juce::String (sd), 9.5f, 1.2f, false, kOptPillW - 22.0f, "seed" });
    for (int a = 0; a < 2; ++a) for (int m = 0; m < 4; ++m) for (int c = 0; c < 2; ++c)
        v.push_back ({ arpHint (a == 1, m, c), 9.0f, 1.1f, false, 150.0f, "arpeggiator hint" });
    for (int p = 0; p < 12; ++p) v.push_back ({ juce::String ("NOTE ") + kNames[p], 10.5f, 1.2f, false, 80.0f, "microtuning note" });
    {
        vates::Slot w;
        for (int k = 0; k < 4; ++k)
            for (int m = 0; m < 4; ++m)
                for (int in = 0; in < 3; ++in)
                    for (int g = 0; g < 3; ++g)
                    {
                        w.midiMode[k] = (uint8_t) m; w.interaction[k] = (uint8_t) in;
                        v.push_back ({ midiHint (w, k, g), 9.0f, 1.1f, false, 150.0f, "midi hint" });
                    }
    }
    for (int i = 1; i <= 10; ++i) v.push_back ({ "SLOT " + juce::String (i), 13.0f, 1.5f, true, 80.0f, "slot" });
    for (auto* t : { "SAVED", "CHANGED" }) v.push_back ({ t, 9.5f, 1.2f, false, 56.0f, "slot status" });
    for (int i = 0; i < vates::kSlots; ++i) v.push_back ({ upper (vates::factoryName (i)), 9.0f, 0.8f, false, 136.0f, "slot name" });
    v.push_back ({ "YOUR OWN", 9.0f, 0.8f, false, 136.0f, "slot name" });
    for (int i = 1; i <= 10; ++i) for (auto* t : { "LOAD ", "SAVE " }) v.push_back ({ t + juce::String (i), 9.5f, 1.2f, false, 54.0f, "load / save" });
    for (int i = 1; i <= 8; ++i) for (auto* t : { "COPY H", "PASTE H" }) v.push_back ({ t + juce::String (i), 9.5f, 1.2f, false, 54.0f, "copy / paste" });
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

    centsKnob.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    centsKnob.setVelocityBasedMode (false);
    centsKnob.setMouseDragSensitivity (180);
    centsKnob.setRange (-50.0, 50.0, 1.0);
    centsKnob.setDoubleClickReturnValue (true, 0.0);
    centsKnob.setBounds ((int) kCentsX - 20, (int) kCentsY - 20, 40, 40);
    centsKnob.onValueChange = [this] { if (! settingKnob) editCents (juce::roundToInt (centsKnob.getValue())); };
    addAndMakeVisible (centsKnob);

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
int VatesPanel::slotTarget() const { return proc.view.slotTarget >= 0 ? proc.view.slotTarget : st.current; }

void VatesPanel::editCents (int c)
{
    const int sel = proc.view.channel, eh = editHarmony(), pc = proc.view.microNote;
    const bool all = proc.view.allHarmonies;
    proc.editState ([&] (vates::State& s) { vates::edit::setMicro (s.work, sel, eh, pc, c, all); });
}

void VatesPanel::timerCallback()
{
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
    for (int k = 0; k < 4; ++k)
    {
        const int c = juce::roundToInt (apvts.getRawParameterValue (VtParams::clockIds[k])->load());
        if (c != lastClock[k]) { lastClock[k] = c; settingsChanged = true; }
    }
    if (v.microNote != shownView.microNote || v.slotTarget != shownView.slotTarget) { shownView = v; settingsChanged = true; }

    // A control that does nothing at the moment is dimmed
    bool trspUsed = false;
    for (int k = 0; k < 4; ++k) trspUsed |= st.work.cell[k][snap.harmony].trsp != vates::kTrspOff;
    transposeKnob->setAlpha (trspUsed && st.routing.transposeCC < 0 ? 1.0f : dimAlpha);
    harmonyKnob->setAlpha (st.routing.harmonyCC < 0 ? 1.0f : dimAlpha);
    {
        const int sel = proc.view.channel;
        const auto& cell = st.work.cell[sel][editHarmony()];
        const bool tunes = vates::kBendRanges[st.routing.bendRange] > 0 && st.work.midiMode[sel] != vates::kMidiNotes;
        centsKnob.setAlpha (tunes ? 1.0f : dimAlpha);
        const int want = cell.micro[juce::jlimit (0, 11, proc.view.microNote)];
        if (juce::roundToInt (centsKnob.getValue()) != want && ! centsKnob.isMouseButtonDown())
        {
            settingKnob = true;
            centsKnob.setValue (want, juce::dontSendNotification);
            settingKnob = false;
        }
    }

    if (displayChanged && (snap.harmony != shownSnap.harmony || snap.transpose != shownSnap.transpose
                           || snap.harmonyFrom != shownSnap.harmonyFrom)) settingsChanged = true;
    if (settingsChanged) { repaint (changeBounds()); shownSnap = snap; return; }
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
    txt (g, "ARP", kArpX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);

    // ---- Outputs
    txt (g, "ON", kOutLampX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    txt (g, "MIDI", kOutPillX + kOutPillW * 0.5f, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    txt (g, "BEND", kBendX, 84.0f, goldText(), 10.5f, 1, 1.3f, false, true);
    for (int k = 0; k < 4; ++k) txt (g, "OUT " + juce::String (k + 1), 806.0f, kRows[k] + 4.0f, text(), 10.5f, 0, 1.1f, true, true);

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
    txt (g, "RESET: RESTARTS AN ARPEGGIATOR", 656.0f, 528.0f, muted(), 9.5f, 0, 1.1f, false, true);

    // ---- Options
    const char* optT[6] = { "GROUPS SHARE", "HOLD", "CONTROL KEYS", "CC RANGE", "BEND RANGE", "ARP SEED" };
    for (int i = 0; i < 6; ++i) txt (g, optT[i], 586.0f, kOptY[i], goldText(), 10.5f, 0, 1.3f, false, true);

    // ---- Arpeggiator
    txt (g, "MODE", 30.0f, 614.0f, goldText(), 10.5f, 0, 1.3f, false, true);
    txt (g, "SPREAD", 30.0f, 698.0f, goldText(), 10.5f, 0, 1.3f, false, true);
    txt (g, "CLOCK", 30.0f, 728.0f, goldText(), 10.5f, 0, 1.3f, false, true);

    // ---- Microtuning: the cents knob's arc
    arc (g, kCentsX, kCentsY, 22.0f);
    txt (g, "CENTS", kCentsX, 728.0f, text(), 10.5f, 1, 1.2f, false, true);

    // ---- MIDI (Expand)
    txt (g, "INTERACTION", 398.0f, 694.0f, goldText(), 10.5f, 0, 1.3f, false, true);
}

// ------------------------------------------------------------------------------------------------ live drawing

void VatesPanel::paintOverChildren (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const auto areas = changeAreas();
    auto in = [&] (int i) { return clip.intersects (areas[i]) && g.clipRegionIntersects (areas[i]); };
    const auto& r = st.routing;
    const int harm = snap.harmony;
    const int sel = proc.view.channel;
    const int eh = editHarmony();

    if (in (0))   // Inputs
    {
        for (int k = 0; k < 4; ++k)
        {
            const bool midiIn = st.work.midiMode[k] == vates::kMidiNotes || st.work.midiMode[k] == vates::kMidiNotesQuantize;
            pill (g, { kInPillX, kRows[k] - 10.0f, kInPillW, 20.0f }, midiIn ? "MIDI CH " + juce::String (k + 1) : inputText (r, k), true, 9.5f);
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
            drawLamp (g, kGateX, y, c.gate != vates::kGateOff, c.gate != vates::kGateOff ? 3.2f : 3.0f);
            drawLamp (g, kArpX, y, st.work.arp[k], st.work.arp[k] ? 3.2f : 3.0f);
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
            const bool bends = vates::kBendRanges[r.bendRange] > 0;
            const int ct = snap.outPitch[k] >= 0 ? snap.outCents[k] : 0;
            if (bends) txt (g, cents (ct), kBendX, kRows[k] + 4.0f, ct != 0 ? text() : muted(), 10.5f, 1, 0.5f, false, false, 50.0f);
            else txt (g, cents (0), kBendX, kRows[k] + 4.0f, muted().withMultipliedAlpha (dimAlpha), 10.5f, 1, 0.5f, false, false, 50.0f);
        }
    if (in (2)) txt (g, bendCaption (r.bendRange), 794.0f, 284.0f, muted(), 9.5f, 0, 1.2f, false, false, 160.0f);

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
        const bool kbDim = st.work.midiMode[sel] == vates::kMidiNotes;   // no scale in MIDI to note
        const unsigned mask = vates::heardMask (c);
        const int playPc = (eh == harm && snap.outPitch[sel] >= 0) ? snap.outPitch[sel] % 12 : -1;
        txt (g, "CHANNEL " + juce::String (sel + 1) + juce::String::fromUTF8 (" \xc2\xb7 HARMONY ") + juce::String (eh + 1),
             324.0f, 340.0f, goldText(), 10.5f, 0, 1.3f, false, false, 164.0f);
        drawLamp (g, 498.0f, 336.5f, proc.view.allHarmonies, proc.view.allHarmonies ? 3.2f : 3.0f);
        txt (g, "ALL HARMONIES", 506.0f, 340.0f, proc.view.allHarmonies ? text() : muted(), 10.0f, 0, 1.1f);
        juce::Graphics::ScopedSaveState kbState (g);
        if (kbDim) { g.reduceClipRegion (juce::Rectangle<int> (320, 344, 290, 142)); g.beginTransparencyLayer (dimAlpha); }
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
        if (kbDim) g.endTransparencyLayer();
    }

    if (in (6))   // Edit rows
    {
        const auto& c = st.work.cell[sel][eh];
        for (int i = 0; i < 7; ++i) radio (g, kOctOptX + kOctStep * (float) i, kEditRowY[0], minus (i - 3), c.octave == i - 3, 10.0f);
        for (int i = 0; i < 2; ++i) radio (g, kTrigOpt[i], kEditRowY[1], kTrigLabels[i], c.trig == i);
        for (int i = 0; i < 3; ++i)
        {
            const bool dimReset = i == 2 && ! (st.work.arp[sel] && st.work.midiMode[sel] != vates::kMidiNotes);
            juce::Graphics::ScopedSaveState ss (g);
            if (dimReset) { g.reduceClipRegion (radioHit (kGateOpt[i], kEditRowY[2], kGateLabels[i]).expanded (3.0f).getSmallestIntegerContainer()); g.beginTransparencyLayer (dimAlpha); }
            radio (g, kGateOpt[i], kEditRowY[2], kGateLabels[i], c.gate == i);
            if (dimReset) g.endTransparencyLayer();
        }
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
        pill (g, { kOptPillX, kOptY[4] - 14.0f, kOptPillW, 20.0f }, bendText (r.bendRange), true, 9.5f);
        pill (g, { kOptPillX, kOptY[5] - 14.0f, kOptPillW, 20.0f }, juce::String ((int) r.seed), true, 9.5f);
    }

    const auto& w = st.work;
    const auto& sc = w.cell[sel][eh];
    const bool notesMode = w.midiMode[sel] == vates::kMidiNotes;
    auto dimmed = [&] (bool d, juce::Rectangle<float> area, const std::function<void()>& f) {
        if (! d) { f(); return; }
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (area.getSmallestIntegerContainer());
        g.beginTransparencyLayer (dimAlpha);
        f();
        g.endTransparencyLayer();
    };

    if (in (8))   // Arpeggiator of the selected channel (mode and spread at the edit harmony)
    {
        const bool arp = w.arp[sel];
        const int clock = juce::roundToInt (apvts.getRawParameterValue (VtParams::clockIds[sel])->load());
        dimmed (notesMode, { 20, 578, 160, 18 }, [&] { radio (g, 30.0f, 590.0f, "ARP ON CHANNEL " + juce::String (sel + 1), arp, 10.0f); });
        dimmed (! arp || notesMode, { 20, 620, 160, 118 }, [&] {
            for (int i = 0; i < 5; ++i) radio (g, kArpModeX[i], kArpModeY[i], kArpLabels[i], sc.arpMode == i, 10.0f);
            for (int i = 0; i < 4; ++i) radio (g, 90.0f + 24.0f * (float) i, 698.0f, juce::String (i + 1), sc.arpSpread == i + 1, 10.0f);
            pill (g, kClockPill, clockText (clock), true, 9.5f);
        });
        txt (g, arpHint (arp, w.midiMode[sel], clock), 30.0f, 760.0f, muted(), 9.0f, 0, 1.1f, false, false, 150.0f);
    }

    if (in (9))   // Microtuning: the 12 notes (lit = in the scale, bright = the note the knob tunes, a dot = tuned)
    {
        const bool tunes = vates::kBendRanges[r.bendRange] > 0 && ! notesMode;
        const int mn = juce::jlimit (0, 11, proc.view.microNote);
        txt (g, "CHANNEL " + juce::String (sel + 1) + juce::String::fromUTF8 (" \xc2\xb7 HARMONY ") + juce::String (eh + 1),
             kMicroX, 588.0f, goldText(), 10.0f, 0, 1.2f, false, false, 146.0f);
        dimmed (! tunes, { 206, 596, 160, 156 }, [&] {
            strip (g, kMicroX, kMicroY, kMicroKey, 24.0f, vates::heardMask (sc), mn);
            for (int i = 0; i < 12; ++i)
                if (sc.micro[i] != 0)
                {
                    g.setColour (muted());
                    g.fillEllipse (kMicroX + kMicroKey * ((float) i + 0.5f) - 1.4f, kMicroY + 27.5f, 2.8f, 2.8f);
                }
            txt (g, juce::String ("NOTE ") + kNames[mn], kMicroX, 646.0f, text(), 10.5f, 0, 1.2f, false, false, 80.0f);
            txt (g, cents (sc.micro[mn]), kCentsX, 744.0f, sc.micro[mn] != 0 ? text() : muted(), 10.0f, 1, 0.5f, false, false, 60.0f);
            pill (g, kClearPill, "CLEAR", false, 9.5f);
        });
        txt (g, microHint (r.bendRange, w.midiMode[sel]), kMicroX, 762.0f, muted(), 9.0f, 0, 1.1f, false, false, 146.0f);
    }

    if (in (10))  // MIDI (Expand) of the selected channel
    {
        txt (g, "MODE " + juce::String::fromUTF8 ("\xc2\xb7") + " CHANNEL " + juce::String (sel + 1), 398.0f, 590.0f, goldText(), 10.5f, 0, 1.3f, false, false, 150.0f);
        for (int i = 0; i < 4; ++i) radio (g, 398.0f, 612.0f + 18.0f * (float) i, kMidiLabels[i], w.midiMode[sel] == i, 10.0f);
        dimmed (sel == 0, { 390, 700, 160, 40 }, [&] { for (int i = 0; i < 3; ++i) radio (g, kInterX[i], kInterY[i], kInterLabels[i], w.interaction[sel] == i, 10.0f); });
        txt (g, midiHint (w, sel, sc.gate), 398.0f, 760.0f, muted(), 9.0f, 0, 1.1f, false, false, 150.0f);
    }

    if (in (11))  // Slots: the current slot filled, the one Load and Save act on outlined
    {
        const int cur = st.current, tgt = slotTarget();
        const bool saved = vates::edit::matchesSlot (st, cur);
        txt (g, "SLOT " + juce::String (cur + 1), 814.0f, 592.0f, text(), 13.0f, 0, 1.5f, true, false, 80.0f);
        txt (g, saved ? "SAVED" : "CHANGED", 950.0f, 592.0f, muted(), 9.5f, 2, 1.2f, false, false, 56.0f);
        for (int i = 0; i < 10; ++i)
        {
            const auto rc = slotCell (i);
            g.setColour (i == cur ? lampFill() : menu()); g.fillRoundedRectangle (rc, 3.0f);
            g.setColour (i == cur ? lamp() : (i == tgt ? text() : skirtLine())); g.drawRoundedRectangle (rc, 3.0f, i == tgt ? 1.2f : 0.8f);
            txt (g, juce::String (i + 1), rc.getCentreX(), rc.getY() + 14.0f, i == cur || i == tgt ? text() : muted(), 10.0f, 1, 0.0f);
        }
        pill (g, kLoadPill, "LOAD " + juce::String (tgt + 1), false, 9.5f);
        pill (g, kSavePill, "SAVE " + juce::String (tgt + 1), false, 9.5f);
        pill (g, kCopyPill, "COPY H" + juce::String (eh + 1), false, 9.5f);
        dimmed (! haveClip, kPastePill.expanded (2.0f), [&] { pill (g, kPastePill, "PASTE H" + juce::String (eh + 1), false, 9.5f); });
        pill (g, kFactoryPill, "FACTORY TABLES", false, 9.5f);
        const bool factory = vates::edit::sameSlot (vates::factorySlot (tgt), st.slots[tgt]);
        txt (g, factory ? upper (vates::factoryName (tgt)) : juce::String ("YOUR OWN"), 814.0f, 756.0f, muted(), 9.0f, 0, 0.8f, false, false, 136.0f);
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
    for (int i = 0; i < 3; ++i) h.push_back ({ radioHit (kGateOpt[i], kEditRowY[2], kGateLabels[i]), kGate, i, "gate" });
    for (int i = 0; i < 4; ++i) h.push_back ({ radioHit (kTrspOpt[i], kEditRowY[3], kTrspLabels[i]), kTrsp, i, "transpose" });
    for (int i = 0; i < 3; ++i) h.push_back ({ radioHit (kGroupOpt[i], kEditRowY[4], kGroupLabels[i]), kGroup, i, "group" });
    const Kind optK[4] = { kShare, kHold, kControl, kCcRange };
    for (int i = 0; i < 4; ++i) h.push_back ({ { kOptPillX, kOptY[i] - 14.0f, kOptPillW, 20.0f }, optK[i], 0, "option" });
    // milestone 2
    h.push_back ({ { kOptPillX, kOptY[4] - 14.0f, kOptPillW, 20.0f }, kBendRange, 0, "bend range" });
    h.push_back ({ { kOptPillX, kOptY[5] - 14.0f, kOptPillW, 20.0f }, kSeed, 0, "arp seed" });
    h.push_back ({ radioHit (30.0f, 590.0f, "ARP ON CHANNEL 4", 10.0f), kArpOn, 0, "arp on" });
    for (int i = 0; i < 5; ++i) h.push_back ({ radioHit (kArpModeX[i], kArpModeY[i], kArpLabels[i], 10.0f), kArpMode, i, "arp mode" });
    for (int i = 0; i < 4; ++i) h.push_back ({ radioHit (90.0f + 24.0f * (float) i, 698.0f, juce::String (i + 1), 10.0f), kSpread, i + 1, "spread" });
    h.push_back ({ kClockPill, kClock, 0, "clock" });
    for (int i = 0; i < 12; ++i) h.push_back ({ { kMicroX + kMicroKey * (float) i, kMicroY, kMicroKey, 24.0f }, kMicroNote, i, "microtuning note" });
    h.push_back ({ kClearPill, kMicroClear, 0, "clear tuning" });
    for (int i = 0; i < 4; ++i) h.push_back ({ radioHit (398.0f, 612.0f + 18.0f * (float) i, kMidiLabels[i], 10.0f), kMidiMode, i, "midi mode" });
    for (int i = 0; i < 3; ++i) h.push_back ({ radioHit (kInterX[i], kInterY[i], kInterLabels[i], 10.0f), kInter, i, "interaction" });
    for (int i = 0; i < 10; ++i) h.push_back ({ slotCell (i), kSlotCell, i, "slot" });
    h.push_back ({ kLoadPill, kSlotLoad, 0, "load" });
    h.push_back ({ kSavePill, kSlotSave, 0, "save" });
    h.push_back ({ kCopyPill, kCopy, 0, "copy" });
    h.push_back ({ kPastePill, kPaste, 0, "paste" });
    h.push_back ({ kFactoryPill, kFactory, 0, "factory tables" });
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
                case kArpOn:  proc.editState ([&] (vates::State& s) { vates::edit::setArp (s.work, sel, ! s.work.arp[sel]); }); break;
                case kArpMode: proc.editState ([&] (vates::State& s) { vates::edit::setArpMode (s.work, sel, eh, h.a, all); }); break;
                case kSpread: proc.editState ([&] (vates::State& s) { vates::edit::setSpread (s.work, sel, eh, h.a, all); }); break;
                case kMicroNote: proc.view.microNote = h.a; break;
                case kMicroClear: proc.editState ([&] (vates::State& s) { vates::edit::clearMicro (s.work, sel, eh, all); }); break;
                case kMidiMode: proc.editState ([&] (vates::State& s) { vates::edit::setMidiMode (s.work, sel, h.a); }); break;
                case kInter:  proc.editState ([&] (vates::State& s) { vates::edit::setInteraction (s.work, sel, h.a); }); break;
                case kSlotCell: proc.view.slotTarget = h.a; break;
                case kCopy:   for (int k = 0; k < vates::kChannels; ++k) clip[k] = st.work.cell[k][eh];
                              haveClip = true; repaint (changeAreas()[11]); break;
                case kPaste:  if (haveClip) proc.editState ([&] (vates::State& s) { vates::edit::pasteHarmony (s.work, eh, clip, all); }); break;
                default: showMenu (h); break;   // menus, and Load / Save / Factory tables (they ask first)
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
        case kBendRange:
            m.addSectionHeader ("Pitch bend range of the instrument (microtuning)");
            for (int i = 0; i < vates::kNumBendRanges; ++i)
                m.addItem (i + 1, vates::kBendRanges[i] == 0 ? juce::String ("Off (no pitch bend, no microtuning)") : juce::String (vates::kBendRanges[i]) + " semitones",
                           true, r.bendRange == i);
            break;
        case kSeed:
            m.addSectionHeader ("Random arpeggiator seed");
            for (int i = 1; i <= kSeeds; ++i) m.addItem (i, juce::String (i), true, r.seed == i);
            break;
        case kClock:
        {
            const int cur = juce::roundToInt (apvts.getRawParameterValue (VtParams::clockIds[proc.view.channel])->load());
            m.addSectionHeader ("Channel " + juce::String (proc.view.channel + 1) + " arpeggiator clock");
            for (int i = 0; i < vates::kNumClocks; ++i)
                m.addItem (i + 1, i == 0 ? juce::String ("In notes (each input note is a step)") : VtParams::clockNames[i] + " (Logic's tempo)", true, cur == i);
            break;
        }
        case kSlotLoad:
            m.addSectionHeader ("Slot " + juce::String (slotTarget() + 1));
            m.addItem (1, "Load slot " + juce::String (slotTarget() + 1) + " (replaces what plays now)");
            break;
        case kSlotSave:
            m.addSectionHeader ("Slot " + juce::String (slotTarget() + 1));
            m.addItem (1, "Save what plays into slot " + juce::String (slotTarget() + 1) + " (replaces the slot)");
            break;
        case kFactory:
            m.addSectionHeader ("Factory tables");
            m.addItem (1, "Put the 10 factory tables back into the slots (what plays now stays)");
            break;
        default: break;
    }
    return m;
}

void VatesPanel::applyMenu (Kind kind, int a, int id)
{
    if (id <= 0) return;
    // the ones that are not stored settings
    switch (kind)
    {
        case kClock:
            if (id >= 1 && id <= vates::kNumClocks)
                if (auto* p = apvts.getParameter (VtParams::clockIds[proc.view.channel]))
                {
                    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) (id - 1))); p->endChangeGesture();
                }
            timerCallback();
            return;
        case kSlotLoad: proc.loadSlot (slotTarget()); proc.view.slotTarget = -1; timerCallback(); return;
        case kSlotSave: proc.saveSlot (slotTarget()); proc.view.slotTarget = -1; timerCallback(); return;
        case kFactory: proc.editState ([] (vates::State& s) { vates::edit::factoryReset (s); }); timerCallback(); return;
        default: break;
    }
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
            case kBendRange: if (id >= 1 && id <= vates::kNumBendRanges) r.bendRange = (uint8_t) (id - 1); break;
            case kSeed: if (id >= 1 && id <= kSeeds) r.seed = (uint16_t) id; break;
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
