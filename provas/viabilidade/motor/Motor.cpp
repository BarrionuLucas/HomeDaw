/*
    Prova de viabilidade do motor do HomeDaw.

    Responde a tres perguntas antes de construir a DAW:
      1. A JVM carrega o JUCE por JNI, com um laco de mensagens que nao depende do AWT?
      2. Um instrumento VST3 com 16 saidas estereo toca cada nota na amostra exata?
      3. O mixer toca 32 pistas estereo lidas do disco dentro do prazo de cada bloco?
*/

#include <jni.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <juce_events/juce_events.h>

using Relogio = std::chrono::steady_clock;

namespace
{
constexpr int taxa = 48000;
constexpr int tamanhoBloco = 256;

//==============================================================================
/** Laco de mensagens proprio do motor.

    Plugins exigem que a criacao e a janela acontecam sempre na mesma thread, com
    um laco de mensagens rodando. Essa thread e do motor, e nao do Compose, para
    que um plugin lento nao trave a interface.
*/
class LacoDeMensagens
{
public:
    static LacoDeMensagens& obter()
    {
        static auto* laco = new LacoDeMensagens(); // vive ate o processo acabar
        return *laco;
    }

    template <typename Tarefa>
    void executar (Tarefa&& tarefa)
    {
        juce::WaitableEvent terminou;

        juce::MessageManager::callAsync ([&]
        {
            tarefa();
            terminou.signal();
        });

        terminou.wait();
    }

private:
    LacoDeMensagens()
    {
        juce::WaitableEvent pronto;

        std::thread ([&pronto]
        {
            juce::ScopedJuceInitialiser_GUI inicializador;
            auto* mensagens = juce::MessageManager::getInstance();
            pronto.signal();
            mensagens->runDispatchLoop();
        }).detach();

        pronto.wait();
    }
};

//==============================================================================
juce::String paraTexto (JNIEnv* env, jstring origem)
{
    const auto* bytes = env->GetStringUTFChars (origem, nullptr);
    const auto texto = juce::String::fromUTF8 (bytes);
    env->ReleaseStringUTFChars (origem, bytes);
    return texto;
}

jstring paraJava (JNIEnv* env, const juce::String& texto)
{
    return env->NewStringUTF (texto.toRawUTF8());
}

//==============================================================================
/** Toca 16 notas, uma por passo de semicolcheia a 120 BPM, e devolve a amostra em
    que cada uma apareceu na saida correspondente (-1 se nao apareceu).
*/
std::array<int, 16> tocarNotas (juce::AudioPluginInstance& plugin, int amostrasPorPasso)
{
    std::array<int, 16> encontrada;
    encontrada.fill (-1);

    const auto canais = plugin.getTotalNumOutputChannels();
    const auto blocos = (amostrasPorPasso * 16) / tamanhoBloco + 2;

    juce::AudioBuffer<float> audio (juce::jmax (canais, 32), tamanhoBloco);
    juce::MidiBuffer midi;

    for (int b = 0; b < blocos; ++b)
    {
        const auto inicio = b * tamanhoBloco;
        midi.clear();
        audio.clear();

        // A nota leva o deslocamento dentro do bloco. Sem isso, ela so poderia
        // comecar no inicio do bloco, e a bateria sairia do tempo.
        for (int nota = 0; nota < 16; ++nota)
        {
            const auto posicao = amostrasPorPasso * nota;

            if (posicao >= inicio && posicao < inicio + tamanhoBloco)
                midi.addEvent (juce::MidiMessage::noteOn (1, 36 + nota, 0.8f), posicao - inicio);
        }

        plugin.processBlock (audio, midi);

        for (int nota = 0; nota < 16 && 2 * nota < canais; ++nota)
            for (int i = 0; i < tamanhoBloco; ++i)
                if (audio.getSample (2 * nota, i) > 0.5f)
                    encontrada[(size_t) nota] = inicio + i;
    }

    return encontrada;
}

//==============================================================================
constexpr int numPistas = 32;

/** Volume com pan de potencia constante; cada pista fica em um ponto do estereo. */
float ganhoDaPista (int pista, int canal)
{
    const auto angulo = (float) pista / (float) (numPistas - 1) * juce::MathConstants<float>::halfPi;
    return 0.7f * (canal == 0 ? std::cos (angulo) : std::sin (angulo));
}

juce::File arquivoDaPista (const juce::File& pasta, int pista)
{
    return pasta.getChildFile ("pista" + juce::String (pista + 1) + ".wav");
}

/** Cria as pistas de teste: ruido estereo em 24 bits, diferente em cada arquivo. */
bool criarPistas (const juce::File& pasta, int totalAmostras)
{
    pasta.createDirectory();
    juce::WavAudioFormat wav;

    for (int p = 0; p < numPistas; ++p)
    {
        const auto arquivo = arquivoDaPista (pasta, p);
        arquivo.deleteFile();

        juce::Random acaso (p + 1);
        juce::AudioBuffer<float> ruido (2, totalAmostras);

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < totalAmostras; ++i)
                ruido.setSample (c, i, (acaso.nextFloat() * 2.0f - 1.0f) / 40.0f);

        std::unique_ptr<juce::OutputStream> saida = std::make_unique<juce::FileOutputStream> (arquivo);
        auto gravador = wav.createWriterFor (saida, juce::AudioFormatWriterOptions{}
                                                        .withSampleRate (taxa)
                                                        .withNumChannels (2)
                                                        .withBitsPerSample (24));

        if (gravador == nullptr || ! gravador->writeFromAudioSampleBuffer (ruido, 0, totalAmostras))
            return false;
    }

