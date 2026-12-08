// VatesCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check
// fails.
//
//   1. The control list is exactly what every earlier version shipped (ids, order, ranges, defaults, menu lists):
//      golden files layout-<version>.txt. Projects saved by every earlier version (state-<version>.xml, every control
//      and the stored settings away from their defaults) load unchanged; junk is ignored.
//   2. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail.
//   3. The MIDI path: the first-load chord, channel / velocity / sample position, everything else passed on unchanged
//      and in order.
//   4. Automation: moving every control through every value, with and without held keys, leaves nothing sounding.
//   5. Stop, relocate, cycle, tempo changes, bypass, reset / releaseResources / prepareToPlay (also a new sample rate),
//      All Notes Off, Harmony changes, changing a note's scale, octave, channel while it sounds, and removing the plugin
//      while notes sound.
//   6. Stuck-note fuzz through the real plugin (random keys, controls, settings, transport, bypass, block sizes 0 to
//      8192, sample rates 44.1 to 96 kHz). MIDI traffic and the time per block stay within the stated limits.
//   7. The panel: opens at each zoom, the title stays inside its ornaments (also in the drawn pixels) at 75, 100, 125,
//      150 and 200 %, every text fits its room and touches no other, no two controls overlap, the fixed artwork is a
//      stored picture, the live update is much lighter than drawing the whole panel, and every click does what it says.
//      --snapshot <folder> writes pictures of it.

#include "PluginEditor.h"
#include "Controls.h"
#include "PluginProcessor.h"
#include "Parameters.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

using Proc = VatesAudioProcessor;

static std::vector<juce::RangedAudioParameter*> allParams (Proc& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static int steps (juce::RangedAudioParameter* p)
{
    const auto& r = p->getNormalisableRange();
    return juce::roundToInt ((r.end - r.start) / juce::jmax (1.0f, r.interval)) + 1;
}
static void setIndex (juce::RangedAudioParameter* p, int i) { p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().start + (float) i)); }
static int getIndex (juce::RangedAudioParameter* p) { return juce::roundToInt (p->convertFrom0to1 (p->getValue()) - p->getNormalisableRange().start); }
static juce::RangedAudioParameter* P (Proc& proc, const char* id) { return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id)); }

struct FakePlayHead final : juce::AudioPlayHead
{
    bool playing = false; double ppq = 0.0, bpm = 120.0;
    bool looping = false; double loopStart = 0.0, loopEnd = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setPpqPosition (ppq);
        info.setBpm (bpm);
        info.setIsLooping (looping);
        if (looping) info.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return info;
    }
};

struct Out { int pos; juce::MidiMessage m; };

static std::vector<Out> run (Proc& proc, juce::MidiBuffer midi, int numSamples, bool bypassed = false, FakePlayHead* ph = nullptr, double sr = 48000.0)
{
    juce::AudioBuffer<float> audio (0, numSamples);
    if (bypassed) proc.processBlockBypassed (audio, midi);
    else          proc.processBlock (audio, midi);
    if (ph != nullptr && ph->playing) ph->ppq += (double) numSamples / sr * ph->bpm / 60.0;
    std::vector<Out> v;
    for (const auto meta : midi) v.push_back ({ meta.samplePosition, meta.getMessage() });
    return v;
}
static void prepare (Proc& proc, double sr = 48000.0)
{
    proc.setRateAndBufferSizeDetails (sr, 512);
    proc.prepareToPlay (sr, 512);
    run (proc, {}, 512);
}
static juce::MidiBuffer one (const juce::MidiMessage& m, int at = 0) { juce::MidiBuffer b; b.addEvent (m, at); return b; }

// The instrument: what is sounding, counted per channel and pitch.
struct Instrument
{
    int count[16][128] {};
    int stray = 0;
    int bend[16] { 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192, 8192 };
    bool centred() const { for (int b : bend) if (b != 8192) return false; return true; }
    void feed (const std::vector<Out>& v)
    {
        for (auto& o : v)
        {
            const auto& m = o.m;
            if (m.isPitchWheel()) bend[m.getChannel() - 1] = m.getPitchWheelValue();
            if (m.isNoteOn()) ++count[m.getChannel() - 1][m.getNoteNumber()];
            else if (m.isNoteOff()) { auto& c = count[m.getChannel() - 1][m.getNoteNumber()]; if (c > 0) --c; else ++stray; }
            else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& c : count[m.getChannel() - 1]) c = 0;
        }
    }
    int sounding() const { int n = 0; for (auto& r : count) for (int c : r) n += c; return n; }
};

// ------------------------------------------------------------------------------------------------ 1. control list and saved projects

static juce::StringArray dumpLayout (Proc& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4)
             << " | automatable " << (p->isAutomatable() ? "yes" : "no");
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static const char* const kVersions[] = { "0.1.0", "0.2.0" };   // every version that shipped a golden list and state
static int goldenIndex (juce::RangedAudioParameter* p, int i, const juce::String&)
{
    const int n = steps (p), def = juce::roundToInt (p->convertFrom0to1 (p->getDefaultValue()) - p->getNormalisableRange().start);
    int v = (i * 7 + 3) % n;
    if (v == def) v = (v + 1) % n;
    return v;
}
static void goldenSettings (vates::State& s, const juce::String& version)   // a golden project's settings: away from the defaults
{
    std::mt19937 rng (77);
    for (auto& ch : s.work.cell)
        for (auto& c : ch) { c.scale = (uint16_t) (rng() & 0xFFF); c.root = (int8_t) (rng() % 12); c.octave = (int8_t) ((int) (rng() % 7) - 3);
                             c.trig = (uint8_t) (rng() % 2); c.gate = (uint8_t) (rng() % 2); c.trsp = (uint8_t) (rng() % 4); c.group = (uint8_t) (rng() % 3); }
    s.work.share = 2; s.work.hold = 1;
    s.routing.source[1] = vates::kSrcCC; s.routing.cc[1] = 24; s.routing.listen[2] = 5; s.routing.out[3] = 11;
    s.routing.control = 15; s.routing.ccLow = 48; s.routing.ccHigh = 84; s.routing.harmonyCC = 3; s.routing.transposeCC = 9;
    if (version == "0.1.0") return;
    // from 0.2.0: arpeggiators, microtuning, interactions, MIDI modes, the slots
    for (auto& ch : s.work.cell)
        for (auto& c : ch) { c.arpMode = (uint8_t) (rng() % 5); c.arpSpread = (uint8_t) (1 + rng() % 4); c.gate = (uint8_t) (rng() % 3);
                             for (auto& m : c.micro) m = (int8_t) ((int) (rng() % 101) - 50); }
    s.work.arp[0] = s.work.arp[2] = true;
    for (int k = 0; k < 4; ++k) s.work.midiMode[k] = vates::kMidiNotesQuantize;
    for (int k = 1; k < 4; ++k) s.work.interaction[k] = vates::kInterShift;
    s.slots[3] = s.work; s.slots[7].cell[2][5].scale = 0x123; s.current = 3;
    s.routing.bendRange = 2; s.routing.seed = 17;
}

