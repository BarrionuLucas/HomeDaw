// SPDX-License-Identifier: AGPL-3.0-only

#include "plugins/Hospedeiro.h"
#include "plugins/Procura.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <thread>

namespace
{
using namespace homedaw;

constexpr double taxaDoTeste = 48000.0;
constexpr int bloco = 256;

/** O que o KitFalso guarda no estado. */
struct EstadoDoKit
{
    int notas = 0;
    double bpm = 0.0;
    juce::int64 amostra = -1;
    double inicioDoCompasso = -1.0;
    bool tocando = false;

    /** Le o estado() do hospedeiro, que o JUCE embrulha em XML com o do plugin em base64. */
    static EstadoDoKit ler (const juce::MemoryBlock& doHospedeiro)
    {
        juce::MemoryBlock dados;

        if (const auto xml = juce::AudioProcessor::getXmlFromBinary (doHospedeiro.getData(),
                                                                     (int) doHospedeiro.getSize()))
            if (const auto* componente = xml->getChildByName ("IComponent"))
                dados.fromBase64Encoding (componente->getAllSubText());

        juce::MemoryInputStream entrada (dados, false);
        EstadoDoKit e;
        e.notas = entrada.readInt();
        e.bpm = entrada.readDouble();
        e.amostra = entrada.readInt64();
        e.inicioDoCompasso = entrada.readDouble();
        e.tocando = entrada.readBool();
        return e;
    }
};

struct TestePlugins final : public juce::UnitTest
{
    TestePlugins() : juce::UnitTest ("Plugins", "plugins") {}

    void runTest() override
    {
        const juce::File kit (HOMEDAW_KitFalso);
        const juce::File queCai (HOMEDAW_KitQueCai);

        ListaDePlugins lista;
        testarProcura (kit, queCai, lista);
        testarVigiaDoFilho();
        testarLista (lista);

        if (lista.plugins.empty())
            return;

        const auto descricao = lista.plugins.front();
        testarSom (descricao);
        testarEstado (descricao);
        testarJanela (descricao);
        testarTrocaComSomLigado (descricao);
        testarPluginQueFalta (descricao);
    }

    void testarPluginQueFalta (juce::PluginDescription descricao)
    {
        beginTest ("plugin que nao esta neste computador: erro, e o resto segue");

        Hospedeiro hospedeiro;
        descricao.fileOrIdentifier = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                         .getChildFile ("NaoExiste.vst3")
                                         .getFullPathName();

        expectEquals (hospedeiro.carregar (descricao, taxaDoTeste, bloco).getErrorMessage(),
                      juce::String ("plugin_faltando"));
        expect (! hospedeiro.carregado());
        expect (hospedeiro.detalhe().isNotEmpty());
        expect (hospedeiro.estado().isEmpty());

        juce::AudioBuffer<float> destino (2, bloco);
        expectEquals (hospedeiro.processar (destino, bloco, {}, {}), 0);
    }

    static juce::String executavel()
    {
        return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    }

    void testarProcura (const juce::File& kit, const juce::File& queCai, ListaDePlugins& lista)
    {
        beginTest ("acha os arquivos da pasta");
        const auto achados = Procura::arquivosVst3 (juce::FileSearchPath (kit.getParentDirectory().getFullPathName()));
        expect (achados.contains (kit.getFullPathName()), achados.joinIntoString (", "));

        const auto procura = Procura::peloProprioPrograma (30000);

        beginTest ("o plugin que cai entra nos problemas e nao derruba nada");
        procura.examinar (queCai.getFullPathName(), lista);
        expect (lista.plugins.empty());
        expect (lista.problemaDe (queCai.getFullPathName()) != nullptr);

        beginTest ("a procura segue: o KitFalso aparece com 32 canais de saida");
        procura.examinar (kit.getFullPathName(), lista);
        expectEquals ((int) lista.plugins.size(), 1);
        expectEquals ((int) lista.problemas.size(), 1);

        if (! lista.plugins.empty())
        {
            expectEquals (lista.plugins.front().name, juce::String ("KitFalso"));
            expectEquals (lista.plugins.front().fileOrIdentifier, kit.getFullPathName());
            expectEquals (lista.plugins.front().numOutputChannels, 32);
            expect (lista.plugins.front().isInstrument);
        }

        beginTest ("examinar de novo troca o que a lista sabia");
        procura.examinar (kit.getFullPathName(), lista);
        expectEquals ((int) lista.plugins.size(), 1);

        beginTest ("plugin que dorme para sempre e encerrado no limite");
        {
            const Procura lenta ({ executavel(), "--dormir" }, 1000);
            ListaDePlugins outra;
            const auto comeco = juce::Time::getMillisecondCounter();
            lenta.examinar (kit.getFullPathName(), outra);
            expect (juce::Time::getMillisecondCounter() - comeco < 15000u);
            expect (outra.plugins.empty());

            const auto* problema = outra.problemaDe (kit.getFullPathName());
            expect (problema != nullptr && problema->motivo == "demorou demais");
        }
    }

