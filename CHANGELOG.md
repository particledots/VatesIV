# Changelog

## 0.2.1 — microtuning fix; milestone 2 finished (2026-12-07)

- Logic retest (Bryn, Intel Mac, Logic 10.7.8, Retro Synth, MIDI Mono Mode on): with both bend ranges at 48, channel 3's
  E between 0 and +50 cents **works**.
- Logic test of 0.2.0 (Bryn, Intel Mac, Logic 10.7.8): steps 1, 2, 3, 5, 6 and 7 worked. Step 4 failed: channel 3's E at
  +50 cents made no audible difference on Retro Synth with MIDI Mono Mode on. The second half of that step was wrong
  (with Mono Mode off, Retro Synth uses its own PB Range, so a 48-range bend of 50 cents is about 2 cents).
- A tuned note now sends its pitch bend every time. 0.2.0 skipped a bend equal to the last one sent, so an instrument
  whose settings had changed in between never got it again.
- README: the microtuning setup corrected (which bend range the instrument uses with Mono Mode on and off).
- Checks: the Logic test's clicks through the panel; pitch bend read from the built Audio Unit's MIDI output.

## 0.2.0 — milestone 2 (built 2026-12-07)

- Arpeggiators per channel: Up, Down, Pendulum, Spiral, Random; Spread 1 to 4 octaves; Clock In notes or 1/1 to 1/32T
  on Logic's tempo (automatable, sample-accurate); Gate Reset; Random seeded (Arp Seed) and tied to song position.
- Microtuning: each note -50 to +50 cents per channel and harmony, sent as pitch bend (Bend Range Off, 2, 12, 24, 48,
  96; default 48). Bends go back to the centre at stop, bypass, reset and All Notes Off.
- Channel interactions: Normalise and Shift (by gate 1, or by MIDI note-ons).
- The Expand's MIDI modes per channel: Scale from MIDI, Notes, Notes + quantize, with the guide's rules (read in full).
- 10 slots: Load, Save (both ask first), Copy and Paste of a harmony, Factory tables; the Slot control loads its slot;
  a project never loads one. The 10 factory tables, rebuilt from theory (guesses named in the README).
- The panel's milestone 2 sections are live; no control is dimmed for a later milestone any more.
- Saved state version 2 (a 0.1.0 project loads unchanged; its placeholder slots become the factory tables). No control
  added, renamed or moved; the 0.2.0 golden control list and project are in `check/golden/`.
- Checks: the milestone 2 tests listed in the README.

## 0.1.0 — milestone 1 (finished 2026-12-07)

- Logic test result (Bryn, M4 Mac mini with Logic 11.2.2 and Intel Mac with Logic 10.7.8): first build, steps 1 to 5 and
  7 to 9 worked, including Ogdoad CC 20 driving channel 1; step 6 (1-bar cycle) cut a whole-bar note short on most
  passes. After the fix below, the retest: "works".
- Fixed: a cycle going round inside an audio block ended the new pass's note a block later. Now handled at that sample.

- First build. AU MIDI effect (`aumi`, plugin code `Vat4`, manufacturer `Pdot`), universal binary, macOS 11 or newer.
- Four quantizer channels, each with its own 12-note scale at each of 8 harmonies; Harmony knob, keys and CC.
- Per channel and harmony: Octave, Root, Trigger (every change / legato), Gate (off / hold), Transpose (off, octave, pre,
  post), Group (none, A, B). Groups share scales, + edit, or all. Track & Hold and Sample & Hold.
- Inputs: Notes (listen channel), 14-bit CC pairs (Ogdoad, Tetrad) spread over a CC range, or Empty. Control keys on
  channel 16: gates 1-4, harmony 1-8, transpose. Outputs: on/off and MIDI channel per channel.
- First load: the "Diatonic major degrees" table (C3 gives C3 C2 E3 G2).
- The complete control list (11 automatable controls) and saved-state layout for both milestones.
- The panel in the gold sections look, as the approved draft; milestone 2's parts dimmed and labelled.
- Checks: engine self-test (quantizer against brute force for every scale, root and note; block sizes and sample rates;
  stuck-note fuzzes), plugin-layer check (golden list and project, transport, bypass, fuzz, panel), auval (hard gate),
  pluginval level 5.
