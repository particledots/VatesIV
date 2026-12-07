#include "Parameters.h"

namespace VtParams
{
const char* const onIds[4]    = { "on1", "on2", "on3", "on4" };
const char* const clockIds[4] = { "clock1", "clock2", "clock3", "clock4" };
const juce::StringArray clockNames { "In notes", "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T" };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { harmony, 1 }, "Harmony", 1, 8, 1));
    l.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { transpose, 1 }, "Transpose", -24, 24, 0,
        juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) {
            return (v > 0 ? "+" : "") + juce::String (v) + " st"; })));
    const char* onNames[4] = { "Channel 1 On", "Channel 2 On", "Channel 3 On", "Channel 4 On" };
    for (int k = 0; k < 4; ++k)
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { onIds[k], 1 }, onNames[k], true));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { slot, 1 }, "Slot", 1, 10, 1));
    const char* clockNamesK[4] = { "Channel 1 Arp Clock", "Channel 2 Arp Clock", "Channel 3 Arp Clock", "Channel 4 Arp Clock" };
    for (int k = 0; k < 4; ++k)
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { clockIds[k], 1 }, clockNamesK[k], clockNames, 0));
    return l;
}

vates::Settings read (const juce::AudioProcessorValueTreeState& apvts)
{
    auto v = [&] (const char* id) { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); };
    vates::Settings s;
    s.harmony = juce::jlimit (0, 7, v (harmony) - 1);
    s.transpose = juce::jlimit (-24, 24, v (transpose));
    for (int k = 0; k < 4; ++k) s.on[k] = v (onIds[k]) != 0;
    s.slot = juce::jlimit (0, 9, v (slot) - 1);
    for (int k = 0; k < 4; ++k) s.clock[k] = v (clockIds[k]);
    return s;
}
}
