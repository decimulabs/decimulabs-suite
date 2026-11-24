cmake_minimum_required(VERSION 3.22)
project(DecimulCandombe VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SUITE_THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party)

# Test del motor (C++ puro, sin JUCE): cmake -DDECIMU_CANDOMBE_ENGINE_ONLY=ON
# arma sólo CandombeEngineTest (rápido, no baja JUCE).
option(DECIMU_CANDOMBE_ENGINE_ONLY "Build only the engine test (no JUCE)" OFF)
if(DECIMU_CANDOMBE_ENGINE_ONLY)
    add_executable(CandombeEngineTest tests/EngineTest.cpp)
    target_include_directories(CandombeEngineTest PRIVATE ${SUITE_THIRD_PARTY})
    target_compile_options(CandombeEngineTest PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8 /O2>)
    return()
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# "Look" compartido de toda la suite — ver shared/CMakeLists.txt y el README de la raíz.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared ${CMAKE_CURRENT_BINARY_DIR}/decimu-shared)

juce_add_plugin(DecimulCandombe
    COMPANY_NAME "DecimuLabs"
    COMPANY_WEBSITE "https://www.decimulabs.com"
    COMPANY_COPYRIGHT "decimulabs"
    PLUGIN_MANUFACTURER_CODE Dcml
    PLUGIN_CODE Dcd1
    FORMATS VST3 Standalone
    PRODUCT_NAME "La Maquina de Hacer Candombe"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(DecimulCandombe PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SampleLibrary.cpp
    Source/CandombeUi.cpp
    Source/SequencerPage.cpp
)

# Fotos de los tambores y guarda (del diseño de Mundo Marini) y la tipografía Bebas Neue (OFL).
juce_add_binary_data(CandombeAssets
    HEADER_NAME CandombeData.h
    NAMESPACE CandombeData
    SOURCES
        Assets/drum-chico.jpg
        Assets/drum-piano.jpg
        Assets/drum-repique.jpg
        Assets/guarda.jpg
        Assets/BebasNeue-Regular.ttf
)
set_target_properties(CandombeAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_include_directories(DecimulCandombe PRIVATE ${SUITE_THIRD_PARTY})

# Ídem el resto de la suite: sin esto, MSVC corrompe literales no-ASCII.
target_compile_options(DecimulCandombe PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_compile_definitions(DecimulCandombe PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DecimulCandombe PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_gui_extra
    decimu_shared_ui
    CandombeAssets
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# Después de compilar, el pack Lite (si existe) se copia dentro del bundle VST3:
#   La Maquina de Hacer Candombe.vst3/Contents/Resources/Lite
# (al bundle de la carpeta de build y a la copia ya instalada en VST3).
set(CANDOMBE_LITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../candombe-pack/Lite" CACHE PATH "Carpeta del pack Lite ya convertido")
if(EXISTS "${CANDOMBE_LITE_DIR}/manifest.xml")
    add_custom_command(TARGET DecimulCandombe_VST3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CANDOMBE_LITE_DIR}"
                "${CMAKE_CURRENT_BINARY_DIR}/DecimulCandombe_artefacts/$<CONFIG>/VST3/La Maquina de Hacer Candombe.vst3/Contents/Resources/Lite"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CANDOMBE_LITE_DIR}"
                "C:/Program Files/Common Files/VST3/La Maquina de Hacer Candombe.vst3/Contents/Resources/Lite"
        VERBATIM)
endif()

# Herramienta que convierte los WAV del pack (candombe-pack/src) a FLAC y arma el manifiesto.
option(DECIMU_CANDOMBE_TOOLS "Build the pack builder tool" OFF)
if(DECIMU_CANDOMBE_TOOLS)
    juce_add_console_app(CandombePackBuilder PRODUCT_NAME "CandombePackBuilder")
    target_sources(CandombePackBuilder PRIVATE tools/PackBuilder.cpp)
    target_compile_options(CandombePackBuilder PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(CandombePackBuilder PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(CandombePackBuilder PRIVATE
        juce::juce_audio_formats
        juce::juce_recommended_config_flags)
endif()

# Test de la UI y de la carga del pack (opcional): cmake -DDECIMU_CANDOMBE_UISHOT=ON
option(DECIMU_CANDOMBE_UISHOT "Build the UI screenshot tool" OFF)
if(DECIMU_CANDOMBE_UISHOT)
    juce_add_console_app(CandombeUiShot PRODUCT_NAME "CandombeUiShot")
    target_sources(CandombeUiShot PRIVATE tests/UiShot.cpp)
    target_include_directories(CandombeUiShot PRIVATE ${SUITE_THIRD_PARTY})
    target_compile_options(CandombeUiShot PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(CandombeUiShot PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(CandombeUiShot PRIVATE
        DecimulCandombe
        decimu_shared_ui
        CandombeAssets
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
