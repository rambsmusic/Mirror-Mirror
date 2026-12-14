cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel) unless the caller overrides it.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")

# Windows: link the C++ runtime statically so users don't need to install the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(MirrorMirror VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MM_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(MM_BUILD_TESTS "Build the DSP unit tests" ON)

add_subdirectory(dsp)

if(MM_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()

if(MM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