static void testControlList (const juce::File& goldenDir, bool writeGolden)
{
    Proc proc;
    const auto now = dumpLayout (proc);
    const juce::String current = JucePlugin_VersionString;
    if (writeGolden)
    {
        goldenDir.getChildFile ("layout-" + current + ".txt").replaceWithText (now.joinIntoString ("\n") + "\n");
        auto params = allParams (proc);
        for (int i = 0; i < (int) params.size(); ++i) setIndex (params[(size_t) i], goldenIndex (params[(size_t) i], i, current));
        proc.editState ([&] (vates::State& s) { goldenSettings (s, current); });
        proc.view.channel = 2; proc.view.editHarmony = 5; proc.view.follow = false; proc.view.allHarmonies = true; proc.view.zoom = 3;
        proc.view.microNote = 7; proc.view.slotTarget = 4;
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        goldenDir.getChildFile ("state-" + current + ".bin").replaceWithData (mb.getData(), mb.getSize());
        std::printf ("wrote the golden control list and project of %s\n", current.toRawUTF8());
        return;
    }
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (goldenDir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() > 0, "golden list %s exists", version);
        for (int i = 0; i < old.size(); ++i)
            CHECK (i < now.size() && now[i] == old[i], "control %d unchanged since %s: '%s' now '%s'", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
    }
    CHECK (now.size() == 11, "11 automatable controls (%d)", now.size());
}

static void testOldProjects (const juce::File& goldenDir)
{
    for (const char* version : kVersions)
    {
        juce::MemoryBlock mb;
        CHECK (goldenDir.getChildFile (juce::String ("state-") + version + ".bin").loadFileAsData (mb), "golden project %s exists", version);
        Proc proc; prepare (proc);
        proc.setStateInformation (mb.getData(), (int) mb.getSize());
        auto params = allParams (proc);
        int same = 0;
        for (int i = 0; i < (int) params.size(); ++i) same += getIndex (params[(size_t) i]) == goldenIndex (params[(size_t) i], i, version) ? 1 : 0;
        CHECK (same == (int) params.size(), "%s project: %d of %d controls restored", version, same, (int) params.size());
        vates::State expect = vates::defaultState(); goldenSettings (expect, version);
        CHECK (vates::serialize (proc.getStateCopy()) == vates::serialize (expect), "%s project: every stored setting restored", version);
        CHECK (proc.view.channel == 2 && proc.view.editHarmony == 5 && ! proc.view.follow && proc.view.allHarmonies && proc.view.zoom == 3,
               "%s project: the panel's view restored", version);
        if (juce::String (version) != "0.1.0")
            CHECK (proc.view.microNote == 7 && proc.view.slotTarget == 4, "%s project: the microtuning note and slot target restored", version);
        // loading a project never loads a slot, though the Slot control is restored
        run (proc, {}, 64);
        CHECK (vates::serialize (proc.getStateCopy()) == vates::serialize (expect), "%s project: playing it does not load slot %d over it", version, getIndex (P (proc, VtParams::slot)) + 1);
        // and it plays without stuck notes
        Instrument inst;
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 512));
        inst.feed (run (proc, one (juce::MidiMessage::noteOff (1, 60)), 512));
        proc.reset(); inst.feed (run (proc, {}, 512));
        CHECK (inst.sounding() == 0, "%s project plays and ends silent", version);
        // save and reopen
        juce::MemoryBlock again; proc.getStateInformation (again);
        Proc p2; p2.setStateInformation (again.getData(), (int) again.getSize());
        CHECK (vates::serialize (p2.getStateCopy()) == vates::serialize (proc.getStateCopy()), "save and reopen keeps every setting");
    }
    Proc junk;
    const char rubbish[] = "not a saved state at all";
    junk.setStateInformation (rubbish, (int) sizeof (rubbish));
    CHECK (vates::serialize (junk.getStateCopy()) == vates::serialize (vates::defaultState()), "junk is ignored");
}

// ------------------------------------------------------------------------------------------------ 2-3. flags and MIDI path

static void testFlags()
{
    Proc proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
    CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    CHECK (proc.getName() == "Vates IV", "name");
}

static std::vector<std::pair<int,int>> ons (const std::vector<Out>& v)
{
    std::vector<std::pair<int,int>> r;
    for (auto& o : v) if (o.m.isNoteOn()) r.push_back ({ o.m.getChannel(), o.m.getNoteNumber() });
    std::sort (r.begin(), r.end());
    return r;
}

static void testMidiPath()
{
    Proc proc; prepare (proc);
    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::pitchWheel (5, 9000), 3);
    in.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 99), 17);
    const juce::uint8 sx[] = { 0xF0, 0x7D, 0x01, 0xF7 };
    in.addEvent (juce::MidiMessage::createSysExMessage (sx + 1, 2), 20);
    in.addEvent (juce::MidiMessage::controllerEvent (2, 74, 33), 21);
    const auto o = run (proc, in, 64);
    const std::vector<std::pair<int,int>> firstChord { { 1, 60 }, { 2, 48 }, { 3, 64 }, { 4, 55 } };
    CHECK (ons (o) == firstChord, "first load: C3 gives C3 C2 E3 G2 on MIDI 1-4");
    bool posOk = true, velOk = true;
    for (auto& x : o) if (x.m.isNoteOn()) { posOk &= x.pos == 17; velOk &= x.m.getVelocity() == 99; }
    CHECK (posOk && velOk, "at the key's sample, with its velocity");
    CHECK (o.size() == 7 && o[0].m.isPitchWheel() && o[0].pos == 3 && o[5].m.isSysEx() && o[5].pos == 20 && o[6].m.isController() && o[6].pos == 21,
           "pitch bend, system exclusive and other controllers pass unchanged, in order, in place (%d messages)", (int) o.size());
    const auto off = run (proc, one (juce::MidiMessage::noteOff (1, 60), 5), 64);
    int offs = 0; for (auto& x : off) offs += x.m.isNoteOff() && x.pos == 5;
    CHECK (offs == 4 && off.size() == 4, "release: four note-offs at the same sample");
    // 0- and 1-sample blocks
    run (proc, one (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 80)), 0);
    run (proc, {}, 1);
    const auto x = run (proc, one (juce::MidiMessage::noteOff (1, 62)), 1);
    CHECK (x.size() == 4, "0 and 1 sample blocks work");
}

// ------------------------------------------------------------------------------------------------ 4-5. automation, transport and the rest

static void releaseAll (Proc& proc, Instrument& inst, std::vector<std::pair<int,int>>& held)
{
    juce::MidiBuffer b;
    for (auto& h : held) b.addEvent (juce::MidiMessage::noteOff (h.first, h.second), 0);
    held.clear();
    inst.feed (run (proc, b, 256));
}

static void testAutomation()
{
    Proc proc; prepare (proc);
    auto params = allParams (proc);
    Instrument inst;
    for (auto* p : params)   // nothing held: moving any control sends no notes
        for (int i = 0; i < steps (p); ++i) { setIndex (p, i); for (auto& o : run (proc, {}, 128)) CHECK (! o.m.isNoteOnOrOff(), "%s: no notes without keys", p->paramID.toRawUTF8()); }
    for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
    std::vector<std::pair<int,int>> held { { 1, 60 }, { 1, 67 } };
    juce::MidiBuffer b; for (auto& h : held) b.addEvent (juce::MidiMessage::noteOn (h.first, h.second, (juce::uint8) 100), 0);
    inst.feed (run (proc, b, 256));
    for (auto* p : params)
        for (int i = 0; i < steps (p); ++i) { setIndex (p, i); inst.feed (run (proc, {}, 256)); }
    for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
    inst.feed (run (proc, {}, 256));
    releaseAll (proc, inst, held);
    CHECK (inst.sounding() == 0, "every control through every value while keys are held: nothing left sounding (%d)", inst.sounding());
}

