add_executable(tkt_tests
    AllocationCounter.cpp
    allocation_tests.cpp
    engine_tests.cpp
    hand_tests.cpp
    main.cpp
    measure_tests.cpp
    render_tests.cpp
    strings_tests.cpp
    text_tests.cpp
    tone_tests.cpp)
target_link_libraries(tkt_tests PRIVATE tkt_tools tkt_flags)
target_compile_definitions(tkt_tests PRIVATE TKT_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

foreach(group allocation repeatability engine hand text measure render strings tone)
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
        add_executable(${plugin}Tests AllocationCounter.cpp main.cpp plugin_tests.cpp)
        target_link_libraries(${plugin}Tests PRIVATE ${plugin})
        target_include_directories(${plugin}Tests PRIVATE
            "${PROJECT_SOURCE_DIR}/plugins" $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${plugin}Tests PRIVATE $<TARGET_PROPERTY:${plugin},COMPILE_DEFINITIONS>)
        add_test(NAME plugin_${plugin} COMMAND ${plugin}Tests plugin)
    endforeach()
endif()
