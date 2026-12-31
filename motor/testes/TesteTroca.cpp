// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/TrocaSemTrava.h"

#include <juce_core/juce_core.h>

namespace
{
struct TesteTroca final : public juce::UnitTest
{
    TesteTroca() : juce::UnitTest ("TrocaSemTrava", "nucleo") {}

    void runTest() override
    {
        beginTest ("a thread de audio pega a versao mais nova");

        homedaw::TrocaSemTrava<int> troca;
        expect (troca.pegar() == nullptr);

        troca.publicar (std::make_unique<int> (1));
        troca.publicar (std::make_unique<int> (2));

        const auto* dado = troca.pegar();
        expect (dado != nullptr);

        if (dado != nullptr)
            expectEquals (*dado, 2);

        beginTest ("sem versao nova, segue com a que tem");

        expectEquals (*troca.pegar(), 2);
        troca.publicar (std::make_unique<int> (3));
        expectEquals (*troca.pegar(), 3);
    }
};

TesteTroca testeTroca;
} // namespace
