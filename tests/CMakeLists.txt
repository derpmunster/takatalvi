add_executable(tkt_tests
    AllocationCounter.cpp
    allocation_tests.cpp
    board_tests.cpp
    engine_tests.cpp
    hand_tests.cpp
    machine_tests.cpp
    main.cpp
    measure_tests.cpp
    pedals_a_tests.cpp
    pedals_b_tests.cpp
    render_tests.cpp
    riffmidi_tests.cpp
    riffplayer_tests.cpp
    strings_tests.cpp
    text_tests.cpp
    tone_tests.cpp)
target_link_libraries(tkt_tests PRIVATE tkt_tools tkt_flags)
target_include_directories(tkt_tests PRIVATE "${PROJECT_SOURCE_DIR}/core/src")
target_compile_definitions(tkt_tests PRIVATE TKT_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

foreach(group allocation board repeatability engine hand text measure render strings tone rates pedals_a pedals_b machine riffmidi riffplayer)
    add_test(NAME ${group} COMMAND tkt_tests ${group})
endforeach()

if(TKT_BUILD_TOOLS)
    add_test(NAME renderer_command
        COMMAND ${CMAKE_COMMAND} -DRENDER=$<TARGET_FILE:takatalvi-render> -DDATA=${CMAKE_CURRENT_SOURCE_DIR}/data
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/renderer_command -P ${CMAKE_CURRENT_SOURCE_DIR}/renderer_command.cmake)
endif()

if(TKT_BUILD_PLUGINS)
    foreach(plugin Takatalvi TakatalviFX)
        # The JUCE modules are already compiled into the plugin's library. The test only borrows the
        # include paths and settings they were compiled with, so that both see the same JUCE.
        add_executable(${plugin}Tests AllocationCounter.cpp main.cpp plugin_tests.cpp preset_tests.cpp)
        target_link_libraries(${plugin}Tests PRIVATE ${plugin})
        target_include_directories(${plugin}Tests PRIVATE
            "${PROJECT_SOURCE_DIR}/plugins" $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${plugin}Tests PRIVATE $<TARGET_PROPERTY:${plugin},COMPILE_DEFINITIONS>)
        add_test(NAME plugin_${plugin} COMMAND ${plugin}Tests plugin)
        add_test(NAME presets_${plugin} COMMAND ${plugin}Tests presets)

        add_executable(${plugin}UiTests main.cpp riffs_view_tests.cpp ui_tests.cpp)
        target_link_libraries(${plugin}UiTests PRIVATE ${plugin} tkt_flags)
        target_include_directories(${plugin}UiTests PRIVATE $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${plugin}UiTests PRIVATE $<TARGET_PROPERTY:${plugin},COMPILE_DEFINITIONS>)
        add_test(NAME ui_${plugin} COMMAND ${plugin}UiTests ui)
        add_test(NAME views_${plugin} COMMAND ${plugin}UiTests views)
    endforeach()
    target_sources(TakatalviUiTests PRIVATE play_view_tests.cpp) # the effect has nothing to play
    add_test(NAME playview COMMAND TakatalviUiTests playview)
endif()

# The native FL Studio plugins in a stand-in FL Studio, and the same notes through the VST3.
if(TKT_BUILD_FL)
    if(APPLE)
        set(window fl/HostWindowMac.mm)
    elseif(WIN32)
        set(window fl/HostWindowWin.cpp)
    else()
        set(window fl/HostWindowNone.cpp)
    endif()
    add_executable(tkt_fl_host fl/StandInHost.cpp fl/AudioThreadWatch.cpp ${window})
    target_include_directories(tkt_fl_host PRIVATE fl)
    target_link_libraries(tkt_fl_host PRIVATE tkt_flsdk tkt_tools tkt_flags ${CMAKE_DL_LIBS})
    set_target_properties(tkt_fl_host PROPERTIES ENABLE_EXPORTS ON) # so that the plugin's malloc is the counted one
    if(APPLE)
        target_link_libraries(tkt_fl_host PRIVATE "-framework AppKit")
    elseif(WIN32)
        target_link_libraries(tkt_fl_host PRIVATE user32 gdi32 psapi)
    endif()

    juce_add_console_app(tkt_fl_vst3_path PRODUCT_NAME tkt_fl_vst3_path)
    target_sources(tkt_fl_vst3_path PRIVATE fl/Vst3Path.cpp)
    target_compile_definitions(tkt_fl_vst3_path PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(tkt_fl_vst3_path PRIVATE juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)

    foreach(plugin Takatalvi TakatalviFX)
        if(plugin STREQUAL Takatalvi)
            set(kind generator)
        else()
            set(kind effect)
        endif()
        set(work "${CMAKE_CURRENT_BINARY_DIR}/fl_${kind}")
        file(MAKE_DIRECTORY "${work}")
        add_dependencies(tkt_fl_host ${plugin}_FL)
        add_dependencies(tkt_fl_vst3_path ${plugin}_VST3)
        add_test(NAME fl_${kind} COMMAND tkt_fl_host $<TARGET_FILE:${plugin}_FL> ${kind} "${work}")
        add_test(NAME fl_${kind}_sounds_like_vst3 COMMAND tkt_fl_vst3_path
            $<TARGET_FILE:${plugin}_VST3> ${kind} "${work}")
        set_tests_properties(fl_${kind} PROPERTIES FIXTURES_SETUP fl_${kind} RUN_SERIAL ON TIMEOUT 300)
        set_tests_properties(fl_${kind}_sounds_like_vst3 PROPERTIES FIXTURES_REQUIRED fl_${kind})
    endforeach()
endif()
