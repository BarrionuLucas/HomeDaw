// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/DetectorDeFalhas.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>

namespace
{
using homedaw::DetectorDeFalhas;

/** 10 minutos de blocos de 10 ms com relogio de mentira. */
struct Relogio
{
    double agora = 100.0;

    void blocos (DetectorDeFalhas& detector, int quantos, double levou = 0.002, int xruns = 0)
    {
        for (int i = 0; i < quantos; ++i)
        {
            detector.comecoDoBloco (agora, 480);
            detector.fimDoBloco (agora + levou, xruns);
            agora += 0.010;
        }
    }
};

struct TesteDetector final : public juce::UnitTest
{
    TesteDetector() : juce::UnitTest ("DetectorDeFalhas", "nucleo") {}

    void runTest() override
    {
        auto detector = std::make_unique<DetectorDeFalhas>();
        detector->preparar (48000.0);
        Relogio relogio;

        beginTest ("atraso no aquecimento nao conta");
        relogio.blocos (*detector, 100);
        relogio.agora += 0.050;
        relogio.blocos (*detector, 200);
        expectEquals (detector->falhas(), 0);

        beginTest ("um bloco atrasado e um lento contam exatamente 2");
        relogio.agora += 0.010; // o proximo chega em 20 ms
        relogio.blocos (*detector, 50);
        relogio.blocos (*detector, 1, 0.012);
        relogio.blocos (*detector, 50);
        expectEquals (detector->falhas(), 2);

        beginTest ("xrun da placa conta; negativo e ignorado");
        relogio.blocos (*detector, 5, 0.002, -1);
        expectEquals (detector->falhas(), 2);
        relogio.blocos (*detector, 5, 0.002, 1);
        expectEquals (detector->falhas(), 3);

        beginTest ("zerar");
        detector->zerar();
        expectEquals (detector->falhas(), 0);
        expectEquals ((int) detector->tempos().blocos, 0);

        beginTest ("media, 99% e maximo");
        relogio.blocos (*detector, 99, 0.001);
        relogio.blocos (*detector, 1, 0.005);
        const auto t = detector->tempos();
        expectEquals ((int) t.blocos, 100);
        expectWithinAbsoluteError (t.media, 1.04, 0.001);
        expectWithinAbsoluteError (t.p99, 1.0, 0.02);
        expectWithinAbsoluteError (t.maximo, 5.0, 0.001);
    }
};

TesteDetector testeDetector;
} // namespace
