include(FetchContent)

# Exact versions, so every build uses the same code. clap-wrapper downloads the VST3 and AudioUnit SDKs itself.
set(CLAP_COMMIT e0657772aac32bb40ab383d9bc2e342ee77aab6a)
set(CLAP_HELPERS_COMMIT a380c978f429103e08afc1d17e9efbf3e3c96ee2)
set(CLAP_WRAPPER_COMMIT c3a2531a5e66572b4246fc64271e2103d0de37bb)

enable_language(C)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES ON CACHE BOOL "" FORCE)

FetchContent_Declare(clap URL https://github.com/free-audio/clap/archive/${CLAP_COMMIT}.tar.gz)
FetchContent_Declare(clap-helpers URL https://github.com/free-audio/clap-helpers/archive/${CLAP_HELPERS_COMMIT}.tar.gz)
FetchContent_Declare(clap-wrapper URL https://github.com/free-audio/clap-wrapper/archive/${CLAP_WRAPPER_COMMIT}.tar.gz)
FetchContent_MakeAvailable(clap clap-helpers clap-wrapper)

add_library(p6plugin STATIC Plugin.cpp)
target_include_directories(p6plugin PUBLIC .)
target_compile_definitions(p6plugin PRIVATE P6_VERSION="${PROJECT_VERSION}")
if(WIN32)
  target_compile_definitions(p6plugin PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()
target_link_libraries(p6plugin PUBLIC p6ui clap clap-helpers clap-wrapper-extensions)

option(P6_INSTALL_PLUGINS "Copy the plugins to your plugin folders after building" OFF)
set(formats CLAP VST3)
if(APPLE)
  list(APPEND formats AUV2)
endif()
# Projects find the AU by its codes, so they must never change.
make_clapfirst_plugins(
  TARGET_NAME p6editor IMPL_TARGET p6plugin ENTRY_SOURCE Entry.cpp
  OUTPUT_NAME "Prophet-6 FREE Editor" BUNDLE_IDENTIFIER org.prophet6editor.plugin BUNDLE_VERSION ${PROJECT_VERSION}
  COPY_AFTER_BUILD ${P6_INSTALL_PLUGINS} PLUGIN_FORMATS ${formats}
  ASSET_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
  AUV2_MANUFACTURER_NAME "Prophet-6 Editor project" AUV2_MANUFACTURER_CODE "P6Ed" AUV2_SUBTYPE_CODE "p6ed" AUV2_INSTRUMENT_TYPE "aumu")

add_executable(p6plugintest ../tests/plugintest.cpp)
target_link_libraries(p6plugintest PRIVATE p6plugin)
add_test(NAME p6plugintest COMMAND p6plugintest)
set_tests_properties(p6plugintest PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE) # it measures time
