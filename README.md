# Vates IV

An original AU MIDI effect for Logic Pro: a four-channel programmable quantizer with eight harmonies, inspired by the
Shakmat Bard Quartet and its Bard Quartet Expand. It is not a copy, contains no Shakmat code or artwork, and is not
affiliated with Shakmat. No Shakmat source code is published; the manuals and the Expand's MIDI implementation guide were
used only to understand what the controls do. By particledots.

Status: **milestone 1 of 2 (version 0.1.0) is finished: tested in Logic on both Macs and working.**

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
  plays, Octave, Root, Trig (lit = every change), Gate (lit = held by its gate), Transpose mode and Group. Click a row to
  edit that channel. ARP arrives in milestone 2.
- **Outputs.** Click a lamp to switch a channel on or off (also automatable). Each channel has its own MIDI channel.
- **Harmony.** The Harmony knob (automatable) with the playing harmony lit. **KNOB / CC n** under it: Harmony can follow a
  CC instead (the knob is then dimmed). The **Transpose** knob (automatable, -24 to +24 semitones) is dimmed while no
  channel uses Transpose at the playing harmony. **Edit harmony** 1 to 8: the harmony the keyboard and Edit section show;
  with **Follow** on it is always the playing one (the module's "pot freeze" is choosing another one).
- **Keyboard.** Click a key to add or remove that note from the selected channel's scale at the edit harmony. **All
  harmonies** applies the click (and every Edit setting) to every harmony. **Root** (0 to 11) moves the scale up by
  semitones; the keys always show the scale as heard. An empty scale makes the channel silent.
- **Edit** (selected channel, edit harmony): Octave -3 to +3; Trigger: **every change** ends the old note and starts the
  new one, **legato** starts the new one first (a mono legato synth glides); Gate: Off or **Hold** (held by its gate,
  see Options > Hold); Transpose: Off, Octave (the transpose amount to the nearest octave), Pre (before quantizing),
  Post (after); Group: None, A or B.
- **Options.** **Groups share**: Scales (scale and root), + Edit (also octave, trigger, gate, transpose), All (also
  microtuning and arpeggiator; milestone 2). A channel joining a group takes the settings of the group's lowest channel;
  an edit to one channel of a group goes to all of them, at that harmony. **Hold**: Track (follows the input while the
  gate is high) or Sample (takes the input at each rising gate). **Control keys**: the MIDI channel of the control keys
  (default 16, or Off). **CC range**: the notes the CC range is spread over (default C1 to C6).
- Dimmed and labelled "Milestone 2": the arpeggiator, microtuning, Bend Range, Arp Seed, the MIDI (Expand) modes and
  interaction, and the 10 slots.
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

Everything (scales and settings for each channel and harmony, the Options, the 10 slots of milestone 2, the routing, the
panel's view and zoom) is one block of data in the plugin's state, stored by Logic in the project and in any plugin
setting or channel strip setting you save. Only the playing controls are Logic parameters (automatable).

## The controls (fixed from 0.1.0)

Ids, order, ranges and menus never change; anything new is added at the end. `check/golden/` holds the list as shipped by
0.1.0 and a project saved by it; every build checks they load.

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

## Milestone 2 (planned, 0.2.0)

Arpeggiators (Up, Down, Pendulum, Spiral, Random; 1 to 4 octaves; clock from incoming notes or Logic's tempo; reset;
seeded random tied to song position), microtuning (pitch bend; Bend Range), normalisation and shift register, the
Expand's MIDI modes (Scale from MIDI, Notes, Notes + Quantize), the 10 memory slots (load, save, copy and paste of a
harmony; Slot automatable) and the factory tables.

## Decisions (approved with the plan on 2026-12-07)

1. The MIDI guide could only be read as a web summary (shakmat.com is not reachable from the build workspace). One of its
   headings, as summarised, contradicts the Expand manual; Vates IV follows the manual's three modes.
2. An empty scale makes the channel silent.
3. Harmony and Transpose keys work while held. A Harmony CC replaces the knob.
4. The Trigger output is the note itself: every change re-strikes, legato overlaps.
5. The default table "Diatonic major degrees" and the other factory tables are built from music theory; tunings named
   without values in the manual are musical guesses (milestone 2, listed then).
6. CC velocity 100; at most one new note per channel every 2 ms.

## Left out

The Hz/V and 1.2 V/oct output norms and the tuning mode; enabling the expander and the firmware check (always
"expanded"); factory reset at power-up (a Factory tables button in milestone 2); the pot re-sync after microtuning; the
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
- From **Zeitlogik / Fractal Garden**: following Logic's song position and spotting jumps and cycles (the tempo
  arpeggiators of milestone 2 reuse their tick timing).
- From **Ogdoad / Strange Drift**: the 14-bit CC pair convention (the receiver acts on the fine part).
- New: the quantizer, harmonies, grouping, hold modes, the control keys, the CC inputs and the panel.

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
  300,000 blocks each.
- **Plugin-layer check** (`VatesCheck`): the golden control list and saved project of 0.1.0 (every control and setting
  restored, plays and ends silent, save and reopen); MIDI-effect flags; the first-load chord, sample position and
  velocity; pass-through and order (pitch bend, system exclusive, controllers); 0- and 1-sample blocks; every control
  through every value with and without held keys; stop, relocate, cycle (also going round inside a block), tempo changes, bypass, reset, releaseResources,
  prepareToPlay, a new sample rate, All Notes Off, changing scale, octave, MIDI channel and harmony while a note sounds,
  an empty scale, removing the plugin while notes sound; four stuck-note fuzzes through the plugin (block sizes 0 to
  8,192, 44.1 to 96 kHz, with bypass) with MIDI traffic within 8 note messages per input event or change; the time per
  busy block (limit 200 microseconds); the panel (opens at each zoom; the title inside its ornaments at 75, 100, 125,
  150 and 200 %, also in the drawn pixels; every drawn text fits its room and touches no other, in two states; every
  value of every changing text fits; no two clickable areas or knobs overlap; every click and every menu item does what
  it says; the fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel). The run
  also uploads pictures of the panel.
- **macOS build**: universal binary (Apple Silicon + Intel), ad-hoc signing, Apple's `auval -v aumi Vat4 Pdot` (a hard
  gate), pluginval at strictness 5 (AU and VST3; a failure turns the build red), and the package.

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
