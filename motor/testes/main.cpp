// SPDX-License-Identifier: AGPL-3.0-only
// Roda todos os juce::UnitTest e devolve codigo diferente de 0 se algum falhar.

#include "testes/Filhos.h"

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
juce::StringArray argumentos (int argc, char* argv[])
{
   #if JUCE_WINDOWS
    // argv vem na pagina de codigo antiga, que estraga acentos em caminhos.
    juce::ignoreUnused (argc, argv);
    return juce::JUCEApplicationBase::getCommandLineParameterArray();
   #else
    juce::StringArray lista;

    for (int i = 1; i < argc; ++i)
        lista.add (juce::String::fromUTF8 (argv[i]));

    return lista;
   #endif
}
} // namespace

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI iniciador;
    const auto pedido = argumentos (argc, argv);

    if (pedido.size() == 2 && pedido[0] == "--gravar-ate-morrer")
        return homedaw::testes::gravarAteMorrer (juce::File (pedido[1]));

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
