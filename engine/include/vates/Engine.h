// Vates IV engine: four quantizer channels playing MIDI notes. Plain C++17, no JUCE, no allocation while playing.
//
// How it plays (also in the README):
//   - Each channel's input is Notes (the newest held key on its Listen channel, like a CV from a MIDI-to-CV converter),
//     CC (a 14-bit CC pair spread over the CC range; plays while Logic plays) or Empty.
//   - The input value is held by the channel's Gate setting: Off = follows the input; Hold = Track & Hold (follows only
//     while its gate is high) or Sample & Hold (takes the input at each rising gate), as the slot's Hold option says.
//     A key pressed while the hold does not let it through stays silent until it does (the Expand guide's rule);
//     releasing the keys always ends the note.
//   - The held value is moved (Transpose Pre), quantized to the channel's scale at the playing harmony (nearest note
//     of the scale as heard, i.e. moved by Root; a tie goes down), moved again (Post, or by whole octaves), and moved by
//     Octave. An empty scale is silent.
//   - A new note is sent only when the result changes. Trigger "every change" ends the old note then starts the new
//     one; "legato" starts the new one first. At most one new note per channel every 2 ms (a change inside that time is
//     played when it ends; note-offs are never delayed).
//   - Everything is worked out again whenever something changes (a key, a CC, a gate, the harmony, the transpose, a
//     setting from the panel), at the exact sample of the change.
//   - Control keys (on the control channel, never heard): C1-D#1 (36-39) gates 1-4; C2-G2 (48-55) harmony 1-8 while
//     held; C3-C5 (60-84) transpose while held, C4 = 0. Harmony CC / Transpose CC (any MIDI channel) replace the knobs.
//   - Stop, a jump of the playhead (also the cycle), bypass, Logic resetting the plugin and All Notes Off / All Sound
//     Off end every note at once and forget held keys, gates and holds.
//   - A cycle that goes round inside a block does that at the sample where it goes round, before the new pass's events.
//     A note-on in the last 2 ms before the cycle's end is already the new pass's first (rounding).
//   - Note-offs always come from what was sent. Two channels on the same MIDI channel and pitch share one counted note.
//   - Messages the plugin does not use pass on unchanged, in order (notes on channels no input listens to, other CCs,
//     pitch bend, pressure, program changes, system messages). A note that went past keeps passing until released.
//   From 0.2.0 (details in the README):
//   - MIDI modes: MIDI channels 1-4 belong to channels 1-4 (Scale from MIDI / Notes / Notes + quantize); those keys never
//     reach the routed inputs. Interactions: Normalise (a silent input follows the previous channel), Shift (by gate 1,
//     or by note-ons in the Notes modes).
//   - Arpeggiators: the heard scale from the input's octave over Spread octaves; a step per incoming note, or on the
//     song-position grid of the channel's Clock (posAt: one cycle back after the cycle's turn). The step's note is kept
//     until the next step. Random: splitmix of seed, channel and song position (or step number when stopped).
//   - Microtuning: pitch bend before the note on its MIDI channel (the newest note's channel owner), sent again before
//     every tuned note (0.2.1), back to the centre whenever everything ends or the channel is no longer used.

#pragma once
#include "vates/Types.h"
#include <cstdint>

namespace vates
{
    // The automatable controls (Logic parameters), read every block.
    struct Settings
    {
        int  harmony = 0;                         // 0..7 (the Harmony knob)
        int  transpose = 0;                       // -24..+24 semitones (the Transpose knob)
        bool on[kChannels] { true, true, true, true };
        int  slot = 0;                            // 0..9 (loaded by the plugin, not by the engine)
        int  clock[kChannels] {};                 // index into kClockQuarters (arpeggiator channels)
    };

    struct Transport
    {
        bool   playing = false;
        bool   havePpq = false;
        double ppq = 0.0;
        double bpm = 120.0;
        bool   looping = false;                   // Logic's cycle is on
        double loopStart = 0.0, loopEnd = 0.0;    // in quarter notes
    };

