// SPDX-License-Identifier: AGPL-3.0-only
// Uma placa de mentira: chama o som em uma thread propria e devolve a saida na entrada.
// Fica em placa/ porque o motor tambem a usa nos testes sem som.
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <vector>

namespace homedaw
{

struct AparelhoFalso
{
    juce::String saida;
    juce::String entrada;
    juce::Array<double> taxas { 44100.0, 48000.0 };
    juce::Array<double> taxasSemListar; // o open() aceita sem listar, como o WASAPI pode fazer
    juce::Array<int> blocos { 64, 128, 256, 512 };
    juce::String erroAoAbrir;
    juce::String naoInicia;           // como um driver ASIO sem o aparelho: vazio, e o open() diz por que
    juce::Array<int> blocosRecusados; // o open() falha com estes
    int atraso = 1000; // amostras entre sair e voltar; nunca menos que um bloco
    bool ficaNaLista = false; // como um driver ASIO, que continua na lista sem o cabo
};

/** O estado que o tipo e a placa aberta dividem, para o teste fazer o aparelho sumir. */
struct EstadoFalso
{
    AparelhoFalso aparelho;
    std::atomic<bool> presente { true };
    std::atomic<bool> comErro { false };
    std::atomic<bool> naLista { true };
    std::atomic<int> intervalo { -1 }; // ms entre chamadas; -1: o ritmo certo; 0: sem esperar
    std::atomic<double> reiniciarEm { 0.0 }; // taxa com que o driver deve voltar; 0: nada a fazer
};

class TipoFalso final : public juce::AudioIODeviceType
{
public:
    /** separados: entrada e saida tem nomes proprios, como no WASAPI. */
    explicit TipoFalso (const juce::String& nome = "Falsa", bool separados = false);

    void acrescentar (AparelhoFalso aparelho);

    /** Como tirar o cabo: a placa aberta para de responder, avisando do erro ou nao. */
    void sumir (const juce::String& nome, bool comErro);
    void voltar (const juce::String& nome);

    /** Sai da lista, mas a placa aberta continua chamando, como o WASAPI sem o cabo. */
    void esconder (const juce::String& nome);

    /** Ver EstadoFalso::intervalo. */
    void mudarRitmo (const juce::String& nome, int intervalo);

    /** Como um driver que para e volta sozinho, talvez com outra taxa. */
    void reiniciar (const juce::String& nome, double taxa);

    void scanForDevices() override;
    juce::StringArray getDeviceNames (bool entradas) const override;
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* device, bool entradas) const override;
    bool hasSeparateInputsAndOutputs() const override { return separados; }
    juce::AudioIODevice* createDevice (const juce::String& saida, const juce::String& entrada) override;

private:
    std::shared_ptr<EstadoFalso> achar (const juce::String& nome) const;

    bool separados;
    std::vector<std::shared_ptr<EstadoFalso>> aparelhos;
    juce::StringArray nomesDeSaida, nomesDeEntrada;
};

class PlacaFalsa final : public juce::AudioIODevice, private juce::Thread
{
public:
    PlacaFalsa (const juce::String& nome, const juce::String& tipo, std::shared_ptr<EstadoFalso> estado);
    ~PlacaFalsa() override;

    juce::StringArray getOutputChannelNames() override { return { "Saida 1", "Saida 2" }; }
    juce::StringArray getInputChannelNames() override { return { "Entrada 1", "Entrada 2" }; }
    juce::Array<double> getAvailableSampleRates() override
    {
        return estado->aparelho.naoInicia.isEmpty() ? estado->aparelho.taxas : juce::Array<double>();
    }
    juce::Array<int> getAvailableBufferSizes() override { return estado->aparelho.blocos; }
    int getDefaultBufferSize() override { return estado->aparelho.blocos.getFirst(); }

    juce::String open (const juce::BigInteger& entradas, const juce::BigInteger& saidas,
                       double taxa, int bloco) override;
    void close() override;
    bool isOpen() override { return aberta; }
    void start (juce::AudioIODeviceCallback* callback) override;
    void stop() override;
    bool isPlaying() override { return isThreadRunning(); }
    juce::String getLastError() override { return {}; }

    int getCurrentBufferSizeSamples() override { return bloco; }
    double getCurrentSampleRate() override { return taxa; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return canaisDeSaida; }
    juce::BigInteger getActiveInputChannels() const override { return canaisDeEntrada; }
    int getOutputLatencyInSamples() override { return atraso - atraso / 2; }
    int getInputLatencyInSamples() override { return atraso / 2; }

private:
    void run() override;

    std::shared_ptr<EstadoFalso> estado;
    juce::AudioIODeviceCallback* callback = nullptr;
    juce::BigInteger canaisDeEntrada, canaisDeSaida;
    std::atomic<double> taxa { 0.0 };
    int bloco = 0;
    int atraso = 0;
    bool aberta = false;
};

} // namespace homedaw