    void testarVigiaDoFilho()
    {
        beginTest ("o processo filho se encerra sozinho se ninguem o encerrar");

        juce::ChildProcess filho;
        expect (filho.start (juce::StringArray { executavel(), "--dormir-vigiado" }, 0));
        expect (filho.waitForProcessToFinish (10000));
        expectEquals ((int) filho.getExitCode(), 2); // saiu pelo vigia, e nao por ter caido
        filho.kill();
    }

    void testarLista (const ListaDePlugins& lista)
    {
        beginTest ("a lista salva volta igual");

        const juce::TemporaryFile arquivo (".xml");
        expect (lista.salvar (arquivo.getFile()).wasOk());

        const auto lida = ListaDePlugins::ler (arquivo.getFile());
        expectEquals (lida.plugins.size(), lista.plugins.size());
        expectEquals (lida.problemas.size(), lista.problemas.size());

        if (lida.plugins.size() == 1 && lista.plugins.size() == 1)
            expectEquals (lida.plugins.front().createIdentifierString(),
                          lista.plugins.front().createIdentifierString());

        expect (ListaDePlugins::ler (juce::File ("/nao/existe.xml")).plugins.empty());
    }

    void testarSom (const juce::PluginDescription& descricao)
    {
        beginTest ("abre com 16 saidas e cada nota sai na sua, na amostra certa");

        Hospedeiro hospedeiro;
        const auto aberto = hospedeiro.carregar (descricao, taxaDoTeste, bloco);
        expect (aberto.wasOk(), hospedeiro.detalhe());

        if (aberto.failed())
            return;

        expect (hospedeiro.todasAsSaidas());
        expectEquals (hospedeiro.saidasEstereo(), 16);
        expectEquals (hospedeiro.nome(), juce::String ("KitFalso"));

        // Mais longo que o bloco preparado, para passar pela divisao em pedacos.
        constexpr int amostras = 3 * bloco;
        juce::AudioBuffer<float> destino (32, amostras);
        juce::MidiBuffer midi;

        for (int i = 0; i < 16; ++i)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + i, 1.0f), 10 + 40 * i);

        const Transporte transporte { 96000, 120.0, 3, 4, true };
        expectEquals (hospedeiro.processar (destino, amostras, midi, transporte), 16);

        for (int canal = 0; canal < 32; ++canal)
        {
            const auto onde = 10 + 40 * (canal / 2);
            int acesas = 0;

            for (int i = 0; i < amostras; ++i)
                if (std::abs (destino.getSample (canal, i)) > 0.5f)
                    ++acesas;

            expectEquals (acesas, 1, "canal " + juce::String (canal));
            expectWithinAbsoluteError (destino.getSample (canal, onde), 1.0f, 0.001f);
        }

        beginTest ("o plugin sabe onde a musica esta");

        // 96000 amostras a 120 BPM = 4 seminimas; em 3/4 o compasso comecou na 3.
        // O ultimo pedaco comeca 2 blocos depois.
        const auto visto = EstadoDoKit::ler (hospedeiro.estado());
        expectEquals (visto.notas, 16);
        expectWithinAbsoluteError (visto.bpm, 120.0, 0.001);
        expectEquals (visto.amostra, (juce::int64) 96000 + 2 * bloco);
        expectWithinAbsoluteError (visto.inicioDoCompasso, 3.0, 0.001);
        expect (visto.tocando);

