// SPDX-License-Identifier: AGPL-3.0-only
// Roda todos os juce::UnitTest e devolve codigo diferente de 0 se algum falhar.

#include <juce_events/juce_events.h>

#include <iostream>

namespace
{
class Executor final : public juce::UnitTestRunner
{
    void logMessage (const juce::String& mensagem) override
    {
        std::cout << mensagem.toStdString() << std::endl;
    }
};
} // namespace

int main()
{
    const juce::ScopedJuceInitialiser_GUI iniciador;

    Executor executor;
    executor.setAssertOnFailure (false);
    executor.runAllTests();

    // Nenhum teste registrado tambem e erro: algum arquivo ficou fora do alvo.
    if (executor.getNumResults() == 0)
    {
        std::cout << "Nenhum teste foi executado." << std::endl;
        return 1;
    }

    int falhas = 0;

    for (int i = 0; i < executor.getNumResults(); ++i)
        falhas += executor.getResult (i)->failures;

    std::cout << "Falhas: " << falhas << std::endl;
    return falhas == 0 ? 0 : 1;
}
