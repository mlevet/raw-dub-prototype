cmake_minimum_required(VERSION 3.22)
project(RawDubPrototype VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)

add_subdirectory(../DDD1BassTranslator/JUCE JUCE)

juce_add_gui_app(RawDubPrototype
    COMPANY_NAME "HomeMade"
    PRODUCT_NAME "Raw Dub Prototype"
)

juce_generate_juce_header(RawDubPrototype)

target_sources(RawDubPrototype PRIVATE
    Source/Main.cpp
    Source/MainComponent.h
    Source/MainComponent.cpp
    Source/MainComponentDrums.cpp
    Source/DrumBoard.h
    Source/DrumBoard.cpp
    Source/PhysicalKeys.h
    $<$<BOOL:${APPLE}>:Source/PhysicalKeys.mm>
    Source/AudioEngine.h
    Source/AudioEngine.cpp
    Source/KickSynth.h
    Source/BassVoice.h
    Source/BassV2Dsp.h
    Source/BassV2Mapping.h
    Source/BassV2Tables.h
    Source/BassV2Coeffs.h
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.h
    Source/SkankSynth.cpp
    Source/SnareSynth.h
    Source/ClapSynth.h
    Source/ClapCore.h
    Source/ClapShapes.h
    Source/BlockSynth.h
    Source/BlockCore.h
    Source/BlockShapes.h
    Source/ShakerSynth.h
    Source/ShakerCore.h
    Source/ShakerShapes.h
    Source/HatSynth.h
    Source/CymbalSynth.h
    Source/HatCore.h
    Source/CymbalCore.h
    Source/HatShapes.h
    Source/CymbalShapes.h
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.h
    Source/HiHatSynth.cpp
    Source/DubDelay.h
    Source/DubDelay.cpp
    Source/Sampler.h
    Source/Sampler.cpp
    Source/Resonator.h
    Source/PercSynth.h
    Source/PercSynth.cpp
    Source/LeadSynth.h
    Source/LeadSynth.cpp
    Source/PointCurve.h
    Source/SkankPatternSlot.h
    Source/StepPattern.h
    Source/StepLevel.h
    Source/StepButton.h
    Source/StepButton.cpp
    Source/CurveLaneEditor.h
    Source/ProjectIO.h
    Source/ProjectIO.cpp
    Source/BWLookAndFeel.h
)

