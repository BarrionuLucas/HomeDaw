// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/KitSimples.h"

#include <cmath>

namespace homedaw
{
namespace
{
/** Como cada peca e feita: um seno que pode cair de tom, somado a um ruido sem os graves.
    Frequencias em Hz, tempos em segundos. */
struct Receita
{
    float tomDe, tomPara, tempoDaQueda, nivelTom, duracaoTom;
    float nivelRuido, duracaoRuido, passaAltas;
};

bool receitaDe (int nota, Receita& r) noexcept
{
    switch (nota)
    {
        case 35: case 36: r = { 110.0f, 48.0f, 0.03f, 0.95f, 0.12f,   0.0f, 0.001f, 0.0f };    return true; // bumbo
        case 37:          r = { 1700.0f, 1700.0f, 1.0f, 0.5f, 0.012f, 0.15f, 0.008f, 2000.0f }; return true; // aro
        case 38: case 40: r = { 190.0f, 190.0f, 1.0f, 0.45f, 0.06f,   0.55f, 0.09f, 1500.0f };  return true; // caixa
        case 39:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.7f, 0.05f, 1200.0f };   return true; // palmas
        case 41:          r = { 120.0f, 80.0f, 0.04f, 0.8f, 0.17f,    0.0f, 0.001f, 0.0f };    return true; // tons
        case 43:          r = { 145.0f, 98.0f, 0.04f, 0.8f, 0.16f,    0.0f, 0.001f, 0.0f };    return true;
        case 45:          r = { 170.0f, 115.0f, 0.04f, 0.8f, 0.15f,   0.0f, 0.001f, 0.0f };    return true;
        case 47:          r = { 200.0f, 135.0f, 0.04f, 0.8f, 0.14f,   0.0f, 0.001f, 0.0f };    return true;
        case 48:          r = { 230.0f, 155.0f, 0.04f, 0.75f, 0.13f,  0.0f, 0.001f, 0.0f };    return true;
        case 50:          r = { 265.0f, 180.0f, 0.04f, 0.75f, 0.12f,  0.0f, 0.001f, 0.0f };    return true;
        case 42: case 44: r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.4f, 0.02f, 7000.0f };   return true; // chimbal fechado
        case 46:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.4f, 0.18f, 7000.0f };   return true; // chimbal aberto
        case 49: case 57: r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.5f, 0.45f, 3000.0f };   return true; // crash
        case 52:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.45f, 0.35f, 2000.0f };  return true; // china
        case 55:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.4f, 0.2f, 4000.0f };    return true; // splash
        case 51: case 59: r = { 3100.0f, 3100.0f, 1.0f, 0.12f, 0.4f,  0.18f, 0.35f, 5000.0f };  return true; // ride
        case 53:          r = { 950.0f, 950.0f, 1.0f, 0.35f, 0.3f,    0.1f, 0.1f, 5000.0f };    return true; // cupula
        case 54:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.35f, 0.06f, 6000.0f };  return true; // pandeirola
        case 56:          r = { 560.0f, 560.0f, 1.0f, 0.45f, 0.08f,   0.0f, 0.001f, 0.0f };     return true; // cowbell
        case 58:          r = { 200.0f, 200.0f, 1.0f, 0.0f, 0.001f,   0.35f, 0.12f, 2500.0f };  return true; // vibraslap
        default:          return false;
    }
}

bool fechaChimbal (int nota) noexcept { return nota == 42 || nota == 44; }

/** Passa limpo ate 0,8 e arredonda o que vier acima: nunca passa de 1. */
float limitar (float x) noexcept
{
    constexpr float joelho = 0.8f;
    const auto modulo = std::abs (x);

    if (modulo <= joelho)
        return x;

    const auto dobrado = joelho + (1.0f - joelho) * std::tanh ((modulo - joelho) / (1.0f - joelho));
    return std::copysign (dobrado, x);
}
} // namespace

void KitSimples::preparar (double novaTaxa) noexcept
{
    taxa = novaTaxa > 0.0 ? novaTaxa : 48000.0;
    decaimentoDoCorte = (float) std::exp (-1.0 / (0.004 * taxa));
    semente = 0x2545f491;
    silenciar();
}

