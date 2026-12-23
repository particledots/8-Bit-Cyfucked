# The 8-Bit Cyfucked plugin wrapper: what Logic sees (an AU MIDI effect, type aumi), the controls and the panel.
# The circuit, the clock, the notes and the CVs live in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved projects'
# plugins by them). Plugin code Cphr: not used by any other particledots plugin (checked in the repos, 2026-12-22).

juce_add_plugin(EightBitCyfucked
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.eightbitcyfucked
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Cphr
    FORMATS                     AU VST3
    PRODUCT_NAME                "EightBitCyfucked"
    PLUGIN_NAME                 "${CYF_DISPLAY_NAME}"
    DESCRIPTION                 "8-stage shift register notes and CC (inspired by the Nonlinearcircuits 8 Bit Cipher; not affiliated)"
    IS_SYNTH                    FALSE
    IS_MIDI_EFFECT              TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
)

target_sources(EightBitCyfucked PRIVATE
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

target_compile_definitions(EightBitCyfucked PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(EightBitCyfucked
    PRIVATE
        cyf_engine
        CyfFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
