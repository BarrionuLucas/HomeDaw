cmake_minimum_required(VERSION 3.22)
project(HomeDawProva VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# JUCE preso em uma versao exata: o resultado da prova so vale para o que foi testado.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Instrumento de mentira com 16 saidas estereo. Faz o papel do plugin de bateria.
juce_add_plugin(KitFalso
    PRODUCT_NAME KitFalso
    COMPANY_NAME HomeDaw
    PLUGIN_MANUFACTURER_CODE Hdaw
    PLUGIN_CODE Kit1
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_AUTO_MANIFEST FALSE)
target_sources(KitFalso PRIVATE plugin/KitFalso.cpp)
target_compile_definitions(KitFalso PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(KitFalso
    PRIVATE juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags)

# Motor nativo, carregado pela JVM por JNI.
find_package(Java REQUIRED COMPONENTS Runtime Development)
find_package(JNI REQUIRED)
add_library(motor SHARED motor/Motor.cpp)
target_include_directories(motor PRIVATE ${JNI_INCLUDE_DIRS})
target_compile_definitions(motor PRIVATE
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_STANDALONE_APPLICATION=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    $<IF:$<CONFIG:Debug>,DEBUG=1,NDEBUG=1>)
target_link_libraries(motor PRIVATE
    juce::juce_audio_formats
    juce::juce_audio_processors_headless
    juce::juce_events
    juce::juce_recommended_config_flags)

# cmake --build build --config Release --target rodar
get_target_property(kit_vst3 KitFalso_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
add_custom_target(rodar
    COMMAND ${Java_JAVAC_EXECUTABLE} -d "${CMAKE_BINARY_DIR}/classes" "${CMAKE_SOURCE_DIR}/java/Prova.java"
    COMMAND ${Java_JAVA_EXECUTABLE} -Xmx256m -cp "${CMAKE_BINARY_DIR}/classes" Prova
            "$<TARGET_FILE:motor>" "${kit_vst3}" "${CMAKE_BINARY_DIR}/pistas"
    USES_TERMINAL VERBATIM)
add_dependencies(rodar motor KitFalso_VST3)
