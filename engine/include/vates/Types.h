// Vates IV: what is stored. Plain C++17, no JUCE.
//
// The layout below was fixed in 0.1.0 for both milestones (the milestone 2 fields were saved from the first build).
// Values are kept in range by every function that writes them (see State.cpp: clampAll).

#pragma once
#include <cstdint>
#include <string>

namespace vates
{
    inline constexpr int kChannels  = 4;
    inline constexpr int kHarmonies = 8;
    inline constexpr int kSlots     = 10;

    enum Trig     { kTrigEvery = 0, kTrigLegato = 1 };                       // every change re-strikes / legato
    enum GateMode { kGateOff = 0, kGateHold = 1, kGateReset = 2 };           // Reset: arpeggiator channels
    enum Trsp     { kTrspOff = 0, kTrspOct = 1, kTrspPre = 2, kTrspPost = 3 };
    enum Group    { kGroupNone = 0, kGroupA = 1, kGroupB = 2 };
    enum ArpMode  { kArpUp = 0, kArpDown, kArpPendulum, kArpSpiral, kArpRandom, kNumArpModes };
    enum Inter    { kInterNone = 0, kInterNormalise = 1, kInterShift = 2 };
    enum MidiMode { kMidiOff = 0, kMidiScale = 1, kMidiNotes = 2, kMidiNotesQuantize = 3 }; 
    enum Share    { kShareScales = 0, kShareEdit = 1, kShareAll = 2 };       // what grouped channels share
    enum HoldMode { kHoldTrack = 0, kHoldSample = 1 };
    enum Source   { kSrcNotes = 0, kSrcCC = 1, kSrcEmpty = 2 };

    // Bend Range menu: index -> semitones (0 = no pitch bend at all).
    inline constexpr int kNumBendRanges = 6;
    inline constexpr int kBendRanges[kNumBendRanges] = { 0, 2, 12, 24, 48, 96 };

    // One channel at one harmony.
    struct Cell
    {
        uint16_t scale = 0;          // bit n = pitch class n (before Root), 0 = empty scale (the channel is silent)
        int8_t   root = 0;           // 0..11: the scale moved up by semitones
        int8_t   octave = 0;         // -3..+3
        uint8_t  trig = kTrigEvery;
        uint8_t  gate = kGateOff;
        uint8_t  trsp = kTrspOff;
        uint8_t  group = kGroupNone;
        uint8_t  arpMode = kArpUp;
        uint8_t  arpSpread = 1;      // 1..4 octaves
        int8_t   micro[12] {};       // cents, -50..+50, per heard pitch class
    };

    // A memory slot: everything the module keeps in one slot.
    struct Slot
    {
        Cell    cell[kChannels][kHarmonies];
        bool    arp[kChannels] {};                     // the channel is an arpeggiator (all harmonies)
        uint8_t interaction[kChannels] {};             // channels 2-4 (channel 1 is always None)
        uint8_t midiMode[kChannels] {};
        uint8_t share = kShareScales;
        uint8_t hold  = kHoldTrack;
    };

    // How the plugin is connected in Logic (not part of a slot).
    struct Routing
    {
        uint8_t source[kChannels] { kSrcNotes, kSrcNotes, kSrcNotes, kSrcNotes };
        uint8_t listen[kChannels] { 0, 0, 0, 0 };      // 0 = any MIDI channel, 1..16
        uint8_t cc[kChannels]     { 20, 21, 22, 23 };  // coarse CC 0..31 (fine = +32); Ogdoad LFO 1-4
        uint8_t out[kChannels]    { 1, 2, 3, 4 };      // MIDI channel 1..16
        uint8_t control = 16;                          // 0 = off, 1..16: the control keys' channel
        uint8_t ccLow = 36, ccHigh = 96;               // the CC range is spread over these notes (C1..C6)
        int8_t  harmonyCC = -1, transposeCC = -1;      // -1 = off, 0..31
        uint8_t bendRange = 4;                         // index into kBendRanges (48)
        uint16_t seed = 1;                             // 1..9999
        uint8_t ccVelocity = 100;                      // 1..127
    };

    struct State
    {
        Slot    work;                 // the current state (what plays)
        Slot    slots[kSlots];        // the 10 memory slots
        uint8_t current = 0;          // 0..9: the slot last loaded or saved
        Routing routing;
    };

    // The default slot (first load): "Diatonic major degrees" (my reading; see the README).
    //   channel 1 = the C major scale (the melody), channels 2-4 = root (an octave down), third and fifth of each degree;
    //   harmonies 1-8 = I ii iii IV V vi vii° I.
    Slot defaultSlot();
    State defaultState();

    // The factory tables (Factory.cpp): slot i of a new plugin, and its name.
    Slot factorySlot (int i);
    const char* factoryName (int i);

    // The Clock menu: index -> length of one step in quarter notes (0 = "In notes": each incoming note is a step).
    inline constexpr int kNumClocks = 11;
    inline constexpr double kClockQuarters[kNumClocks] = { 0.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0 };

    // Saved state as text (versioned, line based). parse() refuses anything without the header and keeps every value
    // in range; unknown lines are ignored (so a later version's state still loads the parts it knows).
    std::string serialize (const State&);
    bool parse (const std::string& text, State& out);
    void clampAll (State&);

    inline int mod12 (int x) { return ((x % 12) + 12) % 12; }
    // The scale as heard: the stored scale moved up by Root.
    inline uint16_t heardMask (const Cell& c)
    {
        const int r = mod12 (c.root);
        const unsigned m = c.scale & 0xFFFu;
        return (uint16_t) (((m << r) | (m >> (12 - r))) & 0xFFFu);
    }
}
