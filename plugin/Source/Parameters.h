// Every automatable control of Vates IV, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. Controls for milestone 2 (Slot, the four Arp Clocks) are
// already here (stored, shown dimmed on the panel) so nothing has to be added in between. If something must be added
// one day, add it at the END with ParameterID version 2.
//
// Everything else (scales, settings per channel and harmony, the 10 slots, routing) is saved with the plugin's state,
// not as Logic parameters.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vates/Engine.h>

namespace VtParams
{
    inline constexpr const char* harmony   = "harmony";     // 1..8
    inline constexpr const char* transpose = "transpose";   // -24..+24 semitones
    extern const char* const onIds[4];                      // on1..on4: Channel 1-4 On
    inline constexpr const char* slot      = "slot";        // 1..10: loads that slot
    extern const char* const clockIds[4];                   // clock1..clock4: Channel 1-4 Arp Clock (milestone 2)
    extern const juce::StringArray clockNames;              // In notes, 1/1, 1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // The current values, for the engine.
    vates::Settings read (const juce::AudioProcessorValueTreeState& apvts);
}