        beginTest ("parado, a posicao nao anda entre os pedacos de um bloco grande");
        hospedeiro.processar (destino, amostras, {}, { 96000, 120.0, 3, 4, false });
        const auto parado = EstadoDoKit::ler (hospedeiro.estado());
        expectEquals (parado.amostra, (juce::int64) 96000);
        expect (! parado.tocando);

        beginTest ("destino menor que as saidas: sobra o que nao couber");
        juce::AudioBuffer<float> curto (2, bloco);
        juce::MidiBuffer uma;
        uma.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 5);
        expectEquals (hospedeiro.processar (curto, bloco, uma, {}), 16);
        expectWithinAbsoluteError (curto.getSample (1, 5), 1.0f, 0.001f);

        beginTest ("sem plugin sai silencio");
        hospedeiro.descarregar();
        expect (! hospedeiro.carregado());
        curto.setSample (0, 0, 1.0f);
        expectEquals (hospedeiro.processar (curto, bloco, uma, {}), 0);
        expectEquals (curto.getMagnitude (0, bloco), 0.0f);
        expectEquals (hospedeiro.abrirJanela().getErrorMessage(), juce::String ("plugin_faltando"));
    }

    void testarEstado (const juce::PluginDescription& descricao)
    {
        beginTest ("o estado salvo volta igual em uma instancia nova");

        Hospedeiro primeiro;
        expect (primeiro.carregar (descricao, taxaDoTeste, bloco).wasOk());

        juce::AudioBuffer<float> destino (32, bloco);
        juce::MidiBuffer midi;

        for (int i = 0; i < 3; ++i)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), i);

        primeiro.processar (destino, bloco, midi, { 0, 96.0, 4, 4, true });
        const auto guardado = primeiro.estado();
        expectEquals (EstadoDoKit::ler (guardado).notas, 3);

        Hospedeiro novo;
        expect (novo.carregar (descricao, taxaDoTeste, bloco).wasOk());
        expect (novo.estado() != guardado);
        expect (novo.carregar (descricao, taxaDoTeste, bloco, guardado).wasOk());
        expect (novo.estado() == guardado);
    }

    void testarJanela (const juce::PluginDescription& descricao)
    {
        beginTest ("a janela abre, fecha e abre de novo");

        Hospedeiro hospedeiro;
        expect (hospedeiro.carregar (descricao, taxaDoTeste, bloco).wasOk());
        expect (! hospedeiro.janelaAberta());
        expect (hospedeiro.abrirJanela().wasOk());
        expect (hospedeiro.janelaAberta());
        expect (hospedeiro.abrirJanela().wasOk()); // so traz para a frente
        expectEquals (hospedeiro.aberturasDaJanela(), 1);
        hospedeiro.fecharJanela();
        expect (! hospedeiro.janelaAberta());
        expect (hospedeiro.abrirJanela().wasOk());
        expectEquals (hospedeiro.aberturasDaJanela(), 2);

        beginTest ("o X da janela fecha");

        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* janela = dynamic_cast<juce::DocumentWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)))
                janela->closeButtonPressed();

        expect (! hospedeiro.janelaAberta());

        beginTest ("descarregar com a janela aberta nao deixa nada para tras");
        expect (hospedeiro.abrirJanela().wasOk());
        hospedeiro.descarregar();
        expectEquals (juce::TopLevelWindow::getNumTopLevelWindows(), 0);
    }

    void testarTrocaComSomLigado (const juce::PluginDescription& descricao)
    {
        beginTest ("carregar e descarregar com o som ligado");

        Hospedeiro hospedeiro;
        std::atomic<bool> parar { false };
        std::atomic<int> comPlugin { 0 };

        std::thread som ([&]
        {
            juce::AudioBuffer<float> destino (32, bloco);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);

            while (! parar.load())
            {
                if (hospedeiro.processar (destino, bloco, midi, {}) > 0)
                    ++comPlugin;

                std::this_thread::yield();
            }
        });

        for (int i = 0; i < 5; ++i)
        {
            expect (hospedeiro.carregar (descricao, taxaDoTeste, bloco).wasOk());
            juce::Thread::sleep (20);
            hospedeiro.descarregar();
        }

        parar = true;
        som.join();
        expect (comPlugin.load() > 0);
    }
};

TestePlugins testePlugins;
} // namespace
