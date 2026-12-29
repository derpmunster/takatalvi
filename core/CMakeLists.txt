add_library(takatalvi_core STATIC
    src/Engine.cpp
    src/Factory.cpp
    src/Hand.cpp
    src/Params.cpp
    src/PlaceholderString.cpp
    src/PresetText.cpp
    src/RiffText.cpp
    src/TextUtil.cpp)
target_include_directories(takatalvi_core PUBLIC include)
target_compile_features(takatalvi_core PUBLIC cxx_std_20)
target_link_libraries(takatalvi_core PRIVATE $<BUILD_INTERFACE:tkt_flags>)
