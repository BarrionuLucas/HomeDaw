// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/MedidorDeLatencia.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace homedaw
{

void MedidorDeLatencia::preparar (double taxa)
{
    const auto comprimento = (int) std::lround (0.010 * taxa);
    const auto rampa = std::max (1, (int) std::lround (0.0005 * taxa));
    constexpr double de = 200.0, ate = 8000.0;
    const double volume = std::pow (10.0, -12.0 / 20.0);

    pulso.assign ((size_t) comprimento, 0.0f);

    for (int i = 0; i < comprimento; ++i)
    {
        const double t = i / taxa;
        const double fase = 2.0 * std::numbers::pi * (de * t + (ate - de) * t * t / (2.0 * 0.010));
        const double janela = std::min ({ 1.0, i / (double) rampa, (comprimento - 1 - i) / (double) rampa });
        pulso[(size_t) i] = (float) (volume * janela * std::sin (fase));
    }

    espera = (int) std::lround (0.25 * taxa);    // a placa se acerta antes do primeiro pulso
    intervalo = (int) std::lround (0.5 * taxa);
    gravado.assign ((size_t) (espera + (pulsos + 1) * intervalo), 0.0f);
    posicao = 0;
    pronto.store (false);
}

void MedidorDeLatencia::processar (const float* entrada, float* saida, int amostras) noexcept
{
    for (int i = 0; i < amostras; ++i)
    {
        float som = 0.0f;

        if (posicao < gravado.size())
        {
            const auto depois = (int) posicao - espera;

            if (depois >= 0 && depois / intervalo < pulsos)
            {
                const auto dentro = depois % intervalo;

                if (dentro < (int) pulso.size())
                    som = pulso[(size_t) dentro];
            }

            gravado[posicao] = entrada != nullptr ? entrada[i] : 0.0f;

            if (++posicao == gravado.size())
                pronto.store (true);
        }

        saida[i] = som;
    }
}

std::optional<MedidorDeLatencia::Latencia> MedidorDeLatencia::analisar() const
{
    if (! pronto.load())
        return std::nullopt;

    const auto n = pulso.size();
    double energiaDoPulso = 0.0;

    for (const auto p : pulso)
        energiaDoPulso += (double) p * p;

    std::vector<int> achados;

    for (int k = 0; k < pulsos; ++k)
    {
        const auto comeco = (size_t) (espera + k * intervalo);
        double energia = 0.0;

        for (size_t i = 0; i < n; ++i)
            energia += (double) gravado[comeco + i] * gravado[comeco + i];

        double melhor = 0.0;
        int atraso = -1;

        for (size_t d = 0; d + n <= (size_t) intervalo; ++d)
        {
            const auto* trecho = gravado.data() + comeco + d;

            if (energia > 1.0e-12)
            {
                double produto = 0.0;

                for (size_t i = 0; i < n; ++i)
                    produto += (double) trecho[i] * pulso[i];

                // Em modulo: ha placa e cabo que invertem o sinal.
                const auto semelhanca = std::abs (produto) / std::sqrt (energia * energiaDoPulso);

                if (semelhanca > melhor)
                {
                    melhor = semelhanca;
                    atraso = (int) d;
                }
            }

            energia += (double) trecho[n] * trecho[n] - (double) trecho[0] * trecho[0];
        }

        if (melhor >= 0.6)
            achados.push_back (atraso);
    }

    if (achados.size() < 4)
        return std::nullopt;

    std::sort (achados.begin(), achados.end());
    const auto meio = achados.size() / 2;
    const auto mediana = achados.size() % 2 != 0 ? achados[meio]
                                                 : (achados[meio - 1] + achados[meio] + 1) / 2;

    return Latencia { mediana, achados.back() - achados.front(), (int) achados.size() };
}

} // namespace homedaw
