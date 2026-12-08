# Vates IV

An original AU MIDI effect for Logic Pro: a four-channel programmable quantizer with eight harmonies, inspired by the
Shakmat Bard Quartet and its Bard Quartet Expand. It is not a copy, contains no Shakmat code or artwork, and is not
affiliated with Shakmat. No Shakmat source code is published; the manuals and the Expand's MIDI implementation guide were
used only to understand what the controls do. By particledots.

Status: **finished (version 0.2.1).** Both milestones are tested in Logic and working: milestone 1 on both Macs,
milestone 2 on the Intel Mac.

## Using it

Put Vates IV in a **MIDI FX slot** above any instrument and hold one key: four channels quantize it, each to its own
scale, and play four notes on MIDI channels 1 to 4. Turn **Harmony** (1 to 8) for the next chord.

First load is the table "Diatonic major degrees" (my reading of the module's factory table of that name): channel 1 plays
your note in C major (the melody), channels 2 to 4 play the root (an octave down), third and fifth of each degree.
Harmonies 1 to 8 are I ii iii IV V vi vii° I. C3 gives C3 · C2 · E3 · G2; at Harmony 5 the same key gives C3 · G1 · B2 · D3.

Note names follow Logic (C3 = middle C, note 60).

### The panel

- **Inputs.** Each channel's input is **Notes** (the newest held key on the Listen channel, Any by default), **CC** (a
  14-bit CC pair: coarse 0 to 31, fine = coarse + 32, spread over the CC Range) or **Empty**. With all four on Notes and
  Any, one key feeds all four. The IN lamp lights while the input is playing; the GATE lamp shows the channel's gate.
- **Quantizer.** One row per channel at the playing harmony: its scale (lit keys, the playing note bright), the note it
  plays, Octave, Root, Trig (lit = every change), Gate (lit = Hold or Reset), Transpose mode, Arp (lit = the channel is
  an arpeggiator) and Group. Click a row to edit that channel.
- **Outputs.** Click a lamp to switch a channel on or off (also automatable). Each channel has its own MIDI channel.
  **Bend** shows the microtuning of the sounding note in cents; the caption shows the Bend Range.
