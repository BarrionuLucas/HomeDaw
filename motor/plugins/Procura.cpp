// SPDX-License-Identifier: AGPL-3.0-only

#include "plugins/Procura.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <thread>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

namespace homedaw
{
namespace
{
constexpr const char* raiz = "HOMEDAW-PLUGINS";
constexpr const char* marcaDeProblema = "PROBLEMA";
constexpr int folgaDoFilho = 30000; // ms depois do limite do pai
} // namespace

void vigiarEsteProcesso (int ms)
{
    std::thread ([ms]
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (ms));

       #if JUCE_WINDOWS
        // ExitProcess rodaria o fechamento das DLLs, que pode travar junto com o plugin.
        TerminateProcess (GetCurrentProcess(), 2);
       #else
        std::_Exit (2);
       #endif
    }).detach();
}

const ProblemaDePlugin* ListaDePlugins::problemaDe (const juce::String& arquivo) const
{
    for (const auto& p : problemas)
        if (p.arquivo == arquivo)
            return &p;

    return nullptr;
}

ListaDePlugins ListaDePlugins::ler (const juce::File& arquivo)
{
    ListaDePlugins lista;

    if (const auto xml = juce::parseXMLIfTagMatches (arquivo, raiz))
    {
        for (const auto* filho : xml->getChildIterator())
        {
            juce::PluginDescription descricao;

            if (filho->hasTagName (marcaDeProblema))
                lista.problemas.push_back ({ filho->getStringAttribute ("arquivo"),
                                             filho->getStringAttribute ("motivo") });
            else if (descricao.loadFromXml (*filho))
                lista.plugins.push_back (descricao);
        }
    }

    return lista;
}

juce::Result ListaDePlugins::salvar (const juce::File& arquivo) const
{
    juce::XmlElement xml (raiz);

    for (const auto& descricao : plugins)
        xml.addChildElement (descricao.createXml().release());

    for (const auto& p : problemas)
    {
        auto* filho = xml.createNewChildElement (marcaDeProblema);
        filho->setAttribute ("arquivo", p.arquivo);
        filho->setAttribute ("motivo", p.motivo);
    }

    if (auto pasta = arquivo.getParentDirectory().createDirectory(); pasta.failed())
        return pasta;

    return arquivo.replaceWithText (xml.toString()) ? juce::Result::ok()
                                                    : juce::Result::fail ("nao_foi_possivel_salvar");
}

juce::File ListaDePlugins::arquivoPadrao()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("HomeDaw")
        .getChildFile ("plugins.xml");
}

int descreverPlugin (const juce::String& arquivo, const juce::File& destino)
{
   #if JUCE_WINDOWS
    // Sem a janela "o programa parou de funcionar", que deixaria o processo esperando um clique.
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
   #endif

    vigiarEsteProcesso (Procura::limitePadrao + folgaDoFilho);

    ListaDePlugins achados;

    {
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> descricoes;
        vst3.findAllTypesForFile (descricoes, arquivo);

        for (const auto* descricao : descricoes)
        {
            // Abre de verdade: e assim que um plugin que cai ao abrir aparece, e so com ele
            // aberto da para contar as saidas.
            juce::String erro;
            auto plugin = vst3.createInstanceFromDescription (*descricao, 48000.0, 512, erro);

            if (plugin == nullptr)
                continue;

            plugin->enableAllBuses();

            auto completa = *descricao;
            completa.numInputChannels = plugin->getTotalNumInputChannels();
            completa.numOutputChannels = plugin->getTotalNumOutputChannels();
            achados.plugins.push_back (completa);
        }
    }

    if (achados.plugins.empty())
        return 1;

    return achados.salvar (destino).wasOk() ? 0 : 1;
}

Procura::Procura (juce::StringArray c, int limiteMs)
    : comando (std::move (c)), limite (limiteMs)
{
}

Procura Procura::peloProprioPrograma (int limiteMs)
{
    const auto programa = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    return Procura ({ programa.getFullPathName(), argumentoDeProcura }, limiteMs);
}

juce::FileSearchPath Procura::pastasPadrao()
{
    juce::VST3PluginFormat vst3;
    return vst3.getDefaultLocationsToSearch();
}

juce::StringArray Procura::arquivosVst3 (const juce::FileSearchPath& pastas)
{
    juce::VST3PluginFormat vst3;
    return vst3.searchPathsForPlugins (pastas, true, false);
}

void Procura::examinar (const juce::String& arquivo, ListaDePlugins& lista) const
{
    std::erase_if (lista.plugins, [&arquivo] (const juce::PluginDescription& d) { return d.fileOrIdentifier == arquivo; });
    std::erase_if (lista.problemas, [&arquivo] (const ProblemaDePlugin& p) { return p.arquivo == arquivo; });

    const juce::TemporaryFile resposta (".xml");

    auto argumentos = comando;
    argumentos.add (arquivo);
    argumentos.add (resposta.getFile().getFullPathName());

    juce::ChildProcess filho;

    // Sem canais: o que o plugin escrever no stdout nao atrapalha nem enche o cano.
    if (! filho.start (argumentos, 0))
    {
        lista.problemas.push_back ({ arquivo, juce::String::fromUTF8 ("a procura não iniciou") });
        return;
    }

    const auto comeco = juce::Time::getMillisecondCounter();

    while (filho.isRunning() && juce::Time::getMillisecondCounter() - comeco < (juce::uint32) limite
           && ! juce::Thread::currentThreadShouldExit())
        juce::Thread::sleep (20);

    // A sonda esta fechando no meio da procura: a lista vai ser descartada.
    if (juce::Thread::currentThreadShouldExit())
    {
        filho.kill();
        return;
    }

    const auto travou = filho.isRunning();

    if (travou)
    {
        filho.kill();
        filho.waitForProcessToFinish (5000);
    }

    auto achados = ListaDePlugins::ler (resposta.getFile());

    if (achados.plugins.empty())
    {
        lista.problemas.push_back ({ arquivo, juce::String::fromUTF8 (travou ? "demorou demais" : "caiu ou não abriu") });
        return;
    }

    // No Windows, o JUCE descreve um plugin em pasta pelo caminho da DLL de dentro. A lista guarda
    // o caminho pedido: e por ele que a proxima procura troca a entrada, e o JUCE abre os dois.
    for (auto& descricao : achados.plugins)
        descricao.fileOrIdentifier = arquivo;

    lista.plugins.insert (lista.plugins.end(), achados.plugins.begin(), achados.plugins.end());
}

} // namespace homedaw
