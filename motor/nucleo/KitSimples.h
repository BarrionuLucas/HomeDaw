// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>

namespace homedaw
{

/** Bateria de som gerado, sem samples, no mapa General MIDI. Serve para testar a placa
    sem depender de plugin. Tudo e criado de antemao: processar() nao aloca.
*/
class KitSimples
{
public:
    static constexpr int numVozes = 16;

    /** Thread principal, com o audio parado. */
    void preparar (double taxa) noexcept;

    /** Thread de audio. Soma o kit nos canais de saida; as posicoes do MIDI sao as do buffer. */
    void processar (juce::AudioBuffer<float>& saida, const juce::MidiBuffer& midi) noexcept;

    /** Thread de audio. Corta tudo que esta soando. */
    void silenciar() noexcept;

private:
    struct Voz
    {
        bool ativa = false;
        bool cortando = false;
        int nota = 0;
        std::uint32_t ordem = 0;

        double fase = 0.0;
        double frequencia = 0.0;
        double frequenciaFinal = 0.0;
        double varredura = 0.0;
        float tom = 0.0f;
        float decaimentoTom = 0.0f;

        float ruido = 0.0f;
        float decaimentoRuido = 0.0f;
        float passaBaixas = 0.0f;
        float coeficiente = 0.0f;
    };

    void disparar (int nota, int forca) noexcept;
    float proximaAmostra() noexcept;
    float ruidoBranco() noexcept;

    std::array<Voz, numVozes> vozes {};
    double taxa = 48000.0;
    float decaimentoDoCorte = 0.0f;
    std::uint32_t semente = 0x2545f491;
    std::uint32_t contador = 0;
};

} // namespace homedaw
