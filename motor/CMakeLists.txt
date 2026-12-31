# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.22)

# Biblioteca do MSVC ligada por dentro: o programa nao pede instalador extra no PC de quem testa.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(HomeDawMotor VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Os textos das fontes sao UTF-8; sem isto o MSVC os le na pagina de codigo do Windows.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# JUCE preso em uma versao exata.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# As fontes ficam em listas e sao compiladas dentro de cada alvo. Nao transforme em
# biblioteca estatica com modulos do JUCE PUBLIC: eles seriam compilados de novo em
# cada alvo e o resultado sao simbolos duplicados.
set(FONTES_NUCLEO
    nucleo/DetectorDeFalhas.cpp
    nucleo/Gravador.cpp
    nucleo/KitSimples.cpp
    nucleo/LeitorDeMidi.cpp
    nucleo/MedidorDeLatencia.cpp
    nucleo/Relatorio.cpp
    nucleo/Sequenciador.cpp)
set(FONTES_PLACA
    placa/Escada.cpp
    placa/Placa.cpp
    placa/PlacaFalsa.cpp)
set(FONTES_PLUGINS
    plugins/Hospedeiro.cpp
    plugins/Procura.cpp)
set(FONTES_SONDA
    sonda/Ajustes.cpp
    sonda/Medicao.cpp
    sonda/Som.cpp)

set(MODULOS_JUCE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_core
    juce::juce_events)

function(homedaw_configurar alvo)
    target_include_directories(${alvo} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${alvo} PRIVATE
        JUCE_ASIO=1 # o JUCE 9 ja traz os cabecalhos do SDK do ASIO
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(${alvo}
        PRIVATE ${MODULOS_JUCE}
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endfunction()

enable_testing()

juce_add_console_app(testes PRODUCT_NAME "testes")
target_sources(testes PRIVATE
    testes/main.cpp
    testes/TesteDetector.cpp
    testes/TesteGravador.cpp
    testes/TesteKit.cpp
    testes/TesteLeitorDeMidi.cpp
    testes/TesteMedidor.cpp
    testes/TestePlaca.cpp
    testes/TestePlugins.cpp
    testes/TesteRelatorio.cpp
    testes/TesteSequenciador.cpp
    testes/TesteSonda.cpp
    testes/TesteTroca.cpp
    ${FONTES_NUCLEO}
    ${FONTES_PLACA}
    ${FONTES_PLUGINS}
    ${FONTES_SONDA})
homedaw_configurar(testes)
target_compile_definitions(testes PRIVATE HOMEDAW_EXEMPLOS="${CMAKE_CURRENT_SOURCE_DIR}/testes/exemplos")
add_test(NAME testes COMMAND testes)
set_tests_properties(testes PROPERTIES TIMEOUT 600)

# A sonda: a janela que prova a placa e o plugin antes de o resto do programa existir.
juce_add_gui_app(sonda PRODUCT_NAME "HomeDaw-sonda")
target_sources(sonda PRIVATE
    sonda/main.cpp
    sonda/Janela.cpp
    ${FONTES_SONDA}
    ${FONTES_NUCLEO}
    ${FONTES_PLACA}
    ${FONTES_PLUGINS})
homedaw_configurar(sonda)
target_link_libraries(sonda PRIVATE juce::juce_gui_basics)
target_compile_definitions(sonda PRIVATE HOMEDAW_VERSAO="${PROJECT_VERSION}")
# Abre a janela com uma placa de mentira, toca o groove por 5 s e sai. No Linux, com xvfb.
add_test(NAME sonda COMMAND sonda --autoteste)
set_tests_properties(sonda PROPERTIES TIMEOUT 120)

# Instrumentos de mentira para os testes: um com 16 saidas, outro que cai ao ser criado.
function(homedaw_plugin_de_teste nome codigo)
    juce_add_plugin(${nome}
        PRODUCT_NAME ${nome}
        COMPANY_NAME HomeDaw
        PLUGIN_MANUFACTURER_CODE Hdaw
        PLUGIN_CODE ${codigo}
        FORMATS VST3
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        VST3_AUTO_MANIFEST FALSE)
    target_sources(${nome} PRIVATE testes/plugins/${nome}.cpp)
    target_compile_definitions(${nome} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${nome}
        PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags)
    add_dependencies(testes ${nome}_VST3)
    target_compile_definitions(testes PRIVATE
        HOMEDAW_${nome}="$<GENEX_EVAL:$<TARGET_PROPERTY:${nome}_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
endfunction()

homedaw_plugin_de_teste(KitFalso Kit1)
homedaw_plugin_de_teste(KitQueCai Kit2)
