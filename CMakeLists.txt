cmake_minimum_required(VERSION 3.22)
# Windows: one C++ runtime for everything, built in, so users need not install it.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")
project(prophet6_editor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(p6_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
  endif()
endfunction()

# Protocol library: no OS calls, no threads.
add_library(p6core STATIC
  core/src/SysEx.cpp core/src/Nrpn.cpp core/src/Program.cpp
  core/src/Parameters.cpp core/src/SimulatedSynth.cpp core/src/ByteMapper.cpp
  core/src/Backup.cpp core/src/LiveSync.cpp core/src/Values.cpp core/src/Library.cpp)
target_include_directories(p6core PUBLIC core/include)
p6_warnings(p6core)

add_executable(p6info tools/p6info.cpp)
target_link_libraries(p6info PRIVATE p6core)
p6_warnings(p6info)

enable_testing()
add_executable(p6tests tests/tests.cpp)
target_link_libraries(p6tests PRIVATE p6core)
p6_warnings(p6tests)
add_test(NAME p6tests COMMAND p6tests)

option(P6_BUILD_APP "Build the standalone app (downloads libremidi and Visage)" ON)
if(P6_BUILD_APP)
  add_subdirectory(app)
  option(P6_BUILD_PLUGINS "Build the plugins (also downloads CLAP and the VST3 and AudioUnit SDKs)" ON)
  if(P6_BUILD_PLUGINS)
    add_subdirectory(plugin)
  endif()
endif()
