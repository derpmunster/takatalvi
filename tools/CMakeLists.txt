add_library(tkt_tools STATIC
    measure/Clicks.cpp
    measure/Fft.cpp
    measure/Json.cpp
    measure/Measure.cpp
    measure/Pitch.cpp
    measure/Wav.cpp
    render/Drums.cpp
    render/Render.cpp)
target_include_directories(tkt_tools PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tkt_tools PUBLIC takatalvi_core PRIVATE $<BUILD_INTERFACE:tkt_flags>)

if(TKT_BUILD_TOOLS)
    add_executable(takatalvi-render render/main.cpp)
    target_link_libraries(takatalvi-render PRIVATE tkt_tools tkt_flags)
endif()
