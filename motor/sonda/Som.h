// SPDX-License-Identifier: AGPL-3.0-only
// O som da sonda: toca a bateria, grava a entrada, toca a gravacao junto e mede os picos.
// Nada da entrada vai para a saida: quem quer se ouvir usa o monitor direto da placa.
#pragma once

#include "nucleo/DetectorDeFalhas.h"
#include "nucleo/Gravador.h"
#include "nucleo/KitSimples.h"
#include "nucleo/LeitorDeMidi.h"
#include "nucleo/MedidorDeLatencia.h"
#include "nucleo/Sequenciador.h"
#include "nucleo/TrocaSemTrava.h"
#include "plugins/Hospedeiro.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace homedaw
{

/** O maior valor desde a ultima leitura. O som escreve, a tela le. */
class Pico
{
public:
    void ver (const float* dados, int amostras) noexcept;
    float ler() noexcept { return valor.exchange (0.0f); }

private:
    std::atomic<float> valor { 0.0f };
};

/** O que a sonda toca. Um so objeto, ligado a placa; a tela fala com ele pela thread
    principal, e tudo passa para a de audio por atomicos ou TrocaSemTrava. */
class Som final : public juce::AudioIODeviceCallback
{
public:
    static constexpr int medidoresDoPlugin = 8;  // saidas estereo mostradas
    static constexpr int canaisDoPlugin = 32;    // 16 pares
    static constexpr double bpm = 96.0;

    enum class Entrada { primeira, segunda, ambas };

    Som (Hospedeiro& hospedeiro, Gravador& gravador, DetectorDeFalhas& detector);

    // Thread principal.
    void trocarMusica (const Musica& musica);
    /** Tocar comeca sempre do inicio. */
    void tocar (bool sim);
    void usarPlugin (bool sim) { plugin = sim; }
    void escolherEntrada (Entrada qual) { entrada = qual; }
    Entrada entradaEscolhida() const { return entrada.load(); }

    /** Toca do comeco e grava: a amostra 0 do arquivo e a posicao 0 da musica. O gravador
        ja deve estar com o arquivo aberto, com 2 canais se a entrada for ambas. */
    void gravar();
    void pararDeGravar() { gravando = false; }

    /** A gravacao que toca junto, adiantada em recuo() amostras. */
    void trocarGravacao (std::unique_ptr<juce::AudioBuffer<float>> audio);
    void ouvirJunto (bool sim) { juntos = sim; }
    void definirRecuo (int amostras) { atrasoDaPlaca = amostras; }

    /** Nao nulo: so os pulsos saem, e a entrada escolhida vai para o medidor. So prepare o
        medidor com a placa fechada. */
    void medir (MedidorDeLatencia* novo) { medidor = novo; }

    /** Libera o que a thread de audio ja devolveu. Chame de vez em quando. */
    void recolher();

    std::int64_t posicao() const noexcept { return posicaoVista.load(); }
    bool tocando() const noexcept { return querTocar.load() || gravando.load(); }
    int paresDoPlugin() const noexcept { return pares.load(); }

    std::array<Pico, 2> picoDaEntrada;
    Pico picoDaSaida;
    std::array<Pico, medidoresDoPlugin> picoDoPlugin;

    // Thread de audio (e a placa, ao ligar e desligar).
    void audioDeviceIOCallbackWithContext (const float* const* entradas, int numEntradas,
                                           float* const* saidas, int numSaidas, int amostras,
                                           const juce::AudioIODeviceCallbackContext& contexto) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override {}

private:
    void pedaco (const float* const* entradas, int numEntradas, float* const* saidas, int numSaidas,
                 int inicio, int amostras) noexcept;

    Hospedeiro& hospedeiro;
    Gravador& gravador;
    DetectorDeFalhas& detector;
    Sequenciador sequenciador;
    KitSimples kit;
    TrocaSemTrava<juce::AudioBuffer<float>> gravacao;

    std::atomic<bool> querTocar { false };
    std::atomic<std::uint32_t> voltas { 0 };
    std::atomic<bool> plugin { false };
    std::atomic<bool> gravando { false };
    std::atomic<bool> juntos { false };
    std::atomic<int> atrasoDaPlaca { 0 };
    std::atomic<Entrada> entrada { Entrada::primeira };
    std::atomic<MedidorDeLatencia*> medidor { nullptr };
    std::atomic<std::int64_t> posicaoVista { 0 };
    std::atomic<int> pares { 0 };

    // So a thread de audio, preparados antes de o som comecar.
    juce::AudioIODevice* aparelho = nullptr;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> mistura, saidaDoPlugin;
    std::vector<float> silencio;
    std::uint32_t voltasVistas = 0;
    std::int64_t agora = 0;
    bool tocavaAntes = false;
    bool gravavaAntes = false;
    int blocoMaximo = 0;
};

} // namespace homedaw
