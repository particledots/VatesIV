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
