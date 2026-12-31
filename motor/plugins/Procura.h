// SPDX-License-Identifier: AGPL-3.0-only
// Procurar plugins em outro processo: um plugin que cai ou trava nao derruba o programa.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace homedaw
{

/** Faz o executavel descrever um arquivo e sair: --procurar <arquivo> <destino.xml>. */
inline constexpr const char* argumentoDeProcura = "--procurar";

struct ProblemaDePlugin
{
    juce::String arquivo;
    juce::String motivo;
};

/** O resultado das procuras, como fica em %APPDATA%/HomeDaw/plugins.xml. */
struct ListaDePlugins
{
    std::vector<juce::PluginDescription> plugins;
    std::vector<ProblemaDePlugin> problemas;

    /** Nulo se o arquivo nao deu problema. */
    const ProblemaDePlugin* problemaDe (const juce::String& arquivo) const;

    /** Vazia se o arquivo nao existir ou nao der para ler. */
    static ListaDePlugins ler (const juce::File& arquivo);
    juce::Result salvar (const juce::File& arquivo) const;

    static juce::File arquivoPadrao();
};

/** Modo filho: encerra este processo a forca se ele durar mais que ms. O limite do pai so vale
    enquanto o pai viver; sem isto, um plugin travado ficaria rodando depois de o programa fechar. */
void vigiarEsteProcesso (int ms);

/** Modo filho. Abre cada plugin do arquivo e so depois de fechar tudo grava as descricoes
    em destino: se o plugin cair em qualquer ponto, nao sobra resposta. */
int descreverPlugin (const juce::String& arquivo, const juce::File& destino);

class Procura
{
public:
    static constexpr int limitePadrao = 60000; // ms por arquivo

    /** comando: o executavel e os argumentos que vem antes de <arquivo> <destino>. */
    explicit Procura (juce::StringArray comando, int limiteMs = limitePadrao);

    /** Chama o proprio executavel com --procurar. */
    static Procura peloProprioPrograma (int limiteMs = limitePadrao);

    /** Onde o VST3 manda instalar os plugins; no Windows, Common Files/VST3. */
    static juce::FileSearchPath pastasPadrao();

    static juce::StringArray arquivosVst3 (const juce::FileSearchPath& pastas);

    /** Examina um arquivo e troca o que a lista sabia dele. Espera o processo filho:
        chame fora da thread principal. */
    void examinar (const juce::String& arquivo, ListaDePlugins& lista) const;

private:
    juce::StringArray comando;
    int limite;
};

} // namespace homedaw