    return true;
}

std::unique_ptr<juce::AudioFormatReader> abrirPista (const juce::File& pasta, int pista)
{
    juce::WavAudioFormat wav;
    return std::unique_ptr<juce::AudioFormatReader> (
        wav.createReaderFor (arquivoDaPista (pasta, pista).createInputStream().release(), true));
}

/** Mixagem feita sem pressa, para comparar com a que foi feita em tempo real. */
juce::AudioBuffer<float> mixarReferencia (const juce::File& pasta, int totalAmostras)
{
    juce::AudioBuffer<float> master (2, totalAmostras), pista (2, totalAmostras);
    master.clear();

    for (int p = 0; p < numPistas; ++p)
    {
        abrirPista (pasta, p)->read (&pista, 0, totalAmostras, 0, true, true);

        for (int c = 0; c < 2; ++c)
            master.addFrom (c, 0, pista, c, 0, totalAmostras, ganhoDaPista (p, c));
    }

    return master;
}

int contarBlocosDiferentes (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    int diferentes = 0;

    for (int inicio = 0; inicio + tamanhoBloco <= a.getNumSamples(); inicio += tamanhoBloco)
    {
        bool igual = true;

        for (int c = 0; c < 2 && igual; ++c)
            for (int i = inicio; i < inicio + tamanhoBloco && igual; ++i)
                igual = std::abs (a.getSample (c, i) - b.getSample (c, i)) < 1.0e-5f;

        if (! igual)
            ++diferentes;
    }

    return diferentes;
}
} // namespace

//==============================================================================
extern "C" JNIEXPORT jstring JNICALL Java_Prova_hospedarPlugin (JNIEnv* env, jclass, jstring caminho)
{
    const auto arquivo = paraTexto (env, caminho);
    auto& laco = LacoDeMensagens::obter();

    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::String erro;

    laco.executar ([&]
    {
        juce::VST3PluginFormatHeadless vst3;
        juce::OwnedArray<juce::PluginDescription> encontrados;
        vst3.findAllTypesForFile (encontrados, arquivo);

        if (encontrados.isEmpty())
        {
            erro = "nenhum plugin em " + arquivo;
            return;
        }

        plugin = vst3.createInstanceFromDescription (*encontrados[0], taxa, tamanhoBloco, erro);

        if (plugin != nullptr)
        {
            plugin->enableAllBuses(); // liga as saidas separadas, alem da principal
            plugin->prepareToPlay (taxa, tamanhoBloco);
        }
    });

    if (plugin == nullptr)
        return paraJava (env, "ERRO: " + erro);

    constexpr int amostrasPorPasso = taxa / 8; // semicolcheia a 120 BPM
    std::array<int, 16> encontrada {};

    // O audio roda em uma thread nativa que a JVM nao conhece e, por isso, nao pausa.
    std::thread ([&] { encontrada = tocarNotas (*plugin, amostrasPorPasso); }).join();

    int exatas = 0, piorErro = 0;

    for (int nota = 0; nota < 16; ++nota)
    {
        const auto esperada = amostrasPorPasso * nota;
        exatas += encontrada[(size_t) nota] == esperada ? 1 : 0;
        piorErro = juce::jmax (piorErro, esperada % tamanhoBloco);
    }

    juce::String resultado;
    resultado << plugin->getTotalNumOutputChannels() / 2 << " saidas estereo; "
              << exatas << " de 16 notas na amostra exata e na saida certa; "
              << "sem o deslocamento dentro do bloco, o erro chegaria a "
              << juce::String (1000.0 * piorErro / taxa, 2) << " ms";

    laco.executar ([&]
    {
        plugin->releaseResources();
        plugin.reset();
    });

    return paraJava (env, resultado);
}

