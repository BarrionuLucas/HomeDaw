// SPDX-License-Identifier: AGPL-3.0-only
// O que a sonda guarda ao fechar e restaura ao abrir, em %APPDATA%/HomeDaw/sonda.xml.
#pragma once

#include <juce_core/juce_core.h>

namespace homedaw
{

struct Ajustes
{
    juce::String placa;
    juce::String caminho;  // "asio", "exclusivo" ou "compartilhado"; vazio: automatico
    int bloco = 256;
    int entrada = 1;       // 1, 2 ou 3 (1+2)
    juce::String plugin;   // PluginDescription::createIdentifierString(); vazio: kit simples
    juce::MemoryBlock estado;

    /** Os valores padrao se o arquivo nao existir ou nao der para ler. */
    static Ajustes ler (const juce::File& arquivo);
    juce::Result salvar (const juce::File& arquivo) const;
};

} // namespace homedaw
