// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Gravador.h"
#include "testes/Filhos.h"

#include <cmath>
#include <thread>

namespace homedaw::testes
{
namespace
{
float seno (std::int64_t i)
{
    return (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * (double) i / 48000.0));
}

std::unique_ptr<juce::AudioFormatReader> abrir (const juce::File& arquivo)
{
    juce::WavAudioFormat wav;
    return std::unique_ptr<juce::AudioFormatReader> (
        wav.createReaderFor (new juce::FileInputStream (arquivo), true));
}

/** Entrega um bloco e, de tempos em tempos, da um tempo ao disco. */
void entregar (Gravador& gravador, const float* const* dados, int amostras, int& enviados)
{
    gravador.escrever (dados, amostras);

    // Sem placa, os blocos chegam muito mais rapido que em tempo real.
    if (++enviados % 50 == 0)
        juce::Thread::sleep (5);
}
} // namespace

int gravarAteMorrer (const juce::File& arquivo)
{
    Gravador gravador;

    if (gravador.comecar (arquivo, 1).failed())
        return 1;

    float bloco[480];
    const float* dados[] = { bloco };
    std::int64_t i = 0;

    for (;;)
    {
        for (auto& amostra : bloco)
            amostra = seno (i++);

        gravador.escrever (dados, 480);
        juce::Thread::sleep (10);
    }
}

namespace
{
struct TesteGravador final : public juce::UnitTest
{
    TesteGravador() : juce::UnitTest ("Gravador", "nucleo") {}

    juce::File pasta;

    void runTest() override
    {
        pasta = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getNonexistentChildFile ("homedaw-gravador", "");
        pasta.createDirectory(); // cada caso confere o que grava nela

        testarIdaEVolta();
        testarTetoEPico();
        testarNaoSobrescreve();
        testarMemoriaCheia();
        testarConsertoDoCabecalho();
        testarTerminarComOAudioRodando();
        testarProcessoMorto();

        pasta.deleteRecursively();
    }

    void testarIdaEVolta()
    {
        for (const int canais : { 1, 2 })
        {
            beginTest ("10 s de seno voltam iguais, " + juce::String (canais) + " canal(is)");

            const auto arquivo = pasta.getChildFile ("seno" + juce::String (canais) + ".wav");
            constexpr int total = 480000;
            constexpr int tamanho = 480;
            juce::AudioBuffer<float> original (canais, total);

            for (int c = 0; c < canais; ++c)
                for (int i = 0; i < total; ++i)
                    original.setSample (c, i, c == 0 ? seno (i) : -seno (i));

            Gravador gravador (total); // cabe tudo: o teste nao depende da pressa do disco
            expect (gravador.comecar (arquivo, canais).wasOk());

            int enviados = 0;

            for (int p = 0; p < total; p += tamanho)
            {
                const float* dados[] = { original.getReadPointer (0, p),
                                         original.getReadPointer (canais - 1, p) };
                entregar (gravador, dados, tamanho, enviados);
            }

            const auto r = gravador.terminar();
            expectEquals (r.amostras, (std::int64_t) total);
            expectEquals (r.falhas, 0);
            expect (! r.incompleto);
            expectWithinAbsoluteError (r.pico, 0.5f, 0.001f);
            expect (! r.tetoEm.has_value());

            auto leitor = abrir (arquivo);
            expect (leitor != nullptr);

            if (leitor == nullptr)
                continue;

            expectEquals ((int) leitor->bitsPerSample, 24);
            expectEquals (leitor->sampleRate, 48000.0);
            expectEquals ((int) leitor->numChannels, canais);
            expectEquals (leitor->lengthInSamples, (juce::int64) total);

            juce::AudioBuffer<float> lido (canais, total);
            expect (leitor->read (&lido, 0, total, 0, true, true));
            float maior = 0.0f;

            for (int c = 0; c < canais; ++c)
                for (int i = 0; i < total; ++i)
                    maior = std::max (maior, std::abs (lido.getSample (c, i) - original.getSample (c, i)));

            expect (maior < 1.0f / 8388608.0f, "diferenca " + juce::String (maior, 10));
        }
    }

    void testarTetoEPico()
    {
        beginTest ("marca a primeira vez que bate no teto");

        std::vector<float> som (2000, 0.1f);
        som[100] = som[101] = 1.0f;                      // so duas: nao conta
        som[700] = som[701] = som[702] = -1.0f;          // conta
        som[1500] = som[1501] = som[1502] = 1.0f;

        Gravador gravador;
        expect (gravador.comecar (pasta.getChildFile ("teto.wav"), 1).wasOk());

        for (int p = 0; p < 2000; p += 500) // a corrida de 3 nao pode depender do bloco
        {
            const float* dados[] = { som.data() + p };
            gravador.escrever (dados, 500);
        }

        const auto r = gravador.terminar();
        expectEquals (r.pico, 1.0f);
        expect (r.tetoEm.has_value() && *r.tetoEm == 700);
    }

    void testarNaoSobrescreve()
    {
        beginTest ("nao sobrescreve um arquivo que existe");

        const auto arquivo = pasta.getChildFile ("existe.wav");
        expect (arquivo.replaceWithText ("nao apague"));

        Gravador gravador;
        const auto r = gravador.comecar (arquivo, 1);
        expect (r.failed());
        expectEquals (r.getErrorMessage(), juce::String ("arquivo_existe"));
        expectEquals (arquivo.loadFileAsString(), juce::String ("nao apague"));

        // escrever e terminar sem gravacao nao fazem nada
        const float zero = 0.0f;
        const float* dados[] = { &zero };
        gravador.escrever (dados, 1);
        expectEquals (gravador.terminar().amostras, (std::int64_t) 0);
    }

