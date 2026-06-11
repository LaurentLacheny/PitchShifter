cmake_minimum_required(VERSION 3.20)
project(PitchShifter VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Dependencies (via vcpkg) ----
find_package(portaudio CONFIG REQUIRED)
find_package(FFTW3f CONFIG REQUIRED)

# ---- Sources ----
set(SOURCES
    src/main.cpp
    src/WavReader.cpp
    src/PhaseVocoder.cpp
    src/MultimodeFilter.cpp
    src/VoiceProcessor.cpp
    src/AudioEngine.cpp
    src/ErbPitchShifter.cpp
)

add_executable(PitchShifter ${SOURCES})

target_include_directories(PitchShifter PRIVATE src)

target_link_libraries(PitchShifter PRIVATE
    portaudio
    FFTW3::fftw3f
)

# ---- Compiler flags ----
if(MSVC)
    target_compile_options(PitchShifter PRIVATE /O2 /fp:fast /W3)
    # Suppress MSVC security warnings for standard C functions
    target_compile_definitions(PitchShifter PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(PitchShifter PRIVATE -O3 -ffast-math -Wall -Wextra)
endif()

# ---- Install ----
install(TARGETS PitchShifter DESTINATION bin)