target_compile_definitions(RawDubPrototype PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(RawDubPrototype PRIVATE
    $<$<BOOL:${APPLE}>:-framework\ Carbon>
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# Offline single-instrument renderer for measuring sound changes against
# the reference tracks - see Tools/RawDubRender.cpp and SOUND_PLAN.txt.
juce_add_console_app(RawDubRender
    PRODUCT_NAME "RawDubRender"
)

juce_generate_juce_header(RawDubRender)

target_sources(RawDubRender PRIVATE
    Tools/RawDubRender.cpp
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.cpp
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.cpp
    Source/DubDelay.cpp
    Source/Sampler.cpp
    Source/PercSynth.cpp
    Source/LeadSynth.cpp
)

target_compile_definitions(RawDubRender PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(RawDubRender PRIVATE
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# Non-GUI checks (project format / migrations) - see Tools/RawDubTests.cpp.
juce_add_console_app(RawDubTests
    PRODUCT_NAME "RawDubTests"
)

juce_generate_juce_header(RawDubTests)

target_sources(RawDubTests PRIVATE
    Tools/RawDubTests.cpp
    Source/AudioEngine.cpp
    Source/ProjectIO.cpp
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.cpp
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.cpp
    Source/DubDelay.cpp
    Source/Sampler.cpp
    Source/PercSynth.cpp
    Source/LeadSynth.cpp
)

target_compile_definitions(RawDubTests PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

# One AudioEngine is about 1 MB and several tests keep half a dozen of them in a single frame: every new drum engine adds ~20 KB per engine instance across
# the 16 slots and pushed the 8 MB default main-thread stack over the edge (segfault). The test binary asks for a 64 MB main-thread stack; the app keeps
# its AudioEngine as a member of a heap-allocated component.
if(APPLE)
    target_link_options(RawDubTests PRIVATE -Wl,-stack_size,0x4000000)
endif()

target_link_libraries(RawDubTests PRIVATE
    juce::juce_audio_formats
    juce::juce_data_structures   # UndoManager (EditController)
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# Writes the starter project demos/Steppers149.json - see Tools/RawDubDemo.cpp.
juce_add_console_app(RawDubDemo
    PRODUCT_NAME "RawDubDemo"
)

juce_generate_juce_header(RawDubDemo)

target_sources(RawDubDemo PRIVATE
    Tools/RawDubDemo.cpp
    Source/AudioEngine.cpp
    Source/ProjectIO.cpp
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.cpp
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.cpp
    Source/DubDelay.cpp
    Source/Sampler.cpp
    Source/PercSynth.cpp
    Source/LeadSynth.cpp
)

target_compile_definitions(RawDubDemo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(RawDubDemo PRIVATE
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

juce_add_console_app(RawDubBassParity
    PRODUCT_NAME "RawDubBassParity"
)
juce_generate_juce_header(RawDubBassParity)
target_sources(RawDubBassParity PRIVATE
    Tools/RawDubBassParity.cpp
    Source/AudioEngine.cpp
    Source/ProjectIO.cpp
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.cpp
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.cpp
    Source/DubDelay.cpp
    Source/Sampler.cpp
    Source/PercSynth.cpp
    Source/LeadSynth.cpp
)
target_compile_definitions(RawDubBassParity PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RawDubBassParity PRIVATE juce::juce_audio_formats juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Phase 0 safety net - see docs/DESIGN_REVIEW.md.
# RawDubRegressions: DSP contract checks and known-failure reproductions.
# RawDubBaseline: golden renders of demos/*.json and callback timing.
set(RAWDUB_ENGINE_SOURCES
    Source/AudioEngine.cpp
    Source/ProjectIO.cpp
    Source/KickSynth.cpp
    Source/BassVoice.cpp
    Source/SkankSynth.cpp
    Source/SnareSynth.cpp
    Source/ClapSynth.cpp
    Source/BlockSynth.cpp
    Source/ShakerSynth.cpp
    Source/HatSynth.cpp
    Source/CymbalSynth.cpp
    Source/HiHatSynth.cpp
    Source/DubDelay.cpp
    Source/Sampler.cpp
    Source/PercSynth.cpp
    Source/LeadSynth.cpp
)

# Build fingerprint, so a baseline records exactly what produced it.
execute_process(
    COMMAND git -C ${CMAKE_CURRENT_SOURCE_DIR}/../DDD1BassTranslator/JUCE rev-parse --short=12 HEAD
    OUTPUT_VARIABLE RAWDUB_JUCE_REV
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT RAWDUB_JUCE_REV)
    set(RAWDUB_JUCE_REV "unknown")
endif()
string(TOUPPER "${CMAKE_BUILD_TYPE}" RAWDUB_BUILD_TYPE_UPPER)
set(RAWDUB_FLAGS "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${RAWDUB_BUILD_TYPE_UPPER}}")

foreach(tool RawDubRegressions RawDubBaseline)
    juce_add_console_app(${tool} PRODUCT_NAME "${tool}")
    juce_generate_juce_header(${tool})
    target_sources(${tool} PRIVATE Tools/${tool}.cpp ${RAWDUB_ENGINE_SOURCES})
    target_compile_definitions(${tool} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        RAWDUB_JUCE_REV="${RAWDUB_JUCE_REV}"
        RAWDUB_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
        RAWDUB_CXX_FLAGS="${RAWDUB_FLAGS}"
    )
    target_link_libraries(${tool} PRIVATE
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endforeach()
target_link_libraries(RawDubBaseline PRIVATE juce::juce_cryptography)   # juce::SHA256
