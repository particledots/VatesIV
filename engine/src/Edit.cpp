#include "vates/Edit.h"

namespace vates
{
namespace edit
{
namespace
{
    int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    bool ok (int ch, int h) { return ch >= 0 && ch < kChannels && h >= 0 && h < kHarmonies; }

    // Apply f to channel ch at harmony h (or every harmony), and to the channels grouped with it there if the slot's
    // Share option covers this field.
    template <typename F>
    void apply (Slot& s, int ch, int h, bool all, Field field, F f)
    {
        if (! ok (ch, h)) return;
        for (int hh = (all ? 0 : h); hh <= (all ? kHarmonies - 1 : h); ++hh)
        {
            f (s.cell[ch][hh], hh);
            if ((int) field > (int) s.share) continue;
            for (int c = 0; c < kChannels; ++c)
                if (c != ch && grouped (s, ch, c, hh)) f (s.cell[c][hh], hh);
        }
    }

    void copyShared (const Slot& s, const Cell& from, Cell& to)
    {
        to.scale = from.scale; to.root = from.root;
        if (s.share >= kShareEdit) { to.octave = from.octave; to.trig = from.trig; to.gate = from.gate; to.trsp = from.trsp; }
        if (s.share >= kShareAll)
        {
            to.arpMode = from.arpMode; to.arpSpread = from.arpSpread;
            for (int i = 0; i < 12; ++i) to.micro[i] = from.micro[i];
        }
    }
}

bool grouped (const Slot& s, int a, int b, int h)
{
    if (a == b || ! ok (a, h) || ! ok (b, h)) return false;
    const int g = s.cell[a][h].group;
    return g != kGroupNone && s.cell[b][h].group == g;
}

void toggleNote (Slot& s, int ch, int h, int heardPc, bool all)
{
    if (! ok (ch, h)) return;
    heardPc = mod12 (heardPc);
    const bool turnOn = (heardMask (s.cell[ch][h]) & (1u << heardPc)) == 0;
    apply (s, ch, h, all, kFieldScale, [&] (Cell& c, int) {
        const unsigned bit = 1u << mod12 (heardPc - c.root);
        c.scale = (uint16_t) (turnOn ? (c.scale | bit) : (c.scale & ~bit));
    });
}

void setRoot (Slot& s, int ch, int h, int v, bool all)    { v = clampi (v, 0, 11); apply (s, ch, h, all, kFieldScale, [v] (Cell& c, int) { c.root = (int8_t) v; }); }
void setOctave (Slot& s, int ch, int h, int v, bool all)  { v = clampi (v, -3, 3); apply (s, ch, h, all, kFieldEdit, [v] (Cell& c, int) { c.octave = (int8_t) v; }); }
void setTrig (Slot& s, int ch, int h, int v, bool all)    { v = clampi (v, 0, 1);  apply (s, ch, h, all, kFieldEdit, [v] (Cell& c, int) { c.trig = (uint8_t) v; }); }
void setGate (Slot& s, int ch, int h, int v, bool all)    { v = clampi (v, 0, 2);  apply (s, ch, h, all, kFieldEdit, [v] (Cell& c, int) { c.gate = (uint8_t) v; }); }
void setTrsp (Slot& s, int ch, int h, int v, bool all)    { v = clampi (v, 0, 3);  apply (s, ch, h, all, kFieldEdit, [v] (Cell& c, int) { c.trsp = (uint8_t) v; }); }
void setArpMode (Slot& s, int ch, int h, int v, bool all) { v = clampi (v, 0, kNumArpModes - 1); apply (s, ch, h, all, kFieldAll, [v] (Cell& c, int) { c.arpMode = (uint8_t) v; }); }
void setSpread (Slot& s, int ch, int h, int v, bool all)  { v = clampi (v, 1, 4);  apply (s, ch, h, all, kFieldAll, [v] (Cell& c, int) { c.arpSpread = (uint8_t) v; }); }
void setMicro (Slot& s, int ch, int h, int pc, int cents, bool all)
{
    cents = clampi (cents, -50, 50); pc = mod12 (pc);
    apply (s, ch, h, all, kFieldAll, [=] (Cell& c, int) { c.micro[pc] = (int8_t) cents; });
}

void clearMicro (Slot& s, int ch, int h, bool all)
{
    apply (s, ch, h, all, kFieldAll, [] (Cell& c, int) { for (auto& m : c.micro) m = 0; });
}

void setArp (Slot& s, int ch, bool on) { if (ch >= 0 && ch < kChannels) s.arp[ch] = on; }

void setMidiMode (Slot& s, int ch, int mode)
{
    if (ch < 0 || ch >= kChannels) return;
    mode = clampi (mode, 0, 3);
    if (s.midiMode[ch] == mode) return;
    s.midiMode[ch] = (uint8_t) mode;
    bool anyInter = false;
    for (int k = 1; k < kChannels; ++k) anyInter = anyInter || s.interaction[k] != kInterNone;
    if (anyInter)
        for (auto& i : s.interaction) i = kInterNone;
}

void setInteraction (Slot& s, int ch, int v)
{
    if (ch < 1 || ch >= kChannels) return;
    v = clampi (v, 0, 2);
    bool anyMidi = false;
    for (int k = 0; k < kChannels; ++k) anyMidi = anyMidi || s.midiMode[k] != kMidiOff;
    if (! anyMidi) { s.interaction[ch] = (uint8_t) v; return; }
    if (v == kInterNone) { for (auto& i : s.interaction) i = kInterNone; return; }
    uint8_t m = s.midiMode[ch];                     // this channel's MIDI mode, or else the first one in use
    for (int k = 0; k < kChannels && m == kMidiOff; ++k) m = s.midiMode[k];
    for (auto& x : s.midiMode) x = m;
    s.interaction[0] = kInterNone;
    for (int k = 1; k < kChannels; ++k) s.interaction[k] = (uint8_t) v;
}

void pasteHarmony (Slot& s, int h, const Cell (&from)[kChannels], bool all)
{
    if (h < 0 || h >= kHarmonies) return;
    Cell src[kChannels];
    for (int k = 0; k < kChannels; ++k) src[k] = from[k];
    for (int hh = (all ? 0 : h); hh <= (all ? kHarmonies - 1 : h); ++hh)
        for (int k = 0; k < kChannels; ++k) s.cell[k][hh] = src[k];
}

void loadSlot (State& st, int i)
{
    if (i < 0 || i >= kSlots) return;
    st.work = st.slots[i];
    st.current = (uint8_t) i;
}

void saveSlot (State& st, int i)
{
    if (i < 0 || i >= kSlots) return;
    st.slots[i] = st.work;
    st.current = (uint8_t) i;
}

void factoryReset (State& st)
{
    for (int i = 0; i < kSlots; ++i) st.slots[i] = factorySlot (i);
}

bool matchesSlot (const State& st, int i)
{
    if (i < 0 || i >= kSlots) return false;
    return sameSlot (st.work, st.slots[i]);
}

bool sameSlot (const Slot& a, const Slot& b)
{
    for (int k = 0; k < kChannels; ++k)
    {
        if (a.arp[k] != b.arp[k] || a.interaction[k] != b.interaction[k] || a.midiMode[k] != b.midiMode[k]) return false;
        for (int h = 0; h < kHarmonies; ++h)
        {
            const Cell& x = a.cell[k][h]; const Cell& y = b.cell[k][h];
            if (x.scale != y.scale || x.root != y.root || x.octave != y.octave || x.trig != y.trig || x.gate != y.gate
                || x.trsp != y.trsp || x.group != y.group || x.arpMode != y.arpMode || x.arpSpread != y.arpSpread) return false;
            for (int m = 0; m < 12; ++m) if (x.micro[m] != y.micro[m]) return false;
        }
    }
    return a.share == b.share && a.hold == b.hold;
}

void setGroup (Slot& s, int ch, int h, int g, bool all)
{
    if (! ok (ch, h)) return;
    g = clampi (g, 0, 2);
    for (int hh = (all ? 0 : h); hh <= (all ? kHarmonies - 1 : h); ++hh)
    {
        s.cell[ch][hh].group = (uint8_t) g;
        if (g == kGroupNone) continue;
        for (int c = 0; c < kChannels; ++c)
            if (c != ch && s.cell[c][hh].group == g) { copyShared (s, s.cell[c][hh], s.cell[ch][hh]); break; }
    }
}

void setShare (Slot& s, int v) { s.share = (uint8_t) clampi (v, 0, 2); }
void setHold (Slot& s, int v)  { s.hold = (uint8_t) clampi (v, 0, 1); }
}
}
