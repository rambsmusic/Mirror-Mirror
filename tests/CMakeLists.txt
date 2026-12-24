include(FetchContent)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

add_executable(mm_dsp_tests
    LoudnessMeterTests.cpp
    TruePeakMeterTests.cpp
    AudioRingTests.cpp
    SourceFaderTests.cpp
    LoudnessMatchTests.cpp
    DelayEstimatorTests.cpp
    ResamplerTests.cpp
    FeaturesTests.cpp
    HintsTests.cpp
    ListenTests.cpp
    FindingsTests.cpp)

target_link_libraries(mm_dsp_tests PRIVATE mm_dsp Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(mm_dsp_tests)