    void testarMemoriaCheia()
    {
        beginTest ("o que nao coube vira silencio e o resto fica no lugar");

        const std::vector<float> normal (480, 0.25f), grande (8192, 1.0f); // grande nunca cabe em 4096
        const float* dNormal[] = { normal.data() };
        const float* dGrande[] = { grande.data() };
        const auto arquivo = pasta.getChildFile ("cheia.wav");
        {
            Gravador gravador (4096);
            expect (gravador.comecar (arquivo, 1).wasOk());
            gravador.escrever (dNormal, 480);
            gravador.escrever (dGrande, 8192);

            for (int i = 0; i < 40; ++i)
            {
                juce::Thread::sleep (10);
                gravador.escrever (dNormal, 480);
            }

            const auto r = gravador.terminar();
            expect (r.falhas >= 1);
            expect (! r.incompleto);
            expectEquals (r.amostras, (std::int64_t) (480 + 8192 + 40 * 480));

            auto leitor = abrir (arquivo);
            juce::AudioBuffer<float> lido (1, (int) r.amostras);
            expect (leitor != nullptr && leitor->read (&lido, 0, (int) r.amostras, 0, true, false));
            expectEquals (lido.getMagnitude (0, 480, 8192), 0.0f);
            expectWithinAbsoluteError (lido.getSample (0, (int) r.amostras - 1), 0.25f, 0.001f);
        }

        beginTest ("o que se perde no fim marca incompleto, e o teto que estava la nao conta");
        {
            Gravador gravador (4096);
            expect (gravador.comecar (pasta.getChildFile ("cauda.wav"), 1).wasOk());
            gravador.escrever (dNormal, 480);
            gravador.escrever (dGrande, 8192);

            const auto r = gravador.terminar();
            expectEquals (r.amostras, (std::int64_t) 480);
            expect (r.incompleto);
            expectEquals (r.falhas, 1);
            expectEquals (r.pico, 1.0f);
            expect (! r.tetoEm.has_value());
        }
    }

    void testarConsertoDoCabecalho()
    {
        beginTest ("cabecalho que promete mais do que o arquivo tem e corrigido");

        const auto arquivo = pasta.getChildFile ("cortado.wav");
        const std::vector<float> som (1000, 0.25f);
        const float* dados[] = { som.data(), som.data() };

        Gravador gravador;
        expect (gravador.comecar (arquivo, 2).wasOk());
        gravador.escrever (dados, 1000);
        expectEquals (gravador.terminar().amostras, (std::int64_t) 1000);
        expect (! consertarWav (arquivo)); // inteiro: nao mexe

        juce::MemoryBlock inteiro;
        expect (arquivo.loadFileAsData (inteiro));
        expect (arquivo.replaceWithData (inteiro.getData(), inteiro.getSize() - 604)); // 100,7 quadros

        expect (consertarWav (arquivo));
        auto leitor = abrir (arquivo);
        expect (leitor != nullptr && leitor->lengthInSamples == 899);
    }

    void testarTerminarComOAudioRodando()
    {
        beginTest ("terminar enquanto outra thread escreve");

        for (int volta = 0; volta < 20; ++volta)
        {
            const auto arquivo = pasta.getChildFile ("corrida" + juce::String (volta) + ".wav");
            Gravador gravador;
            expect (gravador.comecar (arquivo, 2).wasOk());

            std::atomic<bool> parar { false };
            std::thread audio ([&]
            {
                float bloco[64] = {};
                const float* dados[] = { bloco, bloco };

                while (! parar.load())
                {
                    gravador.escrever (dados, 64);
                    std::this_thread::sleep_for (std::chrono::microseconds (100));
                }
            });

            juce::Thread::sleep (5);
            const auto r = gravador.terminar();
            parar.store (true);
            audio.join();

            expect (! r.incompleto);
            expect (abrir (arquivo) != nullptr);
        }
    }

    void testarProcessoMorto()
    {
        beginTest ("o WAV continua legivel se o processo morrer no meio");

        const auto arquivo = pasta.getChildFile ("morto.wav");
        const auto programa = juce::File::getSpecialLocation (juce::File::currentExecutableFile);

        juce::ChildProcess filho;
        expect (filho.start (juce::StringArray { programa.getFullPathName(), "--gravar-ate-morrer",
                                                 arquivo.getFullPathName() }));

        for (int i = 0; i < 1000 && ! arquivo.existsAsFile(); ++i)
            juce::Thread::sleep (10);

        juce::Thread::sleep (3000);
        expect (filho.isRunning(), "o filho morreu sozinho");
        expect (filho.kill());
        filho.waitForProcessToFinish (5000);

        auto leitor = abrir (arquivo);
        expect (leitor != nullptr);

        if (leitor != nullptr)
            expect (leitor->lengthInSamples >= 2 * 48000,
                    "so " + juce::String (leitor->lengthInSamples) + " amostras");
    }
};

TesteGravador testeGravador;
} // namespace
} // namespace homedaw::testes
