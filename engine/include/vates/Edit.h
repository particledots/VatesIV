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
    void setArpMode (Slot&, int ch, int h, int mode, bool allHarmonies);
    void setSpread  (Slot&, int ch, int h, int spread, bool allHarmonies);
    void setMicro   (Slot&, int ch, int h, int pc, int cents, bool allHarmonies);

    void clearMicro (Slot&, int ch, int h, bool allHarmonies);              // all 12 notes back to 0 cents

    // Channel-wide settings (all harmonies).
    void setArp (Slot&, int ch, bool on);
    // The Expand guide's rule: channel interactions need every channel in the same MIDI mode. Changing a MIDI mode while
    // an interaction is on switches every interaction off; switching an interaction on while a channel uses MIDI sets
    // every channel to this channel's MIDI mode and every channel 2-4 to the same interaction.
    void setMidiMode (Slot&, int ch, int mode);
    void setInteraction (Slot&, int ch, int inter);   // ch 1..3 (channel 1 has none)

    // Paste a copied harmony (all four channels, every setting) into harmony h, or into every harmony.
    void pasteHarmony (Slot&, int h, const Cell (&from)[kChannels], bool allHarmonies);

    // Slots.
    void loadSlot (State&, int i);            // the slot becomes what plays
    void saveSlot (State&, int i);            // what plays is stored in the slot
    void factoryReset (State&);               // the 10 slots go back to the factory tables (what plays is unchanged)
    bool matchesSlot (const State&, int i);   // what plays is the same as slot i
    bool sameSlot (const Slot&, const Slot&);

    // Is channel b grouped with channel a at harmony h (a != b)?
    bool grouped (const Slot&, int a, int b, int h);
}
}
