# Two thin shells around one engine. FORMATS: AU exists only on macOS (D2, D3).
set(tkt_formats VST3 Standalone)
if(APPLE)
    list(APPEND tkt_formats AU)
endif()

# PERMANENT from the first public release: the manufacturer code and both plugin codes. Hosts find
# the plugin of a saved project by them. The first letter of the manufacturer code is a capital and
# the rest are small, and each plugin code has exactly one capital, because some AU hosts insist.
# The bundle IDs are permanent too: macOS uses them for installing and signing.
set(TKT_MANUFACTURER_CODE Tkta)

# What the Riffs view offers, compiled in as it is. A library for each folder, because the same file name may be in
# several. The patterns that go through every preset are for comparing presets only.
set(tkt_riff_libraries)
foreach(kind Riffs Bass Patterns Chords Licks Solos)
    string(TOLOWER ${kind} folder)
    file(GLOB files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/content/${folder}/*.riff")
    list(FILTER files EXCLUDE REGEX "/row-[a-z-]+\\.riff$")
    juce_add_binary_data(tkt_${folder}_data NAMESPACE ${kind}Data HEADER_NAME ${kind}Data.h SOURCES ${files})
    list(APPEND tkt_riff_libraries tkt_${folder}_data)
endforeach()

# The presets of each plugin.
foreach(kind Instrument Effect)
    string(TOLOWER ${kind} folder)
    file(GLOB presets CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/content/presets/${folder}/*.preset")
    juce_add_binary_data(tkt_${folder}_preset_data NAMESPACE ${kind}PresetData HEADER_NAME ${kind}PresetData.h SOURCES ${presets})
endforeach()
set_target_properties(${tkt_riff_libraries} tkt_instrument_preset_data tkt_effect_preset_data PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The native FL Studio version, <target>_FL. FL finds a plugin by its folder: <Product>/<Product>_x64.dll,
# or .dylib on a Mac, where the same name serves Apple Silicon too.
function(tkt_add_fl_studio_plugin target product)
    add_library(${target}_FL MODULE fl/FLStudioPlugin.cpp fl/ParameterOrder.h fl/PianoRoll.h fl/Sdk.h fl/Voices.h)
    # The JUCE modules are already compiled into the plugin's library. This only borrows the include paths
    # and settings that they were compiled with.
    target_link_libraries(${target}_FL PRIVATE ${target} tkt_flsdk tkt_flags)
    target_include_directories(${target}_FL PRIVATE $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>)
    target_compile_definitions(${target}_FL PRIVATE $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
    set_target_properties(${target}_FL PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${product}_x64"
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fl/$<CONFIG>/${product}")
    if(APPLE)
        set_target_properties(${target}_FL PROPERTIES SUFFIX ".dylib")
    endif()
endfunction()

function(tkt_add_plugin target)
    cmake_parse_arguments(arg "IS_SYNTH" "PRODUCT;CODE;BUNDLE;MODE" "VST3_CATEGORIES" ${ARGN})
    if(arg_IS_SYNTH)
        set(synth TRUE)
        set(au_type kAudioUnitType_MusicDevice)
    else()
        set(synth FALSE)
        set(au_type kAudioUnitType_Effect)
    endif()

    juce_add_plugin(${target}
        PRODUCT_NAME "${arg_PRODUCT}"
        PLUGIN_NAME "${arg_PRODUCT}"
        DESCRIPTION "${arg_PRODUCT}"
        ICON_BIG "${PROJECT_SOURCE_DIR}/installer/windows/pictures/takatalvi.png"
        COMPANY_NAME "${TKT_COMPANY_NAME}"
        BUNDLE_ID "${arg_BUNDLE}"
        PLUGIN_MANUFACTURER_CODE ${TKT_MANUFACTURER_CODE}
        PLUGIN_CODE ${arg_CODE}
        FORMATS ${tkt_formats}
        IS_SYNTH ${synth}
        NEEDS_MIDI_INPUT ${synth}
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        AU_MAIN_TYPE ${au_type}
        VST3_CATEGORIES ${arg_VST3_CATEGORIES}
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "The standalone app listens to your guitar or bass."
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(${target} PRIVATE
        Boards.cpp
        Boards.h
        Controllers.cpp
        Controllers.h
        EngineKeeper.h
        OwnCabinet.cpp
        OwnCabinet.h
        Playing.cpp
        Playing.h
        PluginProcessor.cpp
        PluginProcessor.h
        Presets.cpp
        Presets.h
        Riffs.cpp
        Riffs.h
        WindowHands.h
        ${tkt_ui_sources})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/ui")
    target_compile_definitions(${target} PUBLIC
        TKT_ENGINE_MODE=${arg_MODE}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    # As in the core: no fused multiply-add of the compiler's own choice. A parameter that is saved and
    # opened again has to come back as the same number.
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE -ffp-contract=off)
    endif()
    target_link_libraries(${target}
        PRIVATE takatalvi_core tkt_ui_fonts ${tkt_riff_libraries} tkt_instrument_preset_data tkt_effect_preset_data juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags)

    if(TKT_BUILD_FL)
        tkt_add_fl_studio_plugin(${target} "${arg_PRODUCT}")
    endif()
endfunction()

tkt_add_plugin(Takatalvi IS_SYNTH
    PRODUCT "${TKT_PRODUCT_NAME}" CODE Tkgt BUNDLE audio.takatalvi.instrument
    MODE Instrument VST3_CATEGORIES Instrument Synth)

tkt_add_plugin(TakatalviFX
    PRODUCT "${TKT_PRODUCT_NAME} FX" CODE Tkfx BUNDLE audio.takatalvi.fx
    MODE Effect VST3_CATEGORIES Fx Distortion)