    // One incoming MIDI message. Messages that are not 1-3 byte channel messages are given with isShort = false and
    // always pass on.
    struct InEvent
    {
        int     offset = 0;
        uint8_t status = 0, d1 = 0, d2 = 0;
        bool    isShort = true;
    };

    struct Sink
    {
        virtual ~Sink() = default;
        // A message made by the engine: 0x80 note-off / 0x90 note-on / 0xE0 pitch bend (d1 = low 7 bits, d2 = high)
        // (| channel 0..15).
        virtual void send (int offset, int status, int d1, int d2) = 0;
        // Pass incoming event number index on unchanged (at its own sample position).
        virtual void pass (int index) = 0;
    };

    // What the panel shows.
    struct View
    {
        int  outPitch[kChannels] { -1, -1, -1, -1 };
        int  outChannel[kChannels] { 0, 1, 2, 3 };
        bool inActive[kChannels] {};
        bool gate[kChannels] {};
        int  harmony = 0;                 // playing harmony 0..7
        int  harmonyFrom = 0;             // 0 knob, 1 key, 2 CC
        int  transpose = 0;               // semitones, knob/CC + keys
        int  outCents[kChannels] {};      // microtuning of the sounding note
    };

    // The pure maths (tested on their own).
    // The nearest note of the cell's heard scale to x (a MIDI note number, may be fractional, may be outside 0..127);
    // a tie goes down. kNoNote for an empty scale.
    inline constexpr int kNoNote = -100000;
    int quantize (const Cell&, double x);
    // The note a channel plays for input value x with this transpose amount: Pre / quantize / Post or Octave / Octave
    // setting, then brought into 0..127 by whole octaves. -1 for an empty scale.
    int channelNote (const Cell&, double x, int transpose);

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate);                 // forgets everything of its own (call after its notes were ended)
        void setProgram (const Slot& work, const Routing& routing);
        void requestReset() { pendingReset_ = true; }     // the next block starts by ending every note

        void process (const Settings&, const Transport&, const InEvent* events, int numEvents, int numSamples,
                      bool bypassed, Sink&);

        const View& view() const { return view_; }
        int  soundingCount() const;                       // output pitches switched on
        bool isSounding (int channel, int pitch) const { return count_[channel & 15][pitch & 127] > 0; }
        int  limitSamples() const { return limit_; }
        int  lastBend (int midiCh) const { return lastBend_[midiCh & 15]; }

        // Scales set by MIDI (MIDI mode "Scale"): the engine changes its own copy at once; the plugin copies these
        // changes into its saved state with takeScaleEdits (they are kept over setProgram until then).
        bool scaleEdited() const { return scaleDirty_ != 0; }
        void takeScaleEdits (Slot& work);

    private:
        struct Key { uint8_t ch, note, vel; uint32_t stamp; };
        struct Input                                       // a channel's input keys or CC (and how many note-ons came)
        {
            Key  stack[16]; int n = 0;                     // held keys, oldest first
            int  msb = 0, lsb = 0; bool seen = false, lsbSeen = false;
            int  ons = 0;                                  // note-ons since the last evaluation (arpeggiator clocks)
        };
        struct Chan
        {
            bool   gate = false, rise = false;
            bool   valid = false; double held = 0.0; int heldSrc = -1, heldKey = -1;
            int    outPitch = -1, outCh = 0, vel = 100, outPc = -1;
            bool   pending = false; int64_t wake = 0;
            int64_t lastOn = -1000000000;
        };
        struct Reg { bool valid = false; double value = 0.0; int vel = 100; };
        struct Arp
        {
            bool    active = false, keyed = false, resetNext = false;
            int     clock = -1;                           // the clock it was started with
            int64_t steps = -1;                           // "In notes": steps since the start (-1 = none yet)
            int64_t lastGrid = 0, origin = 0, lastPos = 0;
            int     note = -1, pc = -1;                   // the latched step
        };
        struct Eff                                         // a channel's input after the channel interactions
        {
            bool active = false, keyed = false, shifted = false;
            double value = 0.0; int vel = 100; uint32_t stamp = 0; int clocks = 0;
            int src = -1, key = -1;                       // which input / key (for the MIDI-to-note release rule)
        };
        struct CcIn { int msb = 0, lsb = 0; bool seen = false, lsbSeen = false; };

        Slot     slot_;
        Routing  routing_;
        Settings settings_;
        Input    in_[kChannels];          // routed inputs (MIDI modes Off and Scale)
        Input    midi_[kChannels];        // keys on MIDI channels 1-4 (MIDI-to-note modes)
        Chan     ch_[kChannels];
        Reg      reg_[kChannels]; int regClocks_[kChannels] {};
        Arp      arp_[kChannels];
        uint64_t scaleKeys_[kChannels][2] {}; uint16_t scaleMask_[kChannels] {}; int scaleH_[kChannels] { -1, -1, -1, -1 };
        uint32_t scaleDirty_ = 0;
        uint16_t scaleEdit_[kChannels][kHarmonies] {};
        CcIn     harmonyCc_, transposeCc_;
        uint8_t  harmKeys_[8]; int nHarm_ = 0;
        uint8_t  trspKeys_[25]; int nTrsp_ = 0;
        uint8_t  passThru_[16][128];      // note-ons passed on and not yet released, per key
        uint16_t count_[16][128];
        int      lastBend_[16]; bool bent_[16]; int bendOwner_[16];
        int64_t  lineAt_[kChannels];      // the grid line at the sample being evaluated (or kNoLine)
        uint32_t stamp_ = 0;
        View     view_;
        double   sampleRate_ = 48000.0;
        int      limit_ = 96;
        int64_t  now_ = 0;
        bool     playing_ = false, wasPlaying_ = false, wasBypassed_ = false, pendingReset_ = false;
        bool     haveExpected_ = false; double expectedPpq_ = 0.0;
        bool     justWrapped_ = false;    // the cycle went round inside the last block
        bool     turnDone_ = false;       // the coming turn of the cycle is already dealt with (an early note-on)
        // this block's song position: posAt (t) = ppq + t * perSample (- the cycle's length from shiftFrom)
        bool     timed_ = false; double blkPpq_ = 0.0, blkPs_ = 0.0, loopLen_ = 0.0, bpm_ = 120.0; int shiftFrom_ = 1 << 30;

        bool listens (int k, int midiCh) const;
        bool listenedByAny (int midiCh) const;
        bool midiNotes (int k) const { return slot_.midiMode[k] == kMidiNotes || slot_.midiMode[k] == kMidiNotesQuantize; }
        int  midiOwner (int midiCh, bool isControl) const;   // the channel whose MIDI mode takes this MIDI channel, or -1
        void resetInputs();
        void allOff (int t, Sink&);
        void recentre (int m, int t, Sink&);
        void sendBend (int m, int v, int t, Sink&);
        int  bendValue (int cents) const;
        void noteOut (int k, int pitch, int midiCh, int vel, int cents, int t, Sink&);
        void noteEnd (int k, int t, Sink&);
        void handle (const InEvent&, int index, int t, Sink&);
        void controlKey (int note, bool down);
        void pushReg (int k, double value, int vel);
        void writeScale (int k, int h);
        Eff  ownInput (int k) const;
        void evaluate (int t, Sink&);
        int  arpNote (int k, const Cell&, double base, int64_t pos, uint64_t randKey, int trsp, int& pc) const;
        void arpStep (int k, const Cell&, double base, int64_t pos, uint64_t randKey, int trsp);
        double posAt (int t) const { return blkPpq_ + t * blkPs_ - (t >= shiftFrom_ ? loopLen_ : 0.0); }
        int  nextLine (int k, int from, int last, int64_t& grid) const;
        int  playingHarmony (int& from) const;
        int  transposeAmount() const;
        static int ccValue (int msb, int lsb, bool lsbSeen) { return lsbSeen ? msb * 128 + lsb : msb * 128; }
    };
}
