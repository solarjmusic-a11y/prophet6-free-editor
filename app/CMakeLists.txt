include(FetchContent)

# Exact versions, so every build uses the same code.
set(LIBREMIDI_COMMIT 511120bf9cb7b5630012a6b606e260847ccc5283)
set(VISAGE_COMMIT c4b9f297693f1241c12312f4d3121c1c4b4017c5)

# On Windows use the classic MIDI API: it needs no extra downloads and works with every driver.
set(LIBREMIDI_NO_WINUWP ON CACHE BOOL "" FORCE)
set(LIBREMIDI_NO_WINMIDI ON CACHE BOOL "" FORCE)
set(LIBREMIDI_NO_NETWORK ON CACHE BOOL "" FORCE)
set(LIBREMIDI_NO_KEYBOARD ON CACHE BOOL "" FORCE)
set(VISAGE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(VISAGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(libremidi URL https://github.com/celtera/libremidi/archive/${LIBREMIDI_COMMIT}.tar.gz)
FetchContent_Declare(visage URL https://github.com/VitalAudio/visage/archive/${VISAGE_COMMIT}.tar.gz)
FetchContent_MakeAvailable(libremidi visage)

# Everything except the window, shared by the app, the plugins and the tests.
add_library(p6app STATIC ClockSender.cpp ClockSource.cpp NotePlayer.cpp SynthConnection.cpp SynthTasks.cpp)
target_compile_features(p6app PUBLIC cxx_std_20)
target_include_directories(p6app PUBLIC .)
target_link_libraries(p6app PUBLIC p6core libremidi::libremidi)
if(WIN32)
  target_compile_definitions(p6app PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  target_link_libraries(p6app PUBLIC winmm)
endif()

add_library(p6ui STATIC Controls.cpp Section.cpp GridSection.cpp EnvelopeSection.cpp OscillatorSection.cpp FilterSection.cpp AmpSection.cpp ModSection.cpp PlaySection.cpp SoundPanel.cpp LibraryView.cpp MainView.cpp)
target_link_libraries(p6ui PUBLIC p6app visage VisageEmbeddedFonts)

add_executable(Prophet6Editor WIN32 MACOSX_BUNDLE Main.cpp)
target_link_libraries(Prophet6Editor PRIVATE p6ui)
set_target_properties(Prophet6Editor PROPERTIES
  OUTPUT_NAME "Prophet-6 Editor"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<1:bin>"
  MACOSX_BUNDLE_BUNDLE_NAME "Prophet-6 Editor"
  MACOSX_BUNDLE_GUI_IDENTIFIER org.prophet6editor.app
  MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
  MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})

# The controls, without opening a window.
add_executable(p6uitest ../tests/uitest.cpp)
target_link_libraries(p6uitest PRIVATE p6ui)
add_test(NAME p6uitest COMMAND p6uitest)

# End-to-end test over virtual MIDI ports, which Windows does not offer.
if(APPLE)
  add_executable(p6miditest ../tests/miditest.cpp)
  target_link_libraries(p6miditest PRIVATE p6app)
  foreach(part live dumps lost channels newchannel jobs audition mapping replies)
    add_test(NAME p6miditest-${part} COMMAND p6miditest ${part})
    set_tests_properties(p6miditest-${part} PROPERTIES TIMEOUT 120)
  endforeach()
endif()
