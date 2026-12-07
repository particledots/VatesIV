# Changelog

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
