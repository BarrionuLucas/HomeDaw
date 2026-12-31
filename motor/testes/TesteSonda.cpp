// SPDX-License-Identifier: AGPL-3.0-only
// O som da sonda, a medicao de latencia e os ajustes guardados.

#include "placa/Placa.h"
#include "placa/PlacaFalsa.h"
#include "plugins/Hospedeiro.h"
#include "sonda/Ajustes.h"
#include "sonda/Medicao.h"
#include "sonda/Som.h"

#include <memory>

namespace
{
using namespace homedaw;

constexpr int bloco = 256;

/** O Som ligado a uma placa de mentira parada: o teste chama os blocos na mao. */
struct Bancada
{
    Hospedeiro hospedeiro;
    Gravador gravador;
    DetectorDeFalhas detector;
    Som som { hospedeiro, gravador, detector };
    PlacaFalsa placa { "Falsa", "Falsa", std::make_shared<EstadoFalso>() };

    juce::AudioBuffer<float> entrada { 2, bloco }, saida { 2, bloco };

    Bancada()
    {
        juce::BigInteger dois;
        dois.setRange (0, 2, true);
        placa.open (dois, dois, taxaDoProjeto, bloco);
        som.audioDeviceAboutToStart (&placa);
        entrada.clear();
    }

    void bloquear()
    {
        saida.clear();
        som.audioDeviceIOCallbackWithContext (entrada.getArrayOfReadPointers(), 2,
                                              saida.getArrayOfWritePointers(), 2, bloco, {});
    }
};

struct TesteSonda final : public juce::UnitTest
{
    TesteSonda() : juce::UnitTest ("Sonda", "sonda") {}

    void runTest() override
    {
        testarEntrada();
        testarGroove();
        testarGravacao();
        testarOuvirJunto();
        testarMedir();
        testarMedicaoInteira();
        testarAjustes();
    }

    void testarEntrada()
    {
        beginTest ("a entrada aparece no medidor e nao vai para a saida");
        Bancada b;

        for (int i = 0; i < bloco; ++i)
            b.entrada.setSample (0, i, 0.5f);

        b.bloquear();
        expectEquals (b.saida.getMagnitude (0, bloco), 0.0f);
        expectWithinAbsoluteError (b.som.picoDaEntrada[0].ler(), 0.5f, 0.001f);
        expectEquals (b.som.picoDaEntrada[1].ler(), 0.0f);
    }

    void testarGroove()
    {
        beginTest ("tocar comeca do inicio e o kit soa; parar silencia");
        Bancada b;
        b.som.trocarMusica (grooveEmbutido());
        b.som.tocar (true);
        b.bloquear();
        expect (b.saida.getMagnitude (0, bloco) > 0.05f);
        expectEquals (b.som.posicao(), (std::int64_t) bloco);

        for (int i = 0; i < 20; ++i)
            b.bloquear();

        b.som.tocar (true); // de novo: volta ao comeco
        b.bloquear();
        expectEquals (b.som.posicao(), (std::int64_t) bloco);

        b.som.tocar (false);

        for (int i = 0; i < 700; ++i) // mais de 3 s: o prato termina
            b.bloquear();

        b.bloquear();
        expect (b.saida.getMagnitude (0, bloco) < 0.001f);
    }

