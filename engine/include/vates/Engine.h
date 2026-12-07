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
        int  slot = 0;                            // M2
        int  clock[kChannels] {};                 // M2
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
        // A message made by the engine: 0x80 note-off / 0x90 note-on (| channel 0..15).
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

    private:
        struct Key { uint8_t ch, note, vel; };
        struct Input
        {
            Key  stack[16]; int n = 0;                     // held keys, oldest first
            int  msb = 0, lsb = 0; bool seen = false, lsbSeen = false;
        };
        struct Chan
        {
            bool   gate = false, rise = false;
            bool   valid = false; double held = 0.0;
            int    outPitch = -1, outCh = 0, vel = 100;
            bool   pending = false; int64_t wake = 0;
            int64_t lastOn = -1000000000;
        };
        struct CcIn { int msb = 0, lsb = 0; bool seen = false, lsbSeen = false; };

        Slot     slot_;
        Routing  routing_;
        Settings settings_;
        Input    in_[kChannels];
        Chan     ch_[kChannels];
        CcIn     harmonyCc_, transposeCc_;
        uint8_t  harmKeys_[8]; int nHarm_ = 0;
        uint8_t  trspKeys_[25]; int nTrsp_ = 0;
        uint8_t  passThru_[16][128];      // note-ons passed on and not yet released, per key
        uint16_t count_[16][128];
        View     view_;
        double   sampleRate_ = 48000.0;
        int      limit_ = 96;
        int64_t  now_ = 0;
        bool     playing_ = false, wasPlaying_ = false, wasBypassed_ = false, pendingReset_ = false;
        bool     haveExpected_ = false; double expectedPpq_ = 0.0;
        bool     justWrapped_ = false;    // the cycle went round inside the last block
        bool     turnDone_ = false;       // the coming turn of the cycle is already dealt with (an early note-on)

        bool listens (int k, int midiCh) const;
        bool listenedByAny (int midiCh) const;
        void resetInputs();
        void allOff (int t, Sink&);
        void noteOut (int k, int pitch, int midiCh, int vel, int t, Sink&);
        void noteEnd (int k, int t, Sink&);
        void handle (const InEvent&, int index, int t, Sink&);
        void controlKey (int note, bool down);
        void evaluate (int t, Sink&);
        int  playingHarmony (int& from) const;
        int  transposeAmount() const;
        static int ccValue (int msb, int lsb, bool lsbSeen) { return lsbSeen ? msb * 128 + lsb : msb * 128; }
    };
}