- **Harmony.** The Harmony knob (automatable) with the playing harmony lit. **KNOB / CC n** under it: Harmony can follow a
  CC instead (the knob is then dimmed). The **Transpose** knob (automatable, -24 to +24 semitones) is dimmed while no
  channel uses Transpose at the playing harmony. **Edit harmony** 1 to 8: the harmony the keyboard and Edit section show;
  with **Follow** on it is always the playing one (the module's "pot freeze" is choosing another one).
- **Keyboard.** Click a key to add or remove that note from the selected channel's scale at the edit harmony. **All
  harmonies** applies the click (and every Edit setting) to every harmony. **Root** (0 to 11) moves the scale up by
  semitones; the keys always show the scale as heard. An empty scale makes the channel silent.
- **Edit** (selected channel, edit harmony): Octave -3 to +3; Trigger: **every change** ends the old note and starts the
  new one, **legato** starts the new one first (a mono legato synth glides); Gate: Off, **Hold** (held by its gate,
  see Options > Hold) or **Reset** (arpeggiator channels: each rise of the gate starts the arpeggio again from its first
  note); Transpose: Off, Octave (the transpose amount to the nearest octave), Pre (before quantizing),
  Post (after); Group: None, A or B.
- **Options.** **Groups share**: Scales (scale and root), + Edit (also octave, trigger, gate, transpose), All (also
  microtuning and arpeggiator mode and spread). A channel joining a group takes the settings of the group's lowest channel;
  an edit to one channel of a group goes to all of them, at that harmony. **Hold**: Track (follows the input while the
  gate is high) or Sample (takes the input at each rising gate). **Control keys**: the MIDI channel of the control keys
  (default 16, or Off). **CC range**: the notes the CC range is spread over (default C1 to C6). **Bend Range**: the
  pitch bend range set in your instrument (default 48 semitones; Off = no pitch bend and no microtuning). **Arp Seed**:
  which random sequence the Random arpeggiators play (1 to 32).
- **Arpeggiator** (selected channel): **Arp on channel n** turns the channel into an arpeggiator at every harmony;
  Mode and Spread are per harmony; **Clock** (automatable, per channel) is In notes or a note length on Logic's tempo.
- **Microtuning** (selected channel, edit harmony): click one of the 12 notes, then turn the **Cents** knob (-50 to +50;
  double-click for 0). A dot under a note means it is tuned. **Clear** sets all 12 back to 0. Dimmed while Bend Range
  is Off or the channel is in MIDI mode Notes.
- **MIDI (Expand)** (selected channel): Mode Off, **Scale from MIDI**, **Notes**, **Notes + quantize**, and the channel
  **Interaction** (None, Normalise, Shift; channels 2 to 4). A line underneath says what the choice does.
- **Slots**: the current slot (lit) and whether what plays is still the same as it (Saved / Changed). Click a cell to
  choose the slot **Load** and **Save** act on (outlined); both ask first. **Copy** and **Paste** copy the edit harmony
  (all four channels) to another harmony (or to every harmony with All harmonies on). **Factory tables** puts the 10
  factory tables back into the slots (what plays stays). The line underneath names the chosen slot's factory table, or
  says "Your own".
- **Zoom** (top right): 75 to 200 %, saved with the project.

### Control keys (on the control channel, default 16; never heard)

| Keys | What they do |
|---|---|
| C1, C#1, D1, D#1 (notes 36 to 39) | Gates 1 to 4 (held = high). Ogdoad's trigger notes are exactly these on channel 16. |
| C2 to G2 (48 to 55) | Harmony 1 to 8 while held; with none held the knob (or Harmony CC) decides. |
| C3 to C5 (60 to 84) | Transpose while held, C4 = 0 (so -12 to +12), added to the Transpose knob (or Transpose CC). |

Harmony CC and Transpose CC listen on any MIDI channel; Transpose CC spans -24 to +24 semitones.

### CC inputs (Ogdoad, Tetrad, Strange Drift)

Put the LFO plugin in the MIDI FX slot above Vates IV, set an input to **CC** and choose the coarse number: for example CC
20 is Ogdoad LFO 1, CC 2 is Tetrad A's sine, CC 106 is out of range (0 to 31 only; Strange Drift's outputs cannot be used
directly). A CC channel plays while Logic plays, with velocity 100, and is silent when Logic is stopped. 7-bit CCs work
too (spread over the whole range).

### Arpeggiators

- An arpeggiator channel plays the notes of its scale (as heard) starting from the octave of its input note, over Spread
  octaves (1 to 4), in the chosen order: **Up**, **Down**, **Pendulum** (up and down without repeating the ends),
  **Spiral** (lowest, highest, second lowest, second highest ...) or **Random**. Transpose Pre moves the input before
  that; Post or Octave move the notes after; then Octave.
- **Clock In notes**: each incoming note at the channel's input is one step (the module's trigger at its CV input).
  The first note after a reset is the first step. Between keys the arpeggio remembers where it was.
- **Clock on Logic's tempo** (1/1 to 1/32T): the first note sounds at the key press, then one step on every line of
  that note length in the bar, sample-accurate, while Logic plays. Releasing the key ends it. With Logic stopped it
  holds its first note. A CC input steps on the bar lines from the bar's start while Logic plays.
- **Random** is seeded (Arp Seed) and tied to the song position: the same bars play the same notes on every pass of
  the cycle and in every bounce, until you change a setting.
- Stop, a jump of the playhead, each pass of the cycle, bypass and All Notes Off end the arpeggio and start it again
  from its first note.