    void testarGravacao()
    {
        beginTest ("o arquivo gravado comeca na posicao 0 da musica");
        Bancada b;
        const juce::TemporaryFile arquivo (".wav");
        b.som.trocarMusica (grooveEmbutido());
        b.som.tocar (true);

        for (int i = 0; i < 10; ++i)
            b.bloquear();

        expect (b.gravador.comecar (arquivo.getFile(), 1).wasOk());
        b.som.gravar();

        for (int n = 0; n < 4; ++n)
        {
            for (int i = 0; i < bloco; ++i)
                b.entrada.setSample (0, i, (float) (n * bloco + i) / 4096.0f);

            b.bloquear();
        }

        expectEquals (b.som.posicao(), (std::int64_t) (4 * bloco));
        b.som.pararDeGravar();
        b.som.tocar (false);
        const auto r = b.gravador.terminar();
        expectEquals (r.amostras, (std::int64_t) (4 * bloco));

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> leitor (
            wav.createReaderFor (arquivo.getFile().createInputStream().release(), true));
        expect (leitor != nullptr);

        if (leitor != nullptr)
        {
            juce::AudioBuffer<float> lido (1, 4 * bloco);
            leitor->read (&lido, 0, 4 * bloco, 0, true, false);
            expectWithinAbsoluteError (lido.getSample (0, 0), 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (lido.getSample (0, 1000), 1000.0f / 4096.0f, 1.0e-5f);
        }
    }

    void testarOuvirJunto()
    {
        beginTest ("ouvir junto toca a gravacao adiantada pelo recuo");
        Bancada b;

        auto take = std::make_unique<juce::AudioBuffer<float>> (1, 4 * bloco);
        take->clear();
        take->setSample (0, 600, 0.8f);
        b.som.trocarGravacao (std::move (take));
        b.som.definirRecuo (100);
        b.som.ouvirJunto (true);
        b.som.tocar (true);

        b.bloquear(); // posicoes 0..255 -> gravacao 100..355
        expectEquals (b.saida.getMagnitude (0, bloco), 0.0f);
        b.bloquear(); // posicoes 256..511 -> gravacao 356..611
        expectWithinAbsoluteError (b.saida.getSample (0, 600 - 356), 0.8f, 1.0e-6f);
        expectWithinAbsoluteError (b.saida.getSample (1, 600 - 356), 0.8f, 1.0e-6f);
    }

    void testarMedir()
    {
        beginTest ("medindo, so os pulsos saem");
        Bancada b;
        b.som.trocarMusica (grooveEmbutido());
        b.som.tocar (true);

        MedidorDeLatencia medidor;
        medidor.preparar (taxaDoProjeto);
        b.som.medir (&medidor);
        b.bloquear();
        expectEquals (b.saida.getMagnitude (0, bloco), 0.0f); // antes do primeiro pulso, silencio
        b.som.medir (nullptr);
    }

    struct SemAvisos final : public Placa::Avisos
    {
        void placaSumiu (const juce::String&, const juce::String&) override {}
        void placaVoltou (const juce::String&) override {}
    };

    void testarMedicaoInteira()
    {
        beginTest ("a medicao abre a placa 5 vezes e acha a latencia dela");

        AparelhoFalso aparelho;
        aparelho.saida = aparelho.entrada = "Placa falsa";
        aparelho.atraso = 1000;
        auto tipo = std::make_unique<TipoFalso>();
        tipo->acrescentar (aparelho);
        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::compartilhado, std::move (tipo) });

        Hospedeiro hospedeiro;
        Gravador gravador;
        DetectorDeFalhas detector;
        Som som { hospedeiro, gravador, detector };
        SemAvisos avisos;
        Placa placa (std::move (tipos), avisos, { 100, Placa::entreConferencias });
        Medicao medicao (placa, som);

        Pedido pedido;
        pedido.nome = "Placa falsa";
        medicao.comecar (pedido);

        const auto comeco = juce::Time::getMillisecondCounter();

        while (medicao.andando() && juce::Time::getMillisecondCounter() - comeco < 90000)
        {
            const auto agora = juce::Time::getMillisecondCounter();
            placa.vigiar (agora);
            medicao.passo (agora);
            juce::Thread::sleep (50);
        }

        const auto& r = medicao.ultimo();
        expect (! medicao.andando());
        expect (r.erro.isEmpty(), r.erro);
        expectEquals ((int) r.medidas.size(), Medicao::aberturas);
        expectWithinAbsoluteError (r.amostras, 1000, 2);
        expect (r.variacao <= 2);
        placa.fechar();
    }

    void testarAjustes()
    {
        beginTest ("os ajustes salvos voltam iguais");
        const juce::TemporaryFile arquivo (".xml");

        Ajustes a;
        a.placa = juce::String::fromUTF8 ("Alto-falantes (Fast Track) é");
        a.caminho = "exclusivo";
        a.bloco = 128;
        a.entrada = 3;
        a.plugin = "Kontakt 8-abc-123";
        const char bytes[] = { 0, 1, 2, 3, -1 };
        a.estado.append (bytes, sizeof (bytes));
        expect (a.salvar (arquivo.getFile()).wasOk());

        const auto b = Ajustes::ler (arquivo.getFile());
        expectEquals (b.placa, a.placa);
        expectEquals (b.caminho, a.caminho);
        expectEquals (b.bloco, a.bloco);
        expectEquals (b.entrada, a.entrada);
        expectEquals (b.plugin, a.plugin);
        expect (b.estado == a.estado);

        beginTest ("sem arquivo, os valores padrao");
        const auto c = Ajustes::ler (juce::File ("/nao/existe.xml"));
        expectEquals (c.bloco, 256);
        expectEquals (c.entrada, 1);
        expect (c.plugin.isEmpty() && c.estado.isEmpty());
    }
};

TesteSonda testeSonda;
} // namespace
