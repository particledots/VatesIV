// Vates IV: editing a slot (what the panel's keyboard and Edit section do). Plain C++17.
//
// Grouping (the module's "hold a channel button and press another"): grouped channels share settings at that harmony.
// What they share follows the slot's Share option: Scales (scale and root), Scales + Edit (+ octave, trigger, gate,
// transpose), Everything (+ microtuning, arpeggiator mode and spread). An edit to one channel is copied to every other
// channel of its group at that harmony. A channel that joins a group takes the shared settings of the group's lowest
// channel. allHarmonies = the module's "hold the channel button while editing": the edit applies at every harmony.
// The group a channel is in is set per harmony and is never itself copied.

#pragma once
#include "vates/Types.h"

namespace vates
{
namespace edit
{
    enum Field { kFieldScale = 0, kFieldEdit = 1, kFieldAll = 2 };   // compared with Slot::share

    // Switch a heard pitch class (0..11, after Root) on or off. With allHarmonies, the new state (on or off, decided at
    // this harmony) is set at every harmony.
    void toggleNote (Slot&, int ch, int h, int heardPc, bool allHarmonies);
    void setRoot    (Slot&, int ch, int h, int root, bool allHarmonies);     // 0..11
    void setOctave  (Slot&, int ch, int h, int octave, bool allHarmonies);   // -3..+3
    void setTrig    (Slot&, int ch, int h, int trig, bool allHarmonies);
    void setGate    (Slot&, int ch, int h, int gate, bool allHarmonies);
    void setTrsp    (Slot&, int ch, int h, int trsp, bool allHarmonies);
    void setGroup   (Slot&, int ch, int h, int group, bool allHarmonies);
    void setShare   (Slot&, int share);
    void setHold    (Slot&, int hold);
    // Milestone 2 (stored from 0.1.0)
    void setArpMode (Slot&, int ch, int h, int mode, bool allHarmonies);
    void setSpread  (Slot&, int ch, int h, int spread, bool allHarmonies);
    void setMicro   (Slot&, int ch, int h, int pc, int cents, bool allHarmonies);

    // Is channel b grouped with channel a at harmony h (a != b)?
    bool grouped (const Slot&, int a, int b, int h);
}
}
