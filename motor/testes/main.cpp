// SPDX-License-Identifier: AGPL-3.0-only
// Roda todos os juce::UnitTest e devolve codigo diferente de 0 se algum falhar.

#include "plugins/Procura.h"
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

#if JUCE_WINDOWS
juce::String texto (const wchar_t* argumento) { return juce::String (argumento); }
#else
juce::String texto (const char* argumento) { return juce::String::fromUTF8 (argumento); }
#endif

template <typename Letra>
int principal (int argc, Letra* argv[])
{
    const juce::ScopedJuceInitialiser_GUI iniciador;
    juce::StringArray pedido;

    for (int i = 1; i < argc; ++i)
        pedido.add (texto (argv[i]));

    if (pedido.size() == 2 && pedido[0] == "--gravar-ate-morrer")
        return homedaw::testes::gravarAteMorrer (juce::File (pedido[1]));

    if (pedido.size() == 3 && pedido[0] == homedaw::argumentoDeProcura)
        return homedaw::descreverPlugin (pedido[1], juce::File (pedido[2]));

    // Faz o papel de um plugin que trava durante a procura.
    if (pedido.size() > 0 && pedido[0] == "--dormir")
    {
        juce::Thread::sleep (30000);
        return 0;
    }

    // Um plugin travado cujo programa ja fechou: so o vigia do proprio filho o encerra.
    if (pedido.size() > 0 && pedido[0] == "--dormir-vigiado")
    {
        homedaw::vigiarEsteProcesso (500);
        juce::Thread::sleep (30000);
        return 0;
    }

    // Um filho que nao reconhecesse o que recebeu rodaria os testes, que abrem outros filhos, sem fim.
    if (! pedido.isEmpty())
    {
        std::cout << "Argumento desconhecido: " << pedido.joinIntoString (" ").toStdString() << std::endl;
        return 3;
    }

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
} // namespace

// No Windows, argv vem na pagina de codigo antiga, que estraga acentos em caminhos, e a lista de
// argumentos do JUCE so e preenchida por START_JUCE_APPLICATION. Por isso, wmain.
#if JUCE_WINDOWS
int wmain (int argc, wchar_t* argv[])
#else
int main (int argc, char* argv[])
#endif
{
    return principal (argc, argv);
}
