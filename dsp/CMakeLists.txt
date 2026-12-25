# Pure C++ DSP library. It has no JUCE dependency, so the unit tests build fast
# and the same code runs inside the plugin.
add_library(mm_dsp STATIC
    src/LoudnessMeter.cpp
    src/TruePeakMeter.cpp
    src/DelayEstimator.cpp
    src/Resampler.cpp
    src/Features.cpp
    src/Hints.cpp
    src/Listen.cpp
    src/Findings.cpp)

target_include_directories(mm_dsp PUBLIC include)
target_compile_features(mm_dsp PUBLIC cxx_std_17)
set_target_properties(mm_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(mm_dsp PRIVATE /W4)
else()
    target_compile_options(mm_dsp PRIVATE -Wall -Wextra)
endif()
