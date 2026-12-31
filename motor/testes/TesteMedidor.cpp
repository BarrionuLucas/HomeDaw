// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/MedidorDeLatencia.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

namespace
{
using homedaw::MedidorDeLatencia;

/** Um cabo de mentira: o que sai volta depois de `atraso` amostras, com ganho e chiado. */
std::optional<MedidorDeLatencia::Latencia> medir (int atraso, float ganho, float chiado, juce::Random& acaso)
{
    constexpr int bloco = 256;

    MedidorDeLatencia medidor;
    medidor.preparar (48000.0);

    std::vector<float> saiu;
    float entrada[bloco], saida[bloco];

    while (! medidor.terminou())
    {
        const auto agora = (int) saiu.size();

        for (int i = 0; i < bloco; ++i)
        {
            const auto de = agora + i - atraso; // atraso >= bloco: ja saiu
            const auto som = de >= 0 ? saiu[(size_t) de] * ganho : 0.0f;
            entrada[i] = som + chiado * (acaso.nextFloat() * 2.0f - 1.0f);
        }

        medidor.processar (entrada, saida, bloco);
        saiu.insert (saiu.end(), saida, saida + bloco);
    }

    return medidor.analisar();
}

struct TesteMedidor final : public juce::UnitTest
{
    TesteMedidor() : juce::UnitTest ("MedidorDeLatencia", "nucleo") {}

    void runTest() override
    {
        auto acaso = getRandom();
        const float chiado = (float) std::pow (10.0, -50.0 / 20.0);

        beginTest ("acha 1234 amostras com o sinal 20 dB mais baixo e chiado a -50 dBFS");
        {
            const auto r = medir (1234, 0.1f, chiado, acaso);
            expect (r.has_value());

            if (r.has_value())
            {
                expect (std::abs (r->amostras - 1234) <= 1, juce::String (r->amostras));
                expect (r->variacao <= 1);
                expectEquals (r->validos, 5);
            }
        }

        beginTest ("sinal invertido e atraso grande");
        {
            const auto r = medir (9000, -0.5f, 0.0f, acaso);
            expect (r.has_value() && r->amostras == 9000);
        }

        beginTest ("entrada muda: sinal nao achado");
        expect (! medir (1234, 0.0f, 0.0f, acaso).has_value());

        beginTest ("so chiado: sinal nao achado");
        expect (! medir (1234, 0.0f, 0.1f, acaso).has_value());

        beginTest ("antes de terminar nao ha resultado");
        {
            MedidorDeLatencia medidor;
            medidor.preparar (48000.0);
            expect (! medidor.analisar().has_value());
        }
    }
};

TesteMedidor testeMedidor;
} // namespace