static void testTransportAndChanges()
{
    auto start = [] (Proc& proc, FakePlayHead& ph, Instrument& inst) {
        proc.setPlayHead (&ph);
        prepare (proc);
        ph.playing = true;
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256, false, &ph));
    };
    {   // stop
        Proc proc; FakePlayHead ph; Instrument inst; start (proc, ph, inst);
        ph.playing = false; inst.feed (run (proc, {}, 256, false, &ph));
        CHECK (inst.sounding() == 0, "stop: silent");
        const auto o = run (proc, one (juce::MidiMessage::noteOff (1, 60)), 256, false, &ph);
        CHECK (o.empty(), "the key's later release sends nothing");
    }
    {   // relocate and cycle
        Proc proc; FakePlayHead ph; Instrument inst; start (proc, ph, inst);
        ph.ppq = 33.0; inst.feed (run (proc, {}, 256, false, &ph));
        CHECK (inst.sounding() == 0, "relocate: silent");
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100)), 256, false, &ph));
        ph.ppq = 0.0; inst.feed (run (proc, {}, 256, false, &ph));
        CHECK (inst.sounding() == 0, "cycle back to the start: silent");
    }
    {   // the cycle goes round inside a block: the old pass's notes end there, the new pass's note carries on
        Proc proc; FakePlayHead ph; Instrument inst; start (proc, ph, inst);
        ph.looping = true; ph.loopStart = 0.0; ph.loopEnd = ph.ppq + 100.0 / 24000.0;   // 100 samples ahead
        const auto o = run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 100), 512, false, &ph);
        inst.feed (o);
        int offs = 0, ons = 0;
        for (auto& e : o) { if (e.pos != 100) continue; if (e.m.isNoteOff()) ++offs; if (e.m.isNoteOn()) ++ons; }
        CHECK (offs == 4 && ons == 4, "cycle inside a block: 4 ends and 4 new notes at the turn (%d, %d)", offs, ons);
        ph.ppq = 412.0 / 24000.0;
        inst.feed (run (proc, {}, 512, false, &ph));
        CHECK (inst.sounding() == 4, "and the next block does not end them (%d)", inst.sounding());
        ph.playing = false; inst.feed (run (proc, {}, 256, false, &ph));
        CHECK (inst.sounding() == 0 && inst.stray == 0, "stop in the cycle: silent");
    }
    {   // tempo changes are not jumps
        Proc proc; FakePlayHead ph; Instrument inst; start (proc, ph, inst);
        for (int i = 0; i < 100; ++i) { ph.bpm = 50.0 + 3.0 * i; inst.feed (run (proc, {}, 512, false, &ph)); }
        CHECK (inst.sounding() == 4, "tempo changing every block: notes keep sounding (%d)", inst.sounding());
        std::vector<std::pair<int,int>> held { { 1, 60 } }; releaseAll (proc, inst, held);
        CHECK (inst.sounding() == 0, "and end on release");
    }
    {   // bypass
        Proc proc; Instrument inst; prepare (proc);
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256));
        const auto o = run (proc, one (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100)), 256, true);
        inst.feed (o);
        CHECK (inst.count[0][64] == 1 && inst.sounding() == 1, "bypass: our notes end, the key passes alone");
        inst.feed (run (proc, one (juce::MidiMessage::noteOff (1, 64)), 256));
        inst.feed (run (proc, one (juce::MidiMessage::noteOff (1, 60)), 256));
        CHECK (inst.sounding() == 0 && inst.stray == 0, "after bypass both releases leave nothing and no stray note-off");
    }
    {   // reset, releaseResources, prepareToPlay, a new sample rate
        for (int how = 0; how < 4; ++how)
        {
            Proc proc; Instrument inst; prepare (proc);
            inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256));
            if (how == 0) proc.reset();
            if (how == 1) proc.releaseResources();
            if (how == 2) proc.prepareToPlay (48000.0, 256);
            if (how == 3) proc.prepareToPlay (96000.0, 1024);
            inst.feed (run (proc, {}, 256));
            CHECK (inst.sounding() == 0, "reset kind %d: silent", how);
        }
    }
    {   // All Notes Off
        Proc proc; Instrument inst; prepare (proc);
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256));
        const auto o = run (proc, one (juce::MidiMessage::allNotesOff (7), 9), 256);
        int offs = 0; for (auto& x : o) offs += x.m.isNoteOff();
        CHECK (offs == 4 && o.back().m.isAllNotesOff(), "All Notes Off: four note-offs, then passed on");
    }
    {   // changes while a note sounds: scale, octave, channel, harmony, out channel; nothing sticks
        Proc proc; Instrument inst; prepare (proc);
        inst.feed (run (proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256));
        proc.editState ([] (vates::State& s) { s.work.cell[0][0].scale = 1u << 2; });                 // channel 1: D only
        inst.feed (run (proc, {}, 256));
        CHECK (inst.count[0][62] == 1 && inst.count[0][60] == 0, "a new scale moves the sounding note at once (C3 -> D3)");
        proc.editState ([] (vates::State& s) { s.work.cell[0][0].octave = 2; });
        inst.feed (run (proc, {}, 256));
        CHECK (inst.count[0][86] == 1 && inst.count[0][62] == 0, "octave +2: D5");
        proc.editState ([] (vates::State& s) { s.routing.out[0] = 7; });
        inst.feed (run (proc, {}, 256));
        CHECK (inst.count[6][86] == 1 && inst.count[0][86] == 0, "a new MIDI channel: the note moves to channel 7");
        setIndex (P (proc, VtParams::harmony), 4);
        inst.feed (run (proc, {}, 256));
        CHECK (inst.count[1][43] == 1, "Harmony 5 while held: channel 2 plays G1");
        proc.editState ([] (vates::State& s) { s.work.cell[2][4].scale = 0; });                       // empty scale
        inst.feed (run (proc, {}, 256));
        int ch3 = 0; for (int p = 0; p < 128; ++p) ch3 += inst.count[2][p];
        CHECK (ch3 == 0, "an empty scale silences its channel");
        std::vector<std::pair<int,int>> held { { 1, 60 } }; releaseAll (proc, inst, held);
        CHECK (inst.sounding() == 0 && inst.stray == 0, "release: silent, no stray note-offs");
    }
    {   // removing the plugin while notes sound: nothing can be sent any more; it must close cleanly
        auto proc = std::make_unique<Proc>(); prepare (*proc);
        run (*proc, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 256);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorAndMakeActive());
        proc->releaseResources();
        proc->editorBeingDeleted (ed.get());
        ed.reset();
        proc.reset();
        CHECK (true, "removed while sounding: closed cleanly");
    }
}

// ------------------------------------------------------------------------------------------------ 6. fuzz, traffic and time

