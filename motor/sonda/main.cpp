// SPDX-License-Identifier: AGPL-3.0-only
// A sonda: um programa pequeno para provar a placa e o plugin antes de o resto existir.
//
//   HomeDaw-sonda                                   abre a janela
//   HomeDaw-sonda --procurar <arquivo> <destino>    descreve um plugin e sai (usado pela procura)
//   HomeDaw-sonda --autoteste                       abre com a placa falsa, toca 5 s e sai

#include "placa/PlacaFalsa.h"
#include "plugins/Procura.h"
#include "sonda/Janela.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <iostream>

namespace
{
std::vector<homedaw::TipoNoCaminho> placaDeMentira()
{
    homedaw::AparelhoFalso aparelho;
    aparelho.saida = aparelho.entrada = "Placa falsa";

    auto tipo = std::make_unique<homedaw::TipoFalso>();
    tipo->acrescentar (aparelho);

    std::vector<homedaw::TipoNoCaminho> tipos;
    tipos.push_back ({ homedaw::Caminho::compartilhado, std::move (tipo) });
    return tipos;
}

class Moldura final : public juce::DocumentWindow
{
public:
    Moldura (const juce::String& titulo, std::unique_ptr<homedaw::Janela> conteudo)
        : juce::DocumentWindow (titulo, juce::Colour (0xff2b2b2b), juce::DocumentWindow::minimiseButton
                                                                       | juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (conteudo.release(), true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class Sonda final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "HomeDaw Sonda"; }
    const juce::String getApplicationVersion() override { return HOMEDAW_VERSAO; }

    // A procura chama este mesmo programa enquanto a janela esta aberta.
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        const auto pedido = getCommandLineParameterArray();

        if (pedido.size() == 3 && pedido[0] == homedaw::argumentoDeProcura)
        {
            setApplicationReturnValue (homedaw::descreverPlugin (pedido[1], juce::File (pedido[2])));
            quit();
            return;
        }

        const auto autoteste = pedido.contains ("--autoteste");
        const auto documentos = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                    .getChildFile ("HomeDaw");

        homedaw::Janela::Opcoes opcoes;
        opcoes.pastaDeDados = autoteste ? juce::File()
                                        : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                              .getChildFile ("HomeDaw");
        opcoes.pastaDeGravacoes = autoteste ? juce::File::getSpecialLocation (juce::File::tempDirectory)
                                            : documentos.getChildFile ("sonda");
        opcoes.pastaDeRelatorios = autoteste ? juce::File::getSpecialLocation (juce::File::tempDirectory)
                                             : documentos;

        auto janela = std::make_unique<homedaw::Janela> (autoteste ? placaDeMentira() : homedaw::tiposDoSistema(),
                                                        opcoes);
        auto* conteudo = janela.get();
        moldura = std::make_unique<Moldura> (getApplicationName() + " " + getApplicationVersion(),
                                             std::move (janela));

        if (autoteste)
            conteudo->autoteste ([this] (int codigo, const juce::String& motivo)
            {
                std::cout << "autoteste: " << motivo.toStdString() << std::endl;
                setApplicationReturnValue (codigo);
                quit();
            });
    }

    void shutdown() override
    {
        // No autoteste, o aviso diz em que ponto o fechamento travou, se travar.
        const auto avisar = getCommandLineParameterArray().contains ("--autoteste");

        if (avisar)
            std::cout << "autoteste: fechando" << std::endl;

        moldura.reset();

        if (avisar)
            std::cout << "autoteste: fechado" << std::endl;
    }

private:
    std::unique_ptr<Moldura> moldura;
};
} // namespace

START_JUCE_APPLICATION (Sonda)
