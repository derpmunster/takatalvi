file(GLOB_RECURSE model_sources CONFIGURE_DEPENDS src/strings/*.cpp src/tone/*.cpp src/pedals/*.cpp src/machine/*.cpp src/play/*.cpp)
add_library(takatalvi_core STATIC
    ${model_sources}
    src/Board.cpp
    src/BoardText.cpp
    src/ControllerText.cpp
    src/Engine.cpp
    src/EnginePlaying.cpp
    src/Factory.cpp
    src/Hand.cpp
    src/Macros.cpp
    src/Params.cpp
    src/PedalParams.cpp
    src/PlaceholderString.cpp
    src/PresetText.cpp
    src/RiffText.cpp
    src/TakeHumaniser.cpp
    src/TextUtil.cpp)
target_include_directories(takatalvi_core PUBLIC include)
target_compile_features(takatalvi_core PUBLIC cxx_std_20)
target_link_libraries(takatalvi_core PRIVATE $<BUILD_INTERFACE:tkt_flags>)