//==============================================================================
extern "C" JNIEXPORT jstring JNICALL Java_Prova_tocarPistas (JNIEnv* env, jclass, jstring caminho, jint segundos)
{
    const juce::File pasta (paraTexto (env, caminho));
    const auto blocos = (int) segundos * taxa / tamanhoBloco;
    const auto totalAmostras = blocos * tamanhoBloco;

    if (! criarPistas (pasta, totalAmostras))
        return paraJava (env, "ERRO: nao consegui gravar em " + pasta.getFullPathName());

    // Uma thread de disco le adiantado; a de audio so copia o que ja esta na memoria.
    juce::TimeSliceThread disco ("Leitura adiantada");
    disco.startThread();
    std::vector<std::unique_ptr<juce::BufferingAudioReader>> pistas;

    for (int p = 0; p < numPistas; ++p)
        pistas.push_back (std::make_unique<juce::BufferingAudioReader> (abrirPista (pasta, p).release(), disco, taxa * 2));

    juce::Thread::sleep (1500);

    juce::AudioBuffer<float> master (2, totalAmostras);
    master.clear();
    std::vector<double> microssegundos ((size_t) blocos);
    int atrasados = 0;

    std::thread ([&]
    {
        juce::AudioBuffer<float> pista (2, tamanhoBloco);
        const std::chrono::nanoseconds duracaoDoBloco (1'000'000'000LL * tamanhoBloco / taxa);
        auto prazo = Relogio::now();

        for (int b = 0; b < blocos; ++b)
        {
            const auto comeco = Relogio::now();
            const auto posicao = b * tamanhoBloco;

            for (int p = 0; p < numPistas; ++p)
            {
                pistas[(size_t) p]->read (&pista, 0, tamanhoBloco, posicao, true, true);

                for (int c = 0; c < 2; ++c)
                    master.addFrom (c, posicao, pista, c, 0, tamanhoBloco, ganhoDaPista (p, c));
            }

            const auto fim = Relogio::now();
            microssegundos[(size_t) b] = std::chrono::duration<double, std::micro> (fim - comeco).count();

            prazo += duracaoDoBloco;
            atrasados += fim > prazo ? 1 : 0;
            std::this_thread::sleep_until (prazo);
        }
    }).join();

    const auto errados = contarBlocosDiferentes (master, mixarReferencia (pasta, totalAmostras));

    double soma = 0.0;
    for (const auto us : microssegundos)
        soma += us;

    std::sort (microssegundos.begin(), microssegundos.end());
    const auto media = soma / blocos;
    const auto prazoUs = 1.0e6 * tamanhoBloco / taxa;

    juce::String resultado;
    resultado << blocos << " blocos; media " << juce::roundToInt (media) << " us ("
              << juce::String (100.0 * media / prazoUs, 1) << "% do prazo de " << juce::roundToInt (prazoUs) << " us); "
              << "99% abaixo de " << juce::roundToInt (microssegundos[(size_t) (blocos * 0.99)]) << " us; "
              << "maximo " << juce::roundToInt (microssegundos.back()) << " us; "
              << atrasados << " atrasados; " << errados << " com audio errado";

    return paraJava (env, resultado);
}
