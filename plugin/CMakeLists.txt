# The Vates IV plugin wrapper: what Logic sees (an AU MIDI effect, type aumi), the controls and the panel.
# The quantizer and note handling live in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved
# projects' plugins by them). Plugin code Vat4 is not used by any other particledots plugin (checked against Continuo,
# Partimento, Zeitlogik, Anamnesis, Fractal Garden, PEDWAR, Ceo, Ogdoad, Tetrad, Strange Drift, Beads, SMR and CHOMPI).
# Declared as a MIDI effect the same way as Continuo, which works in Logic on both Macs.

juce_add_plugin(VatesIV
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.vatesiv
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Vat4
    FORMATS                     AU VST3
    PRODUCT_NAME                "VatesIV"
    PLUGIN_NAME                 "Vates IV"
    DESCRIPTION                 "Quad quantizer MIDI effect (inspired by the Shakmat Bard Quartet; not affiliated)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(VatesIV PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(VatesIV PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(VatesIV
    PRIVATE
        vates_engine
        VatesFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