static void fuzz (unsigned seed, bool withBypass, double sr)
{
    std::mt19937 rng (seed);
    Proc proc; FakePlayHead ph; proc.setPlayHead (&ph); prepare (proc, sr);
    auto params = allParams (proc);
    Instrument inst;
    std::vector<std::pair<int,int>> held;
    long blocks = 0, events = 0, made = 0, budget = 0, arpBudget = 0, bends = 0;
    for (int b = 0; b < 30000; ++b, ++blocks)
    {
        const int sizes[] = { 0, 1, 2, 17, 64, 128, 256, 441, 512, 1024, 4096, 8192 };
        const int n = sizes[rng() % 12];
        juce::MidiBuffer in;
        int ne = n == 0 ? 0 : (int) (rng() % 5);
        std::vector<int> times;   // in time order, so a key's release never comes before its press
        for (int e = 0; e < ne; ++e) times.push_back ((int) (rng() % (unsigned) n));
        std::sort (times.begin(), times.end());
        for (int e = 0; e < ne; ++e)
        {
            const int at = times[(size_t) e];
            const int r = (int) (rng() % 20);
            if (r < 8) { const int ch = 1 + (int) (rng() % 3), nt = 30 + (int) (rng() % 70); in.addEvent (juce::MidiMessage::noteOn (ch, nt, (juce::uint8) (1 + rng() % 127)), at); held.push_back ({ ch, nt }); }
            else if (r < 14 && ! held.empty()) { const size_t i = rng() % held.size(); in.addEvent (juce::MidiMessage::noteOff (held[i].first, held[i].second), at); held.erase (held.begin() + (long) i); }
            else if (r < 16) { const int nt = 36 + (int) (rng() % 50); in.addEvent (juce::MidiMessage::noteOn (16, nt, (juce::uint8) 100), at); held.push_back ({ 16, nt }); }
            else if (r < 18) in.addEvent (juce::MidiMessage::controllerEvent (1 + (int) (rng() % 16), (int) (rng() % 64), (int) (rng() % 128)), at);
            else if (r < 19) in.addEvent (juce::MidiMessage::allNotesOff (1 + (int) (rng() % 16)), at);
            else in.addEvent (juce::MidiMessage::pitchWheel (1 + (int) (rng() % 16), 8192), at);   // passes; centre, so any bend left is ours
            ++events;
        }
        int changes = 1;
        const int c = (int) (rng() % 30);
        if (c == 0) { ph.playing = ! ph.playing; }
        else if (c == 1) ph.ppq = (double) (rng() % 64);
        else if (c == 2) ph.bpm = 40.0 + (double) (rng() % 200);
        else if (c == 3) proc.reset();
        else if (c == 12) { ph.looping = ! ph.looping; ph.loopStart = (double) (rng() % 8); ph.loopEnd = ph.loopStart + 0.25 * (double) (1 + rng() % 16); }
        else if (c < 16 && c > 12)
        {
            proc.editState ([&] (vates::State& s) {
                const int k = (int) (rng() % 4), h = (int) (rng() % 8);
                switch (rng() % 8)
                {
                    case 0: vates::edit::setArp (s.work, k, rng() % 2); break;
                    case 1: vates::edit::setMidiMode (s.work, k, (int) (rng() % 4)); break;
                    case 2: vates::edit::setInteraction (s.work, 1 + (int) (rng() % 3), (int) (rng() % 3)); break;
                    case 3: vates::edit::setArpMode (s.work, k, h, (int) (rng() % 5), rng() % 2); vates::edit::setSpread (s.work, k, h, 1 + (int) (rng() % 4), false); break;
                    case 4: vates::edit::setMicro (s.work, k, h, (int) (rng() % 12), (int) (rng() % 101) - 50, rng() % 2); break;
                    case 5: s.routing.bendRange = (uint8_t) (rng() % 6); break;
                    case 6: vates::edit::setGate (s.work, k, h, (int) (rng() % 3), rng() % 2); break;
                    default: vates::edit::loadSlot (s, (int) (rng() % 10)); break;
                }
            });
        }
        else if (c < 8) { auto* p = params[rng() % params.size()]; setIndex (p, (int) (rng() % (unsigned) steps (p))); }
        else if (c < 12)
        {
            proc.editState ([&] (vates::State& s) {
                auto& cell = s.work.cell[rng() % 4][rng() % 8];
                switch (rng() % 9)
                {
                    case 0: cell.scale = (uint16_t) (rng() % 4096); break;
                    case 1: cell.octave = (int8_t) ((int) (rng() % 7) - 3); break;
                    case 2: cell.root = (int8_t) (rng() % 12); break;
                    case 3: cell.trsp = (uint8_t) (rng() % 4); break;
                    case 4: cell.gate = (uint8_t) (rng() % 2); break;
                    case 5: s.routing.out[rng() % 4] = (uint8_t) (1 + rng() % 16); break;
                    case 6: s.routing.source[rng() % 4] = (uint8_t) (rng() % 3); break;
                    case 7: s.routing.listen[rng() % 4] = (uint8_t) (rng() % 4); break;
                    default: s.routing.control = (uint8_t) (rng() % 2 ? 16 : rng() % 17); break;
                }
            });
        }
        if (ph.playing && ph.looping && ph.ppq >= ph.loopEnd)   // the cycle goes round, as in Logic
            ph.ppq = ph.loopStart + std::fmod (ph.ppq - ph.loopEnd, ph.loopEnd - ph.loopStart);
        const bool bypass = withBypass && rng() % 20 == 0;
        const auto o = run (proc, in, n, bypass, &ph, sr);
        for (auto& x : o) { made += x.m.isNoteOnOrOff() ? 1 : 0; bends += x.m.isPitchWheel() ? 1 : 0; }
        budget += 8L * (ne + changes) + 8;
        // arpeggiators on Logic's tempo step without input: 4 channels x (off + on) per step, the fastest clock 1/32T
        arpBudget += 8L * ((long) std::ceil ((double) n / sr * ph.bpm / 60.0 * 12.0) + 1);
        inst.feed (o);
    }
    releaseAll (proc, inst, held);
    ph.playing = false;          // CC inputs play while Logic plays: stop, as a song ends
    inst.feed (run (proc, {}, 256, false, &ph, sr));
    proc.reset(); inst.feed (run (proc, {}, 256, false, &ph, sr));
    CHECK (inst.sounding() == 0, "fuzz %u (%.1f kHz%s): nothing left sounding (%d)", seed, sr / 1000.0, withBypass ? ", bypass" : "", inst.sounding());
    if (inst.sounding() != 0)
    {
        for (int c = 0; c < 16; ++c) for (int q = 0; q < 128; ++q) if (inst.count[c][q] > 0) std::printf ("  left sounding: channel %d note %d\n", c + 1, q);
        return;
    }
    CHECK (inst.centred(), "fuzz %u: every pitch bend back in the centre at the end", seed);
    CHECK (made <= budget + arpBudget, "fuzz %u: MIDI traffic within 8 note messages per input event or change, plus 2 per channel per arpeggiator step (%ld of %ld)", seed, made, budget + arpBudget);
    CHECK (bends <= budget + arpBudget / 2, "fuzz %u: pitch bends within 8 per input event or change, plus 1 per channel per arpeggiator step (%ld of %ld)", seed, bends, budget + arpBudget / 2);
    std::printf ("plugin stuck-note fuzz (seed %u, %.1f kHz%s): %ld blocks of 0 to 8192 samples, %ld events, %ld note messages and %ld pitch bends made, nothing left sounding\n",
                 seed, sr / 1000.0, withBypass ? ", with bypass" : "", blocks, events, made, bends);
}

static void testTime()
{
    Proc proc; prepare (proc);
    std::mt19937 rng (3);
    const int blocks = 20000;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer in;
        for (int e = 0; e < 8; ++e)
            in.addEvent (rng() % 2 ? juce::MidiMessage::noteOn (1, 40 + (int) (rng() % 40), (juce::uint8) 100) : juce::MidiMessage::noteOff (1, 40 + (int) (rng() % 40)), (int) (rng() % 512));
        run (proc, in, 512);
    }
    const double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count() / blocks;
    std::printf ("time per 512-sample block with 8 incoming notes: %.1f microseconds (a block lasts %.0f)\n", us, 512.0 / 48.0 * 1000.0);
    CHECK (us < 200.0, "a busy block takes %.1f microseconds (limit 200, under 2 %% of the block)", us);

    // the busiest milestone 2 case: four arpeggiators at 1/32T, random, 4 octaves, microtuning, Logic playing
    Proc p2; FakePlayHead ph; ph.playing = true; ph.bpm = 300.0; p2.setPlayHead (&ph); prepare (p2);
    p2.editState ([] (vates::State& s) {
        for (int k = 0; k < 4; ++k) { s.work.arp[k] = true; for (auto& c : s.work.cell[k]) { c.arpMode = vates::kArpRandom; c.arpSpread = 4; c.scale = 0xFFF; for (auto& m : c.micro) m = 33; } }
    });
    for (auto* id : VtParams::clockIds) setIndex (P (p2, id), vates::kNumClocks - 1);
    const auto t1 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer in;
        for (int e = 0; e < 8; ++e)
            in.addEvent (rng() % 2 ? juce::MidiMessage::noteOn (1, 40 + (int) (rng() % 40), (juce::uint8) 100) : juce::MidiMessage::noteOff (1, 40 + (int) (rng() % 40)), (int) (rng() % 512));
        run (p2, in, 512, false, &ph);
    }
    const double us2 = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t1).count() / blocks;
    std::printf ("time per 512-sample block, four 1/32T random arpeggiators with microtuning at 300 BPM: %.1f microseconds\n", us2);
    CHECK (us2 < 200.0, "the busiest arpeggiator block takes %.1f microseconds (limit 200)", us2);
}