- A step that gives the same note as the one sounding sends nothing (the module's trigger: only a change re-strikes).
  An empty scale is silent.

### Microtuning and Logic's instruments

Each of the 12 notes can be detuned by up to 50 cents, per channel and harmony. Vates IV sends it as pitch bend on the
channel's MIDI channel, just before every tuned note (and again at once if you turn the knob while it sounds). When a
channel stops using a MIDI channel, at stop, bypass, reset and All Notes Off, the bend goes back to the centre. No pitch
bend is sent while nothing is tuned.

**Bend Range in Vates IV must equal the pitch bend range the instrument is using.** Logic's instruments have two:

- **MIDI Mono Mode on** uses **Mono Mode Bend Range** (extended parameters: the small triangle at the bottom left of the
  instrument). Set it to 48 and leave Vates IV at 48.
- **MIDI Mono Mode off** uses the instrument's ordinary pitch bend range (Retro Synth: **Bend**, under its Settings
  label), not the Mono Mode one. Set both that and Vates IV's Bend Range to the same number, for example 2. If they
  differ the tuning comes out the wrong size: 48 in Vates IV against 2 in the instrument turns 50 cents into about 2.

What you hear:

- **Each voice tuned on its own:** **Alchemy, ES2, EFM1, Retro Synth, Sculpture or Sampler** (Logic 10.7.8 and 11.2.2)
  with MIDI Mono Mode set to *On (Common Base Channel 16)* and both ranges at 48.
- **Any other instrument, or MIDI Mono Mode off:** a pitch bend moves every note of the instrument at once, so the last
  bend sent tunes all four voices. Either use the four-instrument setup below (each instrument then plays one channel, so
  its bend is its own), or set Bend Range to Off.

### MIDI modes (the Expand's)

MIDI channels 1 to 4 belong to channels 1 to 4 (unless one of them is the control channel). The mode is per channel, for
all harmonies, and saved in each slot.

- **Scale from MIDI**: the keys held on the channel's MIDI channel are its scale at the playing harmony (a new chord
  after all keys were up replaces it; keys still held when the harmony changes set that harmony too). These keys are
  never heard. Grouped channels get it too. The scale is saved, as if clicked in.
- **Notes**: no quantizer. The newest key on the channel's MIDI channel is played, moved by Transpose and Octave. Scale,
  arpeggiator and microtuning are not used. With Hold (Track): a new key is ignored while the gate is low, but the
  release of the held key always ends it (the guide's rule). With Hold (Sample): each rise of the gate takes the newest
  key.
- **Notes + quantize**: the channel's input is its MIDI channel's keys, quantized (and arpeggiated: each key is a step)
  as usual.

### Channel interactions (channels 2 to 4)

- **Normalise**: a channel whose own input is silent plays the previous channel's input (so 1 feeds 2, 3 and 4 down
  the chain). In Notes + quantize it follows the newer of its own and the previous MIDI channel's keys (the guide's OR).
- **Shift** (MIDI off): with Gate set to Hold and its own input silent, the channel takes the previous channel's note
  at each rise of gate 1 (C1 on the control channel): a shift register. Shifted channels sound while channel 1 does.
