cmake_minimum_required(VERSION 3.25)
project(Expanse VERSION 1.86.0 LANGUAGES C CXX)

set(JUCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../_Tools/JUCE/_9.0.4")
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE 9.0.4 not found at: ${JUCE_DIR}")
endif()
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

juce_add_plugin(Expanse
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "sl23"
    BUNDLE_ID "com.sl23.expanse"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE
    PLUGIN_MANUFACTURER_CODE sl23
    PLUGIN_CODE exp1
    FORMATS VST3
    VST3_CATEGORIES Fx Reverb
    PRODUCT_NAME "Expanse")

set(ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/logo.png")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.png")
    list(APPEND ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.png")
    target_compile_definitions(Expanse PRIVATE DCA_HAS_BACKGROUND_PNG=1)
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.jpg")
    list(APPEND ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.jpg")
    target_compile_definitions(Expanse PRIVATE DCA_HAS_BACKGROUND_JPG=1)
endif()
juce_add_binary_data(ExpanseResources SOURCES ${ARTWORK_SOURCES})

juce_generate_juce_header(Expanse)
target_sources(Expanse PRIVATE
    PluginProcessor.cpp PluginProcessor.h ExpanseReverbParameters.h ExpanseRoom.h ExpanseHall.h ExpanseChamber.h ExpansePlate.h ExpanseAmbience.h ExpanseVintage.h ExpanseSpring.h ExpanseWetShape.h ExpanseDucking.h ExpanseWetFreeze.h ExpanseShimmer.h ExpanseCloud.h ExpanseGranular.h ExpanseResonator.h ExpanseDesigner.h ExpanseAlgorithmic.h ExpanseAlgorithmicTone.h ExpanseAlgorithmicModulation.h ExpanseRoomResponse.h ExpanseBackgroundWork.h ExpanseConvolution.h ExpanseConvolutionHandoff.h ExpanseConvolutionWorkBudget.h ExpanseConvolutionLevel.h ExpanseBranchFeedback.h ExpanseIrImport.h ExpanseIrWaveform.h ExpanseIrDecay.h ExpanseIrExport.h ExpanseIrShape.h ExpanseIrTransform.h ExpanseIrTone.h ExpanseIrMod.h ExpanseLiveChorus.h ExpanseLiveCharacter.h ExpanseGlobalFx.h
    PluginEditor.cpp PluginEditor.h MidiLearnIcon.h InterfaceStateLogic.h SharedHeaderLayout.h
    ThemePalette.h ThemeBackdrop.h SharedThemeStore.h ComponentThemeEditor.h
    PresetStateCompatibility.h SequencerTargetOwnership.h ExpanseSequencer.h
    SequencerTrigger.h ExpanseEnvelope.h CentreDetent.h CentreDetentedSlider.h SmoothKnobTravel.h SortedChoiceAttachment.h CompactRadioStyle.h)
target_compile_features(Expanse PRIVATE cxx_std_17)
target_compile_definitions(Expanse PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Expanse PRIVATE juce::juce_audio_utils juce::juce_dsp ExpanseResources
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags
           juce::juce_recommended_lto_flags)