// ------------------------------------------------------------------------------------------------ 6b. milestone 2 through the plugin

static std::unique_ptr<juce::AudioProcessorEditor> openPanel (Proc& proc, int zoom);

static void testMilestone2()
{
    // the Slot control loads a slot (automation)
    {
        Proc p; prepare (p);
        setIndex (P (p, VtParams::slot), 3);
        run (p, {}, 64);
        auto s = p.getStateCopy();
        CHECK (s.current == 3 && vates::edit::sameSlot (s.work, vates::factorySlot (3)), "the Slot control at 4 loads factory slot 4");
        p.editState ([] (vates::State& st) { st.work.cell[0][0].scale = 1; });
        run (p, {}, 64);
        CHECK (p.getStateCopy().work.cell[0][0].scale == 1, "an edit after loading stays (the slot is not loaded again)");
        p.loadSlot (8);
        run (p, {}, 64);
        CHECK (p.getStateCopy().current == 8 && getIndex (P (p, VtParams::slot)) == 8, "Load from the panel sets the Slot control too");
        p.saveSlot (2);
        run (p, {}, 64);
        s = p.getStateCopy();
        CHECK (s.current == 2 && vates::edit::matchesSlot (s, 2) && getIndex (P (p, VtParams::slot)) == 2, "Save from the panel");
    }
    // MIDI mode Scale: the scale played in reaches the saved state (and the panel)
    {
        Proc p; prepare (p);
        p.editState ([] (vates::State& st) { st.work.midiMode[0] = vates::kMidiScale; });
        run (p, {}, 64);
        juce::MidiBuffer b; b.addEvent (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100), 0); b.addEvent (juce::MidiMessage::noteOn (1, 66, (juce::uint8) 100), 3);
        const auto o = run (p, b, 64);
        CHECK (o.empty(), "scale keys are not heard");
        run (p, {}, 64);
        CHECK (vates::heardMask (p.getStateCopy().work.cell[0][0]) == ((1u << 2) | (1u << 6)), "channel 1's scale at harmony 1 is now D F#");
        juce::MemoryBlock mb; p.getStateInformation (mb);
        Proc q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (vates::heardMask (q.getStateCopy().work.cell[0][0]) == ((1u << 2) | (1u << 6)), "and is saved with the project");
    }
    // an arpeggiator on Logic's tempo through the plugin; stop ends it
    {
        Proc p; FakePlayHead ph; ph.playing = true; p.setPlayHead (&ph); prepare (p);
        p.editState ([] (vates::State& st) { st.work.arp[0] = true; });
        setIndex (P (p, VtParams::clockIds[0]), 7);   // 1/16
        Instrument inst;
        inst.feed (run (p, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 64, false, &ph));
        int ons1 = 0;
        for (int b = 0; b < 375; ++b) for (auto& o : run (p, {}, 64, false, &ph)) { inst.feed ({ o }); ons1 += o.m.isNoteOn() && o.m.getChannel() == 1 ? 1 : 0; }
        CHECK (ons1 == 4, "1/16 arpeggiator: four more steps in one beat (%d)", ons1);
        ph.playing = false;
        inst.feed (run (p, {}, 64, false, &ph));
        inst.feed (run (p, one (juce::MidiMessage::noteOff (1, 60)), 64, false, &ph));
        CHECK (inst.sounding() == 0, "stop: the arpeggio ends");
    }
    // microtuning: the pitch bend comes just before the note, on its channel
    {
        Proc p; prepare (p);
        p.editState ([] (vates::State& st) { st.work.cell[0][0].micro[4] = 25; st.routing.bendRange = 4; });
        run (p, {}, 64);
        const auto o = run (p, one (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 10), 64);
        bool before = false;
        for (size_t i = 0; i + 1 < o.size(); ++i)
            if (o[i].m.isPitchWheel() && o[i].m.getChannel() == 1 && o[i].m.getPitchWheelValue() == 8235 && o[i + 1].m.isNoteOn()
                && o[i + 1].m.getChannel() == 1 && o[i].pos == o[i + 1].pos) before = true;
        CHECK (before, "E +25 cents at Bend Range 48: pitch bend 8235 on channel 1 just before its note");
        Instrument inst; inst.feed (o);
        p.reset(); inst.feed (run (p, {}, 64));
        CHECK (inst.centred() && inst.sounding() == 0, "reset: the note ends and the bend goes back to the centre");
    }
    // The Logic test of microtuning, through the real panel from the first-load state: row 3, E, Cents +50, hold C3.
    {
        Proc p; prepare (p);
        auto editor = openPanel (p, Proc::kDefaultZoom);
        auto& panel = static_cast<VatesAudioProcessorEditor*> (editor.get())->getPanel();
        const auto hs = panel.hits();
        auto click = [&] (VatesPanel::Kind k, int a) { for (auto& h : hs) if (h.kind == k && h.a == a) { const auto c = h.r.getCentre(); panel.click (c.x, c.y); return; } };
        click (VatesPanel::kSelect, 2);
        click (VatesPanel::kMicroNote, 4);
        panel.getCentsKnob().setValue (50.0, juce::sendNotificationSync);
        CHECK (p.getStateCopy().routing.bendRange == 4, "first load: Bend Range 48");
        auto bendsOf = [] (const std::vector<Out>& o) {
            std::vector<std::pair<int, int>> v;
            for (auto& x : o) if (x.m.isPitchWheel()) v.push_back ({ x.m.getChannel(), x.m.getPitchWheelValue() });
            return v;
        };
        const std::vector<std::pair<int, int>> at48 { { 3, 8277 } }, at2 { { 3, 10240 } }, at0 { { 3, 8192 } };
        const auto o = run (p, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 512);
        bool before = false;
        for (size_t i = 0; i + 1 < o.size(); ++i)
            if (o[i].m.isPitchWheel() && o[i + 1].m.isNoteOn() && o[i + 1].m.getChannel() == 3 && o[i + 1].m.getNoteNumber() == 64) before = true;
        CHECK (bendsOf (o) == at48 && before, "row 3, E, +50, hold C3: one pitch bend (8277), on MIDI channel 3, just before E3");
        // Bend Range 2 while the chord sounds, then the knob to 0 and back
        for (auto& h : hs) if (h.kind == VatesPanel::kBendRange) panel.applyMenu (VatesPanel::kBendRange, 0, 2);
        CHECK (bendsOf (run (p, {}, 512)) == at2, "Bend Range 2 while sounding: 10240 on channel 3");
        panel.getCentsKnob().setValue (0.0, juce::sendNotificationSync);
        CHECK (bendsOf (run (p, {}, 512)) == at0, "Cents to 0 while sounding: back to the centre");
        panel.getCentsKnob().setValue (50.0, juce::sendNotificationSync);
        CHECK (bendsOf (run (p, {}, 512)) == at2, "Cents to +50 while sounding: 10240 again");
        run (p, one (juce::MidiMessage::noteOff (1, 60)), 512);
        CHECK (bendsOf (run (p, one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100)), 512)) == at2, "the key pressed again: the bend is sent again");
    }
}

