include(FetchContent)

# JUCE is pulled in at configure time. To use a local checkout instead, configure with
# -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(MM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MM_FORMATS AU)
endif()

juce_add_plugin(MirrorMirror
    PRODUCT_NAME "Mirror Mirror"
    COMPANY_NAME "RBS Mastering"
    BUNDLE_ID com.rbsmastering.mirrormirror
    PLUGIN_MANUFACTURER_CODE Rbsm
    PLUGIN_CODE MrMr
    FORMATS ${MM_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Analyzer Fx
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(MirrorMirror PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/LookAndFeel.cpp
    Source/Controls.cpp
    Source/PanelContents.cpp
    Source/Dashboard.cpp
    Source/ReferenceTrack.cpp
    Source/PremasterLink.cpp)

target_compile_definitions(MirrorMirror PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MirrorMirror
    PRIVATE
        mm_dsp
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