- **Shift** (Notes modes): every new key on a MIDI channel moves that channel's previous note on to the next channel,
  no gate needed. Play a four-note chord on MIDI channel 1 and it spreads over the four channels (the guide's example).
- The guide's rule: interactions need every channel in the same MIDI mode. Choosing an interaction while a channel uses
  MIDI sets every channel to that MIDI mode and every channel 2 to 4 to that interaction; changing a MIDI mode while an
  interaction is on switches all interactions off.

### Slots and factory tables

- 10 slots, each holding everything a slot holds on the module: every channel at every harmony, the arpeggiator, MIDI
  modes and interactions, Groups share and Hold. Routing, Bend Range and Seed belong to the plugin, not to a slot.
- The **Slot** control (automatable) loads its slot when it changes. Opening a project never loads a slot: what played
  when it was saved plays again.
- Factory tables (rebuilt from music theory; the manual gives only the names):

| Slot | Table | What it is |
|---|---|---|
| 1 | Diatonic major degrees | Melody in C major; root, third, fifth of I ii iii IV V vi vii° I (the first load). |
| 2 | Harmonic minor degrees | The same on C harmonic minor. |
| 3 | Melodic minor degrees | The same on C melodic minor. |
| 4 | Circle of fifths | Major triads on C G D A E B F# C#, each with its major scale as melody. |
| 5 | Chromatic progression | Major triads on C C# D D# E F F# G. |
| 6 | Messiaen mode 2 | The octatonic scale as melody; major triads on C Eb F# A, then minor triads on the same roots. |
| 7 | Bank: modes | One scale per harmony, on all four channels: Ionian, Dorian, Phrygian, Lydian, Mixolydian, Aeolian, Locrian, Super Locrian. |
| 8 | Bank: scales | Whole tone, diminished, blues, minor pentatonic, major pentatonic, Arabic (double harmonic), Hungarian minor, Gypsy. |
| 9 | Bank: microtuned | 5-limit just intonation; slendro; pelog; Bayati (D a quarter tone flat); Hijaz; Nahawand; Bastanikar; "broken piano". |
| 10 | Blank | Every scale empty. |

  Musical guesses (named in the manual without values): the cents of slendro, pelog, Hijaz, Nahawand and Bastanikar
  (approximations of their usual intervals on 12 notes) and "broken piano" (each note a different 6 to 23 cents off, as
  an old, unevenly tuned piano). Just intonation and Bayati's quarter tone are standard values.

### Four instruments

- Default: one instrument plays all four channels (Logic's own instruments listen on every MIDI channel).
- Four different instruments: put four Software Instrument tracks in a **Summing Stack** (Track > Create Track Stack >
  Summing Stack) and play or record on the stack's main track: Logic sends its MIDI to every subtrack. Give each subtrack
  its own copy of Vates IV with the same settings (Copy and Paste in the plugin header), with only its own channel
  switched on (Outputs). Each copy works out all four channels, so the result is the same. After editing, paste into
  the other copies again.
- A multitimbral third-party instrument can take MIDI 1 to 4 directly.

## How it plays

- The input is held by the Gate setting (Off = follows), quantized to the channel's scale at the playing harmony (the
  nearest note of the scale as heard; a tie goes down), moved by Transpose and Octave, and kept inside 0 to 127 by whole
  octaves.
- A new note is sent only when the result changes. Everything is worked out again whenever something changes (a key, a
  CC, a gate, the harmony, the transpose, a setting on the panel), at that exact sample. At most one new note per channel
  every 2 ms (a change inside that time is played when the 2 ms are over; note-offs are never delayed).
- With Hold, a key pressed while the hold does not let it through stays silent until it does (the Expand guide's rule);
  releasing the keys always ends the note.
- Velocity is the key's velocity (CC channels: 100). Zero latency.

### No stuck notes

- Note-offs always come from what was sent. Two channels on the same MIDI channel and pitch share one counted note.
- **Stop**, a **jump** of the playhead (also each pass of the **cycle**), **bypass**, Logic **resetting** the plugin (also
  for a new sample rate) and **All Notes Off / All Sound Off** end every note at once and forget held keys, gates and
  holds. A key's later release then sends nothing. Keys played while Logic is stopped still play.
- A cycle that goes round inside an audio block ends the old notes at that exact sample, before the new pass's notes. A
  note-on in the last 2 ms before the cycle's end counts as the new pass's first.
- Changing a scale, octave, root, transpose, gate, MIDI channel, input or the harmony while a note sounds moves or ends
  that note at once; nothing is left behind.
- Messages the plugin does not use pass on unchanged and in order: notes on channels no input listens to, other
  controllers, pitch bend, pressure, program changes, system messages. A note that went past keeps passing until it is
  released, even if the routing changes or the plugin is reset.
- **Removing** the plugin: Logic no longer runs it, so it cannot send anything; it closes cleanly (checked).

## Saved with the project

Everything (scales and settings for each channel and harmony, the Options, the 10 slots, the routing, the
panel's view and zoom) is one block of data in the plugin's state, stored by Logic in the project and in any plugin
setting or channel strip setting you save. Only the playing controls are Logic parameters (automatable).

## The controls (fixed from 0.1.0)

Ids, order, ranges and menus never change; anything new is added at the end. `check/golden/` holds the list as shipped by
0.1.0 and 0.2.0 and a project saved by each; every build checks they load. These 11 are the only automatable controls;
everything else (scales, microtuning, slots, modes) is saved with the plugin's state. 0.2.0 added no controls.

| # | Control | Range | Default | Works from |
|---|---|---|---|---|
| 1 | Harmony | 1 to 8 | 1 | 0.1.0 |
| 2 | Transpose | -24 to +24 semitones | 0 | 0.1.0 |
| 3-6 | Channel 1-4 On | on / off | on | 0.1.0 |
| 7 | Slot | 1 to 10 | 1 | 0.2.0 |
| 8-11 | Channel 1-4 Arp Clock | In notes, 1/1, 1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T | In notes | 0.2.0 |

The saved-state layout (also fixed in 0.1.0, milestone 2's fields included): per channel and harmony scale, root,
octave, trigger, gate (off, hold, reset), transpose mode, group, arpeggiator mode and spread, 12 microtuning values; per
channel arpeggiator on, interaction, MIDI mode; per slot groups share and hold; the 10 slots and the current slot; per
channel input, listen channel, CC number and output channel; control channel, CC range, Harmony CC, Transpose CC, Bend
Range, Arp Seed, CC velocity.

## Test results

Milestone 1 (0.1.0), tested by Bryn on 2026-12-07 on the M4 Mac mini (Logic Pro 11.2.2) and the Intel Mac (Logic Pro
10.7.8):

- First build (commit `bfbffa9`): test steps 1 to 5 and 7 to 9 worked on both Macs, including Ogdoad CC 20 driving
  channel 1 up and down C major. Step 6 failed: in a 1-bar cycle a whole-bar C3 note was cut short on most passes. Stop
  and bypass left nothing ringing.
- Fix (commit `c955b7d`): the cycle going round inside an audio block is now handled at that sample. Retest (the 1-bar
  cycle, and the four-note chord from a held C3): **works**.
- Alchemy in Logic 11 has MIDI Mono Mode (needed for milestone 2's microtuning on one instrument).

Milestone 2, tested by Bryn on 2026-12-07 on the Intel Mac (Logic Pro 10.7.8):

- 0.2.0 (commit `3d244c8`): test steps 1, 2, 3, 5, 6 and 7 worked (arpeggiators, the same random notes on every pass of
  the cycle, the shift register chord, loading a slot, no stuck notes). Step 4 (microtuning) failed on Retro Synth.
- 0.2.1 (commit `2ceb145`), Retro Synth with MIDI Mono Mode *On (Common Base Channel 16)*: the tuning was clearly
  audible with Vates IV at 12 and Retro Synth at 96 (unequal ranges, so 8 times the amount shown). Then with both at 48,
  only channel 3 switched on and its E moved between 0 and +50 cents: **works**.
- Why step 4 failed on 0.2.0 was not established.

## Limits

- Time: under 200 microseconds per 512-sample block in the busiest case (checked on every push; measured about 3 to 6,
  under 0.1 % of the block), including four 1/32T random arpeggiators with microtuning at 300 BPM.
- MIDI traffic: at most 8 note messages per incoming event or change, plus 2 per channel per arpeggiator step; at most
  one new note per channel every 2 ms; pitch bend once before each tuned note and when the tuning of a sounding note
  changes (checked).

## Decisions (approved with the plan on 2026-12-07)

1. The MIDI guide: for 0.1.0 only a web summary could be read. For 0.2.0 the whole guide was read (from the Project).
   It agrees with the Expand manual: the same three modes, and the rules for hold, normalisation, shift register and
   arpeggiators used above. The heading that seemed to contradict the manual was the summary's mistake.
2. An empty scale makes the channel silent.
3. Harmony and Transpose keys work while held. A Harmony CC replaces the knob.
4. The Trigger output is the note itself: every change re-strikes, legato overlaps.
5. The default table "Diatonic major degrees" and the other factory tables are built from music theory; tunings named
   without values in the manual are musical guesses (listed under Factory tables).
6. CC velocity 100; at most one new note per channel every 2 ms.
7. (0.2.0) Arpeggiator notes: the scale from the octave of the input over Spread octaves; on Logic's tempo the first
   step is at the key press; a stopped Logic holds the first note; each step's note is kept until the next step (a
   harmony change shows at the next step).
8. (0.2.0) Microtuning detunes the scale note the channel plays (Post transpose keeps its cents). Two channels on the
   same MIDI channel: the newest note's tuning is sent.
9. (0.2.0) A 0.1.0 project's 10 slots (placeholders then) become the factory tables; what played is kept.

## Left out

The Hz/V and 1.2 V/oct output norms and the tuning mode; enabling the expander and the firmware check (always
"expanded"); factory reset at power-up (the Factory tables button instead); the pot re-sync after microtuning; the
button-combination menus and blink codes (the panel shows everything).

## Later (not planned; only built if asked)

- Trigger notes: a separate fixed note (for example to a drum) each time a channel's note changes.
- A live link between copies of Vates IV (for the four-instrument Summing Stack setup).

## What is reused

- From **Continuo**: the repo layout, build and workflow, the check program's golden lists and panel tests, the fonts,
  the knob and menu look, the installer, and the README and CHANGELOG style.
- From **Anamnesis 0.3.1**: `plugin/Source/Style.h` (colours, fonts, drawing helpers), copied under Vates IV's own
  namespace and unchanged except the panel size, title position and title text (and Continuo's `shortName`).
- From **Partimento**: voices on their own MIDI channels; stop, jump and cycle handling.
- From **Zeitlogik / Fractal Garden**: following Logic's song position and spotting jumps and cycles; the tempo
  arpeggiators step on song-position grid lines the same way (sample-accurate inside a block, one cycle back after the
  cycle goes round).
- From **Ogdoad / Strange Drift**: the 14-bit CC pair convention (the receiver acts on the fine part); seeded random
  tied to song position.
- New in 0.1.0: the quantizer, harmonies, grouping, hold modes, the control keys, the CC inputs and the panel.
- New in 0.2.0: the arpeggiators, microtuning by pitch bend, normalisation and shift register, the three MIDI modes, the
  slots and factory tables, and their parts of the panel.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine. Plain C++, no plugin code: what is stored (`Types`, the saved text format), editing with groups (`Edit`), and playing (`Engine`: inputs, holds, quantizer, note records). |
| `plugin/` | The plugin wrapper: what Logic sees (an AU MIDI effect), the controls (`Parameters`) and the panel (`PluginEditor`, `Style`, `Controls`). |
| `check/` | `VatesCheck`: tests the plugin layer without a host; `golden/` holds the control list and a saved project of each version. |
| `tools/install/` | The same installer as the other particledots plugins (unchanged). |
| `.github/workflows/` | The automatic build. |

## Checks run on every push (a failure turns the build red)

- **Engine self-test**: the quantizer against a brute-force search for every scale (4,096), root (12) and note (128),
  6,291,456 cases, plus 200,000 fractional (CC) inputs; every transpose mode and amount with every octave; the saved text
  format (300 random states round trip; junk refused; values kept in range); grouping with each share option; the
  default table's eight harmonies against a list typed in from theory; sending only on change; legato order; track &
  hold and sample & hold; gates per channel; transpose and harmony keys and CCs; CC inputs (14-bit, 7-bit, range,
  stopped); pass-through and order; stop, jump, cycle, tempo changes, reset, All Notes Off, bypass; shared notes; the
  2 ms rule (also across blocks); a 1-bar cycle with a whole-bar note at block sizes 1 to 4,096, the same sample for
  sample, and 200,000 random blocks with the cycle on; block sizes 1 to 8,192 give the same notes at the same samples; 44.1, 48, 88.2 and
  96 kHz give the same notes at the same times; every made note-on matched by one note-off; three stuck-note fuzzes of
  300,000 blocks each. From 0.2.0: the factory tables against theory and a 0.1.0 state's slots becoming them; MIDI-mode
  and interaction rules, copy and paste, load, save; every arpeggiator mode with every spread at three input octaves
  against a model; random seeded and repeatable; Reset; every clock at block sizes 1 to 8,192 sample for sample, at
  44.1 to 96 kHz at the right times; the cycle (every pass the same notes at the same samples, random included, three
  clocks, five block sizes); pitch bend values for every Bend Range and cents, sent before the note, retuning while
  sounding, back to the centre at stop; normalisation; shift register by gate and by MIDI (the four-note chord); Scale
  from MIDI (also with Root and a harmony change); Notes and Notes + quantize; the Track & Hold release rule; two
  stuck-note fuzzes of 200,000 blocks with arpeggiators, MIDI modes, interactions, slot loads, microtuning and the cycle
  all moving (nothing left sounding, every bend back in the centre).
- **Plugin-layer check** (`VatesCheck`): the golden control lists and saved projects of 0.1.0 and 0.2.0 (every control
  and setting restored, a project never loads a slot, plays and ends silent, save and reopen); MIDI-effect flags; the first-load chord, sample position and
  velocity; pass-through and order (pitch bend, system exclusive, controllers); 0- and 1-sample blocks; every control
  through every value with and without held keys; stop, relocate, cycle (also going round inside a block), tempo changes, bypass, reset, releaseResources,
  prepareToPlay, a new sample rate, All Notes Off, changing scale, octave, MIDI channel and harmony while a note sounds,
  an empty scale, removing the plugin while notes sound; four stuck-note fuzzes through the plugin (block sizes 0 to
  8,192, 44.1 to 96 kHz, with bypass; arpeggiators, MIDI modes, interactions, microtuning, slot loads and the cycle
  changing too) with MIDI traffic within the limits and every pitch bend back in the centre; the time per busy block,
  also with four 1/32T arpeggiators (limit 200 microseconds); the Slot control loading a slot, Load and Save from the
  panel; Scale from MIDI reaching the saved project; a tempo arpeggiator through the plugin and stop; the pitch bend
  just before its note; the panel (opens at each zoom; the title inside its ornaments at 75, 100, 125,
  150 and 200 %, also in the drawn pixels; every drawn text fits its room and touches no other, in two states; every
  value of every changing text fits; no two clickable areas or knobs overlap; every click and every menu item does what
  it says, the new sections included; the fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel). The run
  also uploads pictures of the panel.
- **macOS build**: universal binary (Apple Silicon + Intel), ad-hoc signing, Apple's `auval -v aumi Vat4 Pdot` (a hard
  gate), the built Audio Unit loaded as a host does with its pitch bend read from its MIDI output (`check/au_bend.cpp`), pluginval at strictness 5 (AU and VST3; a failure turns the build red), and the package.

## Getting the plugin

1. Open the **Actions** tab of this repo and click the latest **Build VatesIV** run.
2. At the bottom, under **Artifacts**, download **VatesIV-macOS** and unzip it (twice: the download is a zip containing
   `VatesIV-macOS.zip`).
3. Double-click `Install-Unofficial-Plugin.command` in the unzipped folder and type your Mac password once (it installs
   the AU for all users). `INSTALL.txt` has the manual steps.
4. Restart Logic. On a Software Instrument track, click an empty **MIDI FX** slot > **Audio Units > particledots >
   Vates IV**.

## Notes

- Universal binary (Apple Silicon and Intel), macOS 11 or newer. Test machines: M4 Mac mini (macOS Tahoe, Logic Pro
  11.2.2) and an Intel Mac (macOS 12.7.8, Logic Pro 10.7.8). Signed ad-hoc only (no Apple Developer account).
- Fixed identifiers (never to be changed): name in Logic Vates IV, internal name and file name `VatesIV`, bundle id
  `com.particledots.vatesiv`, manufacturer code `Pdot`, plugin code `Vat4`, AU type MIDI effect (`aumi`).
- The VST3 is built too; Logic uses only the AU, and the installer installs only the AU.
- Fonts: Space Grotesk and Marcellus (SIL Open Font License, `plugin/Fonts/`).
