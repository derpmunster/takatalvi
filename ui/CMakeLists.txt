# The window. Its sources are compiled into each plugin, with that plugin's JUCE; only the typeface is a library.
juce_add_binary_data(tkt_ui_fonts NAMESPACE UiFonts HEADER_NAME UiFonts.h
    SOURCES fonts/Inter-Medium-subset.otf fonts/Inter-SemiBold-subset.otf)
set_target_properties(tkt_ui_fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(tkt_ui_sources)
foreach(file BoardEdit.h BoardModel.h Controls.cpp Controls.h Look.cpp Look.h MemoryBoards.h MixView.cpp MixView.h Parts.h ControllerModel.h
             Instrument.cpp Instrument.h InstrumentChoice.cpp InstrumentChoice.h InstrumentPicture.cpp InstrumentPicture.h
             InstrumentStage.cpp InstrumentStage.h InstrumentStrings.cpp InstrumentStrings.h Lightning.cpp Lightning.h PedalArt.cpp PedalArt.h PedalTile.cpp PedalTile.h PedalsView.cpp PedalsView.h
             PlayView.cpp PlayView.h PresetBar.cpp PresetBar.h PresetsView.cpp PresetsView.h RiffFiles.cpp RiffFiles.h RiffsView.cpp RiffsView.h
             TabStaff.cpp TabStaff.h Window.cpp Window.h)
    list(APPEND tkt_ui_sources "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
endforeach()
set(tkt_ui_sources "${tkt_ui_sources}" PARENT_SCOPE)