// ------------------------------------------------------------------------------------------------ 7. panel

static std::unique_ptr<juce::AudioProcessorEditor> openPanel (Proc& proc, int zoom)
{
    proc.view.zoom = zoom;
    return std::unique_ptr<juce::AudioProcessorEditor> (proc.createEditorAndMakeActive());
}

static void testPanel()
{
    using namespace VtStyle;
    {
        Proc proc; prepare (proc);
        auto ed = openPanel (proc, 1);
        CHECK (ed != nullptr && ed->getWidth() == VatesPanel::W && ed->getHeight() == VatesPanel::H, "panel opens at 980 x 800");
        auto* e = dynamic_cast<VatesAudioProcessorEditor*> (ed.get());
        e->applyZoom (4);
        CHECK (ed->getWidth() == VatesPanel::W * 2 && proc.view.zoom == 4, "zoom 200 %% resizes and is remembered");
        e->applyZoom (0);
        CHECK (ed->getWidth() == juce::roundToInt (VatesPanel::W * 0.75f), "zoom 75 %%");
        proc.editorBeingDeleted (ed.get());
    }

    // ---- The title fits its ornaments, measured, and in the drawn pixels at every zoom
    const float tw = titleWidth();
    CHECK (tw > 60.0f && tw <= titleRight - titleLeft, "title width %.1f fits between the ornaments (%.0f)", tw, titleRight - titleLeft);
    std::printf ("title \"VATES IV\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);
    for (int z = 0; z < VatesAudioProcessor::kNumZooms; ++z)
    {
        Proc p2; prepare (p2);
        auto e = openPanel (p2, z);
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        const float sx = (float) e->getWidth() / (float) VatesPanel::W;
        int spill = 0, inside = 0;
        for (int y = (int) (8 * sx); y < (int) (42 * sx); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * sx); x < (int) (titleRight * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * sx); x < (int) ((titleLeft - 0.5f) * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * sx); x < (int) ((ornamentRightStart - 1.5f) * sx); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title inside its ornaments (%d lit pixels inside, %d outside)", VatesAudioProcessor::kZooms[z] * 100.0f, inside, spill);
        p2.editorBeingDeleted (e.get());
    }

    // ---- Every text fits its room and touches no other (recorded while drawing, in several states)
    {
        auto checkDrawn = [&] (Proc& p, const char* state) {
            auto e = openPanel (p, 1);
            std::vector<VatesPanel::Drawn> drawn;
            VatesPanel::setRecording (&drawn);
            auto* ed = dynamic_cast<VatesAudioProcessorEditor*> (e.get());
            ed->getPanel().getBackdrop().setBufferedToImage (false);
            juce::Image img (juce::Image::ARGB, VatesPanel::W, VatesPanel::H, true);
            { juce::Graphics g (img); e->paintEntireComponent (g, true); }
            VatesPanel::setRecording (nullptr);
            int tooWide = 0, touching = 0;
            for (auto& d : drawn)
                if (d.room > 0.0f && d.box.getWidth() > d.room) { if (++tooWide < 6) std::printf ("  too wide (%s): '%s' %.1f > %.1f\n", state, d.text.toRawUTF8(), d.box.getWidth(), d.room); }
            for (size_t i = 0; i < drawn.size(); ++i)
                for (size_t j = i + 1; j < drawn.size(); ++j)
                    if (drawn[i].box.intersects (drawn[j].box) && drawn[i].text.isNotEmpty() && drawn[j].text.isNotEmpty())
                        if (++touching < 6) std::printf ("  touching (%s): '%s' and '%s'\n", state, drawn[i].text.toRawUTF8(), drawn[j].text.toRawUTF8());
            CHECK (tooWide == 0 && touching == 0 && drawn.size() > 150, "%s: %d texts drawn, %d too wide, %d touching", state, (int) drawn.size(), tooWide, touching);
            p.editorBeingDeleted (e.get());
        };
        Proc a; prepare (a);
        checkDrawn (a, "first load");
        run (a, one (juce::MidiMessage::noteOn (1, 61, (juce::uint8) 100)), 64);
        a.editState ([] (vates::State& s) {
            for (int k = 0; k < 4; ++k) { s.work.cell[k][0].trsp = vates::kTrspPost; s.work.cell[k][0].group = 2; s.work.cell[k][0].octave = -3; s.work.cell[k][0].root = 11; }
            s.work.share = 2; s.work.hold = 1;
            for (int k = 0; k < 4; ++k) { s.routing.source[k] = vates::kSrcCC; s.routing.cc[k] = 31; s.routing.listen[k] = 16; s.routing.out[k] = 16; }
            s.routing.control = 16; s.routing.harmonyCC = 31; s.routing.transposeCC = 31; s.routing.ccLow = 24; s.routing.ccHigh = 120;
            for (int k = 0; k < 4; ++k) { s.work.arp[k] = true; s.work.midiMode[k] = vates::kMidiNotesQuantize; s.work.cell[k][7].arpMode = vates::kArpPendulum;
                                          s.work.cell[k][7].arpSpread = 4; s.work.cell[k][7].gate = vates::kGateReset; for (auto& m : s.work.cell[k][7].micro) m = -50; }
            for (int k = 1; k < 4; ++k) s.work.interaction[k] = vates::kInterNormalise;
            s.routing.bendRange = 5; s.routing.seed = 9999; s.current = 9; s.work.cell[0][0].scale = 0;
        });
        for (auto* id : VtParams::clockIds) setIndex (P (a, id), 8);
        a.view.microNote = 1; a.view.slotTarget = 9;
        setIndex (P (a, VtParams::transpose), 0);
        a.view.channel = 3; a.view.follow = false; a.view.editHarmony = 7; a.view.allHarmonies = true;
        checkDrawn (a, "widest settings");
        // every value every changing text can take
        int tooWide = 0;
        for (auto& v : VatesPanel::textVariants())
        {
            const float w = widthOf (v.text, font (v.size, v.medium, v.spacing));
            if (w > v.room && ++tooWide < 8) std::printf ("  too wide: %s '%s' %.1f > %.1f\n", v.what.toRawUTF8(), v.text.toRawUTF8(), w, v.room);
        }
        CHECK (tooWide == 0, "every value of every changing text fits its room (%d too wide of %d)", tooWide, (int) VatesPanel::textVariants().size());
    }

    // ---- No two controls overlap; menus and clicks do what they say
    {
        Proc p; prepare (p);
        auto e = openPanel (p, 1);
        auto& panel = dynamic_cast<VatesAudioProcessorEditor*> (e.get())->getPanel();
        auto hs = panel.hits();
        std::vector<juce::Rectangle<float>> rects;
        for (auto& h : hs) rects.push_back (h.r);
        // black keys lie on top of white keys and win (they come first); that is the one allowed overlap
        int overlaps = 0;
        for (size_t i = 0; i < hs.size(); ++i)
            for (size_t j = i + 1; j < hs.size(); ++j)
                if (hs[i].r.intersects (hs[j].r) && ! (hs[i].kind == VatesPanel::kPiano && hs[j].kind == VatesPanel::kPiano))
                    if (++overlaps < 6) std::printf ("  overlap: %s %d and %s %d\n", hs[i].name, hs[i].a, hs[j].name, hs[j].a);
        for (auto* c : { (juce::Component*) &panel.getHarmonyKnob(), (juce::Component*) &panel.getTransposeKnob(), (juce::Component*) &panel.getZoomMenu(),
                         (juce::Component*) &panel.getCentsKnob() })
            for (auto& h : hs)
                if (c->getBounds().toFloat().intersects (h.r)) if (++overlaps < 6) std::printf ("  overlap: a knob or menu and %s\n", h.name);
        CHECK (overlaps == 0 && hs.size() > 100, "%d clickable areas and the knobs: none overlap (%d)", (int) hs.size(), overlaps);
        for (auto& h : hs)
            CHECK (juce::Rectangle<float> (0, 0, (float) VatesPanel::W, (float) VatesPanel::H).contains (h.r), "%s is on the panel", h.name);

        auto mid = [] (const juce::Rectangle<float>& r) { return r.getCentre(); };
        auto find = [&] (VatesPanel::Kind k, int a) { for (auto& h : hs) if (h.kind == k && h.a == a) return h.r; return juce::Rectangle<float>(); };
        // select channel 3 by clicking its row, then click the D key at harmony 1: channel 3 gains D
        auto c = mid (find (VatesPanel::kSelect, 2)); panel.click (c.x, c.y);
        CHECK (p.view.channel == 2, "clicking row 3 selects channel 3");
        c = mid (find (VatesPanel::kPiano, 2)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[2][0].scale == ((1u << 4) | (1u << 2)), "the D key adds D to channel 3 at harmony 1");
        c = mid (find (VatesPanel::kPiano, 1)); panel.click (c.x, c.y);
        CHECK ((p.getStateCopy().work.cell[2][0].scale & 2u) != 0, "a black key (C#) is clicked, not the white key under it");
        c = mid (find (VatesPanel::kAllHarm, 0)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kPiano, 9)); panel.click (c.x, c.y);
        bool everywhere = true; for (int h = 0; h < 8; ++h) everywhere &= (vates::heardMask (p.getStateCopy().work.cell[2][h]) & (1u << 9)) != 0;
        CHECK (everywhere, "All harmonies: A is added at every harmony");
        c = mid (find (VatesPanel::kEditHarmony, 4)); panel.click (c.x, c.y);
        CHECK (p.view.editHarmony == 4 && ! p.view.follow, "clicking harmony 5 edits it (Follow off)");
        c = mid (find (VatesPanel::kAllHarm, 0)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kOctave, 2)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[2][4].octave == 2 && p.getStateCopy().work.cell[2][0].octave == 0, "octave +2 at harmony 5 only");
        c = mid (find (VatesPanel::kTrsp, 3)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kGate, 1)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kTrig, 1)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kRoot, 5)); panel.click (c.x, c.y);
        const auto cell = p.getStateCopy().work.cell[2][4];
        CHECK (cell.trsp == vates::kTrspPost && cell.gate == vates::kGateHold && cell.trig == vates::kTrigLegato && cell.root == 5, "Edit rows and Root");
        c = mid (find (VatesPanel::kGroup, 1)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[2][4].group == vates::kGroupA, "Group A");
        c = mid (find (VatesPanel::kOutOn, 1)); panel.click (c.x, c.y);
        CHECK (getIndex (P (p, VtParams::onIds[1])) == 0, "clicking OUT 2 switches channel 2 off");
        c = mid (find (VatesPanel::kFollow, 0)); panel.click (c.x, c.y);
        CHECK (p.view.follow, "Follow on again");
        // ---- milestone 2: channel 1 at harmony 1
        c = mid (find (VatesPanel::kSelect, 0)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kArpOn, 0)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.arp[0], "ARP ON CHANNEL 1");
        c = mid (find (VatesPanel::kArpMode, 3)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kSpread, 3)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[0][0].arpMode == vates::kArpSpiral && p.getStateCopy().work.cell[0][0].arpSpread == 3, "Spiral, spread 3");
        panel.applyMenu (VatesPanel::kClock, 0, 8);
        CHECK (getIndex (P (p, VtParams::clockIds[0])) == 7, "Clock 1/16 sets channel 1's clock control");
        c = mid (find (VatesPanel::kGate, 2)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[0][0].gate == vates::kGateReset, "Gate: Reset");
        c = mid (find (VatesPanel::kMicroNote, 4)); panel.click (c.x, c.y);
        CHECK (p.view.microNote == 4, "the E of the microtuning strip is chosen");
        panel.getCentsKnob().setValue (-25.0, juce::sendNotificationSync);
        CHECK (p.getStateCopy().work.cell[0][0].micro[4] == -25, "the cents knob tunes E to -25 cents");
        c = mid (find (VatesPanel::kMicroClear, 0)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.cell[0][0].micro[4] == 0, "Clear");
        c = mid (find (VatesPanel::kMidiMode, 3)); panel.click (c.x, c.y);
        CHECK (p.getStateCopy().work.midiMode[0] == vates::kMidiNotesQuantize, "MIDI mode: Notes + quantize");
        c = mid (find (VatesPanel::kSelect, 1)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kInter, 2)); panel.click (c.x, c.y);
        auto m2 = p.getStateCopy().work;
        CHECK (m2.interaction[1] == vates::kInterShift && m2.interaction[3] == vates::kInterShift && m2.midiMode[3] == vates::kMidiNotesQuantize,
               "Shift with MIDI in use: every channel the same MIDI mode and interaction");
        c = mid (find (VatesPanel::kCopy, 0)); panel.click (c.x, c.y);             // copy harmony 1
        c = mid (find (VatesPanel::kEditHarmony, 2)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kPaste, 0)); panel.click (c.x, c.y);            // paste into harmony 3
        bool pasted = true;
        for (int k = 0; k < 4; ++k) pasted = pasted && p.getStateCopy().work.cell[k][2].scale == m2.cell[k][0].scale && p.getStateCopy().work.cell[k][2].arpMode == m2.cell[k][0].arpMode;
        CHECK (pasted, "Copy harmony 1, Paste into harmony 3 (all four channels)");
        c = mid (find (VatesPanel::kFollow, 0)); panel.click (c.x, c.y);
        c = mid (find (VatesPanel::kSlotCell, 6)); panel.click (c.x, c.y);
        CHECK (p.view.slotTarget == 6, "slot 7 is the target");
        panel.applyMenu (VatesPanel::kSlotSave, 0, 1);
        CHECK (p.getStateCopy().current == 6 && vates::edit::matchesSlot (p.getStateCopy(), 6) && getIndex (P (p, VtParams::slot)) == 6, "Save into slot 7");
        c = mid (find (VatesPanel::kSlotCell, 1)); panel.click (c.x, c.y);
        panel.applyMenu (VatesPanel::kSlotLoad, 0, 1);
        CHECK (p.getStateCopy().current == 1 && vates::edit::sameSlot (p.getStateCopy().work, vates::factorySlot (1)), "Load slot 2");
        panel.applyMenu (VatesPanel::kFactory, 0, 1);
        CHECK (vates::edit::sameSlot (p.getStateCopy().slots[6], vates::factorySlot (6)), "Factory tables put slot 7 back");
        panel.applyMenu (VatesPanel::kBendRange, 0, 1);
        panel.applyMenu (VatesPanel::kSeed, 0, 9);
        CHECK (p.getStateCopy().routing.bendRange == 0 && p.getStateCopy().routing.seed == 9, "Bend Range Off, Arp Seed 9");
        // menus: every item of every menu can be chosen and lands in range
        const VatesPanel::Kind menus[] = { VatesPanel::kInputMenu, VatesPanel::kOutMenu, VatesPanel::kHarmonySrc, VatesPanel::kTransposeSrc,
                                           VatesPanel::kShare, VatesPanel::kHold, VatesPanel::kControl, VatesPanel::kCcRange,
                                           VatesPanel::kBendRange, VatesPanel::kSeed, VatesPanel::kClock, VatesPanel::kSlotLoad,
                                           VatesPanel::kSlotSave, VatesPanel::kFactory };
        int items = 0;
        for (auto k : menus)
            for (int a = 0; a < 4; ++a)
            {
                const auto menu = panel.buildMenu (k, a);   // kept alive while it is walked through
                juce::PopupMenu::MenuItemIterator it (menu, true);
                while (it.next()) if (it.getItem().itemID > 0) { panel.applyMenu (k, a, it.getItem().itemID); ++items; }
            }
        auto s = p.getStateCopy(); auto s2 = s; vates::clampAll (s2);
        CHECK (items > 200 && vates::serialize (s) == vates::serialize (s2), "%d menu items chosen; every setting stays in range", items);
        panel.applyMenu (VatesPanel::kInputMenu, 1, 2);  panel.applyMenu (VatesPanel::kInputMenu, 1, 220); panel.applyMenu (VatesPanel::kInputMenu, 1, 105);
        panel.applyMenu (VatesPanel::kOutMenu, 3, 9);     panel.applyMenu (VatesPanel::kControl, 0, 100);   panel.applyMenu (VatesPanel::kCcRange, 0, 2);
        panel.applyMenu (VatesPanel::kHarmonySrc, 0, 1);  panel.applyMenu (VatesPanel::kShare, 0, 2);       panel.applyMenu (VatesPanel::kHold, 0, 2);
        s = p.getStateCopy();
        CHECK (s.routing.source[1] == vates::kSrcCC && s.routing.cc[1] == 20 && s.routing.listen[1] == 5 && s.routing.out[3] == 9
               && s.routing.control == 0 && s.routing.ccLow == 48 && s.routing.ccHigh == 84 && s.routing.harmonyCC == -1
               && s.work.share == 1 && s.work.hold == 1, "menu choices land where they should");
        p.editorBeingDeleted (e.get());
    }

    // ---- Drawing cost: the fixed artwork is a stored picture; only the live areas are redrawn when something changes
    for (int z : { 1, 4 })
    {
        Proc p4; prepare (p4);
        run (p4, one (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100)), 64);
        auto e = openPanel (p4, z);
        const float s = VatesAudioProcessor::kZooms[z];
        auto& backdrop = dynamic_cast<VatesAudioProcessorEditor*> (e.get())->getPanel().getBackdrop();
        CHECK (backdrop.getCachedComponentImage() != nullptr, "zoom %.0f%%: the fixed artwork is a stored picture", s * 100.0f);
        juce::Image img (juce::Image::ARGB, e->getWidth(), e->getHeight(), true);
        juce::RectangleList<int> liveRects;
        for (const auto& a : VatesPanel::liveAreas()) liveRects.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n) {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) { juce::Graphics g (img); if (liveOnly) g.reduceClipRegion (liveRects); e->paintEntireComponent (g, true); }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 15);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 40);
        liveRects.clear();
        liveRects.add (VatesPanel::changeBounds().toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        const double change = timeIt (true, 20);
        std::printf ("drawing at zoom %.0f%%: live update while playing %.2f ms, after a harmony or setting change %.2f ms, the whole panel every time %.2f ms\n",
                     s * 100.0f, tick, change, whole);
        CHECK (change < 0.9 * whole, "zoom %.0f%%: a harmony or setting change (%.2f ms) redraws less than the whole panel (%.2f ms)", s * 100.0f, change, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 20.0, "zoom %.0f%%: the live update takes %.2f ms (limit 20 ms; 30 updates a second leave 33 ms)", s * 100.0f, tick);
        p4.editorBeingDeleted (e.get());
    }
}

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const char* name, std::function<void (Proc&)> setup, int zoom = 1) {
        Proc proc; prepare (proc);
        setup (proc);
        auto ed = openPanel (proc, zoom);
        dynamic_cast<VatesAudioProcessorEditor*> (ed.get())->getPanel().refreshNow();
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (image, os);
        proc.editorBeingDeleted (ed.get());
        std::printf ("wrote %s\n", dir.getChildFile (name).getFullPathName().toRawUTF8());
    };
    auto hold = [] (Proc& p, int note) { run (p, one (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100)), 64); };
    shoot ("panel-1-first-load.png", [] (Proc&) {});
    shoot ("panel-2-C3-held.png", [&] (Proc& p) { hold (p, 60); });
    shoot ("panel-3-harmony5-edit-ch2.png", [&] (Proc& p) {
        setIndex (P (p, VtParams::harmony), 4);
        p.editState ([] (vates::State& s) {
            s.work.cell[1][4].trsp = vates::kTrspPost; s.work.cell[1][4].gate = vates::kGateHold; s.work.cell[1][4].group = 1; s.work.cell[3][4].group = 1;
            s.work.cell[1][4].scale |= 1u << 2; s.work.cell[3][4].scale = s.work.cell[1][4].scale; });
        setIndex (P (p, VtParams::transpose), 26);
        p.view.channel = 1;
        hold (p, 64);
    });
    shoot ("panel-4-cc-input-gates.png", [&] (Proc& p) {
        p.editState ([] (vates::State& s) { s.routing.source[0] = vates::kSrcCC; s.routing.harmonyCC = 20; s.work.cell[2][0].gate = vates::kGateHold; });
        run (p, one (juce::MidiMessage::noteOn (16, 38, (juce::uint8) 100)), 64);
        hold (p, 67);
    });
    shoot ("panel-7-arpeggiator.png", [&] (Proc& p) {
        p.editState ([] (vates::State& s) { s.work.arp[0] = true; for (auto& c : s.work.cell[0]) { c.arpMode = vates::kArpSpiral; c.arpSpread = 2; } });
        setIndex (P (p, VtParams::clockIds[0]), 7);
        hold (p, 60); run (p, {}, 64); run (p, one (juce::MidiMessage::noteOff (1, 60)), 64); hold (p, 60);
    });
    shoot ("panel-8-microtuned-slot-midi.png", [&] (Proc& p) {
        p.loadSlot (8);
        p.editState ([] (vates::State& s) { s.work.midiMode[1] = vates::kMidiNotesQuantize; s.work.cell[1][0].scale = 0xFFF; });
        p.view.channel = 1; p.view.microNote = 2; p.view.slotTarget = 4;
        hold (p, 62); run (p, one (juce::MidiMessage::noteOn (2, 64, (juce::uint8) 100)), 64);
    });
    shoot ("panel-9-shift-register.png", [&] (Proc& p) {
        p.editState ([] (vates::State& s) { for (int k = 0; k < 4; ++k) s.work.midiMode[k] = vates::kMidiNotes; for (int k = 1; k < 4; ++k) s.work.interaction[k] = vates::kInterShift;
                                            for (auto& r : s.work.cell) for (auto& c : r) c.octave = 0; });
        p.view.channel = 2;
        juce::MidiBuffer b;
        int t = 0; for (int n : { 60, 64, 67, 71 }) { b.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), t); t += 120; }
        run (p, b, 512);
    });
    shoot ("panel-5-zoom-75.png", [&] (Proc& p) { hold (p, 60); }, 0);
    shoot ("panel-6-zoom-200.png", [&] (Proc& p) { hold (p, 60); }, 4);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    bool writeGolden = false;
    juce::File goldenDir (VATES_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }
    testControlList (goldenDir, writeGolden);
    if (writeGolden) return 0;
    testOldProjects (goldenDir);
    testFlags();
    testMidiPath();
    testAutomation();
    testTransportAndChanges();
    fuzz (11, false, 48000.0);
    fuzz (12, true, 44100.0);
    fuzz (13, true, 88200.0);
    fuzz (14, true, 96000.0);
    testTime();
    testMilestone2();
    testPanel();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
