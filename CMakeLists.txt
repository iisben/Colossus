cmake_minimum_required(VERSION 3.22)

# ---------------------------------------------------------------------------
# COLOSSUS — makes any sound gigantic.  Benerator Audio.
# ---------------------------------------------------------------------------
option(COLOSSUS_UNIVERSAL "Build the plug-ins as arm64+x86_64 universal binaries" ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(COLOSSUS_UNIVERSAL)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(Colossus VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# JUCE pinned to a fixed stable JUCE 8 tag.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# Catch2 for the offline-render test suite.
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.1
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

# ---------------------------------------------------------------------------
# Build-time impulse-response generator (pure C++, no JUCE): writes the factory
# IR WAVs that are then embedded with juce_add_binary_data.  Not optional: the
# factory impulses are part of the plug-in, so CMake stops if it is missing.
# ---------------------------------------------------------------------------
# Our own sources are held to -Wall -Wextra (MSVC: /W4) with zero warnings.
set(COLOSSUS_WARNINGS $<IF:$<CXX_COMPILER_ID:MSVC>,/W4,-Wall;-Wextra>)

add_executable(ColossusIRGen tools/IRGen/IRGen.cpp)
set_target_properties(ColossusIRGen PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
target_compile_options(ColossusIRGen PRIVATE ${COLOSSUS_WARNINGS} $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-O2>)
set(COLOSSUS_IR_NAMES Cathedral Silo Tunnel Canyon Void)
set(COLOSSUS_IR_DIR ${CMAKE_CURRENT_BINARY_DIR}/GeneratedIRs)
set(COLOSSUS_IR_FILES)
foreach(ir ${COLOSSUS_IR_NAMES})
    list(APPEND COLOSSUS_IR_FILES ${COLOSSUS_IR_DIR}/IR_${ir}.wav)
endforeach()
add_custom_command(
    OUTPUT ${COLOSSUS_IR_FILES}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${COLOSSUS_IR_DIR}
    COMMAND ColossusIRGen ${COLOSSUS_IR_DIR}
    DEPENDS ColossusIRGen
    COMMENT "Generating factory impulse responses"
    VERBATIM)
add_custom_target(ColossusGenerateIRs DEPENDS ${COLOSSUS_IR_FILES})
# Recorded spaces, prepared by tools/Spaces/prepare_spaces.py (credit and licence: Assets/Spaces/LICENSE.txt).
set(COLOSSUS_RECORDED_IRS)
foreach(ir CoveredSlip YarnStore Submarine Shelter)
    list(APPEND COLOSSUS_RECORDED_IRS ${CMAKE_CURRENT_SOURCE_DIR}/Assets/Spaces/IR_${ir}.wav)
endforeach()
juce_add_binary_data(ColossusIRData HEADER_NAME ColossusIRData.h NAMESPACE ColossusIRs SOURCES ${COLOSSUS_IR_FILES} ${COLOSSUS_RECORDED_IRS})
add_dependencies(ColossusIRData ColossusGenerateIRs)

# ---------------------------------------------------------------------------
# Shared code: every DSP/UI/preset source, linked into the plug-in and the
# test/benchmark tool (compiled separately for each, Pamplejuce style).
# ---------------------------------------------------------------------------
file(GLOB_RECURSE COLOSSUS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)

add_library(ColossusCore INTERFACE)
target_sources(ColossusCore INTERFACE ${COLOSSUS_SOURCES})
target_include_directories(ColossusCore INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
target_compile_definitions(ColossusCore INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    COLOSSUS_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(ColossusCore INTERFACE ColossusIRData juce::juce_audio_utils juce::juce_dsp)

set_source_files_properties(${COLOSSUS_SOURCES} PROPERTIES COMPILE_OPTIONS "${COLOSSUS_WARNINGS}")

# ---------------------------------------------------------------------------
# The plug-in: VST3 everywhere, AU on macOS.
# ---------------------------------------------------------------------------
juce_add_plugin(Colossus
    COMPANY_NAME "Benerator Audio"
    COMPANY_WEBSITE "https://beneratoraudio.com"
    BUNDLE_ID com.beneratoraudio.colossus
    PLUGIN_MANUFACTURER_CODE Bnra
    PLUGIN_CODE Clss
    FORMATS VST3 AU
    PRODUCT_NAME "Colossus"
    PLUGIN_NAME "Colossus"
    DESCRIPTION "Makes any sound gigantic"
    VERSION ${PROJECT_VERSION}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Reverb Spatial)

target_link_libraries(Colossus PRIVATE
    ColossusCore
    juce::juce_recommended_config_flags)

# macOS: ad-hoc sign every bundle after it is built (no developer account needed).
if(APPLE)
    foreach(fmt VST3 AU)
        if(TARGET Colossus_${fmt})
            add_custom_command(TARGET Colossus_${fmt} POST_BUILD
                COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:Colossus_${fmt}>"
                COMMENT "Ad-hoc signing Colossus ${fmt}"
                VERBATIM)
        endif()
    endforeach()
endif()

# ---------------------------------------------------------------------------
# Test + benchmark tool (native arch only, for speed).
# ---------------------------------------------------------------------------
file(GLOB COLOSSUS_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Tests/*.h)
juce_add_console_app(ColossusTests PRODUCT_NAME "ColossusTests")
target_sources(ColossusTests PRIVATE ${COLOSSUS_TEST_SOURCES})
set_source_files_properties(${COLOSSUS_TEST_SOURCES} PROPERTIES COMPILE_OPTIONS "${COLOSSUS_WARNINGS}")
target_link_libraries(ColossusTests PRIVATE
    ColossusCore
    Catch2::Catch2
    juce::juce_recommended_config_flags)
set_target_properties(ColossusTests PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
foreach(t Catch2 Catch2WithMain)
    if(TARGET ${t})
        set_target_properties(${t} PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Offline renderer for measurements and listening tests (scripts/quality.sh).
# ---------------------------------------------------------------------------
juce_add_console_app(ColossusRender PRODUCT_NAME "ColossusRender")
target_sources(ColossusRender PRIVATE tools/Render/Main.cpp)
set_source_files_properties(tools/Render/Main.cpp PROPERTIES COMPILE_OPTIONS "${COLOSSUS_WARNINGS}")
target_link_libraries(ColossusRender PRIVATE
    ColossusCore
    juce::juce_recommended_config_flags)
set_target_properties(ColossusRender PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}" EXCLUDE_FROM_ALL ON)
