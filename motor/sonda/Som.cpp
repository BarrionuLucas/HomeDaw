// SPDX-License-Identifier: AGPL-3.0-only

#include "sonda/Som.h"

#include <cmath>

namespace homedaw
{
namespace
{
/** Folga para uma placa que entregue mais que o bloco que disse. */
constexpr int blocoMinimoReservado = 4096;

double segundos() noexcept
{
    return juce::Time::getMillisecondCounterHiRes() / 1000.0;
}
} // namespace

void Pico::ver (const float* dados, int amostras) noexcept
{
    auto maior = 0.0f;

    for (int i = 0; i < amostras; ++i)
        maior = juce::jmax (maior, std::abs (dados[i]));

    auto atual = valor.load (std::memory_order_relaxed);

    while (maior > atual && ! valor.compare_exchange_weak (atual, maior, std::memory_order_relaxed))
    {
    }
}

Som::Som (Hospedeiro& h, Gravador& g, DetectorDeFalhas& d)
    : hospedeiro (h), gravador (g), detector (d)
{
}

void Som::trocarMusica (const Musica& musica)
{
    sequenciador.trocarNotas (std::make_unique<std::vector<Nota>> (musica.notas), musica.duracao);
}

void Som::tocar (bool sim)
{
    if (sim)
        ++voltas;

    querTocar = sim;
}

void Som::gravar()
{
    querTocar = true;
    gravando = true; // por ultimo: a thread de audio volta ao comeco ao ver isto
}

void Som::trocarGravacao (std::unique_ptr<juce::AudioBuffer<float>> audio)
{
    gravacao.publicar (std::move (audio));
}

void Som::recolher()
{
    sequenciador.recolher();
    gravacao.recolher();
}

void Som::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    aparelho = device;
    const auto taxa = device->getCurrentSampleRate();
    blocoMaximo = juce::jmax (blocoMinimoReservado, device->getCurrentBufferSizeSamples());

    mistura.setSize (2, blocoMaximo);
    saidaDoPlugin.setSize (canaisDoPlugin, blocoMaximo);
    silencio.assign ((size_t) blocoMaximo, 0.0f);
    Sequenciador::reservar (midi);
    kit.preparar (taxa);
    detector.preparar (taxa);
}

void Som::audioDeviceIOCallbackWithContext (const float* const* entradas, int numEntradas,
                                            float* const* saidas, int numSaidas, int amostras,
                                            const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals semDenormais;
    detector.comecoDoBloco (segundos(), amostras);

    for (int c = 0; c < numSaidas; ++c)
        if (saidas[c] != nullptr)
            juce::FloatVectorOperations::clear (saidas[c], amostras);

    for (int lado = 0; lado < 2; ++lado)
        if (lado < numEntradas && entradas[lado] != nullptr)
            picoDaEntrada[(size_t) lado].ver (entradas[lado], amostras);

    if (blocoMaximo > 0)
        for (int inicio = 0; inicio < amostras; inicio += blocoMaximo)
            pedaco (entradas, numEntradas, saidas, numSaidas, inicio,
                    juce::jmin (blocoMaximo, amostras - inicio));

    detector.fimDoBloco (segundos(), aparelho != nullptr ? aparelho->getXRunCount() : -1);
}

void Som::pedaco (const float* const* entradas, int numEntradas, float* const* saidas, int numSaidas,
                  int inicio, int amostras) noexcept
{
    const auto* primeira = numEntradas > 0 && entradas[0] != nullptr ? entradas[0] + inicio : silencio.data();
    const auto* segunda = numEntradas > 1 && entradas[1] != nullptr ? entradas[1] + inicio : silencio.data();
    const auto qual = entrada.load();

    mistura.clear (0, amostras);

    if (auto* medindo = medidor.load())
    {
        medindo->processar (qual == Entrada::segunda ? segunda : primeira, mistura.getWritePointer (0), amostras);
        mistura.copyFrom (1, 0, mistura, 0, 0, amostras);
    }
    else
    {
        const auto grava = gravando.load();
        const auto toca = grava || querTocar.load();

        // Comecar a gravar volta ao comeco no mesmo bloco em que o arquivo comeca.
        if (const auto v = voltas.load(); v != voltasVistas || (grava && ! gravavaAntes))
        {
            voltasVistas = v;
            agora = 0;
        }

        gravavaAntes = grava;
        midi.clear();

        if (toca)
            sequenciador.bloco (agora, amostras, midi);
        else if (tocavaAntes)
            sequenciador.parar (midi);

        tocavaAntes = toca;

        if (plugin.load())
        {
            const Transporte transporte { agora, bpm, 4, 4, toca };
            const auto quantos = hospedeiro.processar (saidaDoPlugin, amostras, midi, transporte);
            pares.store (quantos);

            for (int p = 0; p < juce::jmin (quantos, canaisDoPlugin / 2); ++p)
                for (int lado = 0; lado < 2; ++lado)
                {
                    mistura.addFrom (lado, 0, saidaDoPlugin, 2 * p + lado, 0, amostras);

                    if (p < medidoresDoPlugin)
                        picoDoPlugin[(size_t) p].ver (saidaDoPlugin.getReadPointer (2 * p + lado), amostras);
                }
        }
        else
        {
            pares.store (0);
            juce::AudioBuffer<float> vista (mistura.getArrayOfWritePointers(), 2, amostras);
            kit.processar (vista, midi);
        }

        if (grava)
        {
            const float* canais[] = { qual == Entrada::segunda ? segunda : primeira, segunda };
            gravador.escrever (canais, amostras);
        }

        const auto* take = gravacao.pegar();

        if (take != nullptr && toca && ! grava && juntos.load() && take->getNumChannels() > 0)
        {
            const auto de = agora + atrasoDaPlaca.load();
            const auto comeco = juce::jmax<std::int64_t> (de, 0);
            const auto fim = juce::jmin<std::int64_t> (de + amostras, take->getNumSamples());

            if (fim > comeco)
                for (int lado = 0; lado < 2; ++lado)
                    mistura.addFrom (lado, (int) (comeco - de), *take, juce::jmin (lado, take->getNumChannels() - 1),
                                     (int) comeco, (int) (fim - comeco));
        }

        if (toca)
            agora += amostras;

        posicaoVista.store (agora);
    }

    for (int c = 0; c < juce::jmin (numSaidas, 2); ++c)
        if (saidas[c] != nullptr)
            juce::FloatVectorOperations::copy (saidas[c] + inicio, mistura.getReadPointer (c), amostras);

    picoDaSaida.ver (mistura.getReadPointer (0), amostras);
    picoDaSaida.ver (mistura.getReadPointer (1), amostras);
}

} // namespace homedaw