void KitSimples::silenciar() noexcept
{
    for (auto& voz : vozes)
        voz.ativa = false;
}

void KitSimples::processar (juce::AudioBuffer<float>& saida, const juce::MidiBuffer& midi) noexcept
{
    const auto amostras = saida.getNumSamples();
    const auto canais = saida.getNumChannels();
    auto evento = midi.begin();
    const auto fimDoMidi = midi.end();

    for (int i = 0; i < amostras; ++i)
    {
        // Dispara o que cai nesta amostra. Bateria ignora note-off: o som morre sozinho.
        for (; evento != fimDoMidi && (*evento).samplePosition <= i; ++evento)
        {
            const auto dados = *evento;

            if (dados.numBytes >= 3 && (dados.data[0] & 0xf0) == 0x90 && dados.data[2] > 0)
                disparar (dados.data[1], dados.data[2]);
        }

        const auto valor = limitar (proximaAmostra());

        for (int canal = 0; canal < canais; ++canal)
            saida.getWritePointer (canal)[i] += valor;
    }
}

void KitSimples::disparar (int nota, int forca) noexcept
{
    Receita r {};

    if (! receitaDe (nota, r))
        return;

    if (fechaChimbal (nota))
        for (auto& voz : vozes)
            if (voz.ativa && voz.nota == 46)
                voz.cortando = true;

    // Uma voz livre; se nao houver, a mais antiga.
    auto* escolhida = &vozes.front();

    for (auto& voz : vozes)
    {
        if (! voz.ativa)
        {
            escolhida = &voz;
            break;
        }

        if (voz.ordem < escolhida->ordem)
            escolhida = &voz;
    }

    const auto volume = (float) juce::jlimit (0, 127, forca) / 127.0f;
    const auto decaimento = [this] (float segundos) { return (float) std::exp (-1.0 / (segundos * taxa)); };

    auto& voz = *escolhida;
    voz = {};
    voz.ativa = true;
    voz.nota = nota;
    voz.ordem = ++contador;
    voz.frequencia = r.tomDe;
    voz.frequenciaFinal = r.tomPara;
    voz.varredura = std::exp (-1.0 / (r.tempoDaQueda * taxa));
    voz.tom = r.nivelTom * volume;
    voz.decaimentoTom = decaimento (r.duracaoTom);
    voz.ruido = r.nivelRuido * volume;
    voz.decaimentoRuido = decaimento (r.duracaoRuido);
    voz.coeficiente = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * r.passaAltas / taxa));
}

float KitSimples::ruidoBranco() noexcept
{
    semente ^= semente << 13;
    semente ^= semente >> 17;
    semente ^= semente << 5;
    return (float) (std::int32_t) semente / 2147483648.0f;
}

float KitSimples::proximaAmostra() noexcept
{
    constexpr float silencio = 1.0e-4f;
    float soma = 0.0f;

    for (auto& voz : vozes)
    {
        if (! voz.ativa)
            continue;

        if (voz.tom > 0.0f)
        {
            soma += voz.tom * (float) std::sin (voz.fase);
            voz.fase += juce::MathConstants<double>::twoPi * voz.frequencia / taxa;

            if (voz.fase > juce::MathConstants<double>::twoPi)
                voz.fase -= juce::MathConstants<double>::twoPi;

            voz.frequencia = voz.frequenciaFinal + (voz.frequencia - voz.frequenciaFinal) * voz.varredura;
            voz.tom *= voz.decaimentoTom;
        }

        if (voz.ruido > 0.0f)
        {
            const auto branco = ruidoBranco();
            voz.passaBaixas += voz.coeficiente * (branco - voz.passaBaixas);
            soma += voz.ruido * (branco - voz.passaBaixas);
            voz.ruido *= voz.decaimentoRuido;
        }

        if (voz.cortando)
        {
            voz.tom *= decaimentoDoCorte;
            voz.ruido *= decaimentoDoCorte;
        }

        if (voz.tom < silencio && voz.ruido < silencio)
            voz.ativa = false;
    }

    return soma;
}

} // namespace homedaw
