// SPDX-License-Identifier: AGPL-3.0-only

#include "plugins/Hospedeiro.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace homedaw
{
namespace
{
/** Folga para os eventos de um bloco, inclusive os que o plugin devolver. */
constexpr int bytesDeEventos = 32768;
} // namespace

void CabecaDeLeitura::atualizar (const Transporte& t, double taxa) noexcept
{
    const auto segundos = (double) t.amostra / taxa;
    const auto seminimas = segundos * t.bpm / 60.0;
    const auto porCompasso = t.numerador * 4.0 / t.denominador;
    const auto compassos = std::floor (seminimas / porCompasso);

    posicao.setTimeInSamples (t.amostra);
    posicao.setTimeInSeconds (segundos);
    posicao.setBpm (t.bpm);
    posicao.setTimeSignature (TimeSignature { t.numerador, t.denominador });
    posicao.setPpqPosition (seminimas);
    posicao.setPpqPositionOfLastBarStart (compassos * porCompasso);
    posicao.setBarCount ((std::int64_t) compassos);
    posicao.setIsPlaying (t.tocando);
}

class Hospedeiro::Janela final : public juce::DocumentWindow
{
public:
    Janela (const juce::String& titulo, juce::AudioProcessorEditor* editor, std::function<void()> aoPedirParaFechar)
        : juce::DocumentWindow (titulo, juce::Colours::black, juce::DocumentWindow::closeButton),
          aoFechar (std::move (aoPedirParaFechar))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        // aoFechar destroi esta janela, e a funcao junto: chame uma copia.
        const auto fechar = aoFechar;
        fechar();
    }

private:
    std::function<void()> aoFechar;
};

Hospedeiro::~Hospedeiro()
{
    soltar();
}

juce::Result Hospedeiro::carregar (const juce::PluginDescription& descricao, double novaTaxa, int bloco,
                                   const juce::MemoryBlock& estadoSalvo)
{
    if (mexendo)
        return juce::Result::fail ("plugin_ocupado");

    const juce::ScopedValueSetter<bool> marca (mexendo, true);
    soltar();
    ultimoDetalhe.clear();

    auto novo = formato.createInstanceFromDescription (descricao, novaTaxa, bloco, ultimoDetalhe);

    if (novo == nullptr)
        return juce::Result::fail ("plugin_faltando");

    // Esta ordem importa: saidas, preparo e so entao o estado.
    todas = novo->enableAllBuses();
    novo->setPlayHead (&cabeca);
    novo->setRateAndBufferSizeDetails (novaTaxa, bloco);
    novo->prepareToPlay (novaTaxa, bloco);

    if (! estadoSalvo.isEmpty())
        novo->setStateInformation (estadoSalvo.getData(), (int) estadoSalvo.getSize());

    taxa = novaTaxa;
    blocoPreparado = juce::jmax (1, bloco);
    canaisDoBloco = juce::jmax (1, novo->getTotalNumInputChannels(), novo->getTotalNumOutputChannels());

    for (int i = 0; i < novo->getBusCount (false); ++i)
        if (const auto canais = novo->getChannelCountOfBus (false, i); canais > 0)
            saidas.push_back ({ novo->getChannelIndexInProcessBlockBuffer (false, i, 0), canais });

    audio.setSize (canaisDoBloco, blocoPreparado);
    eventos.ensureSize (bytesDeEventos);

    plugin = std::move (novo);
    ativo.store (plugin.get());
    return juce::Result::ok();
}

void Hospedeiro::descarregar()
{
    if (mexendo)
        return;

    const juce::ScopedValueSetter<bool> marca (mexendo, true);
    soltar();
}

void Hospedeiro::soltar()
{
    // Primeiro o som: depois disto a thread de audio nao toca mais no plugin.
    ativo.store (nullptr);

    while (ocupado.load())
        juce::Thread::sleep (1);

    fecharJanela();

    if (plugin != nullptr)
    {
        plugin->releaseResources();
        plugin.reset();
    }

    saidas.clear();
    todas = false;
}

juce::String Hospedeiro::nome() const
{
    return plugin != nullptr ? plugin->getPluginDescription().name : juce::String();
}

juce::String Hospedeiro::versao() const
{
    return plugin != nullptr ? plugin->getPluginDescription().version : juce::String();
}

juce::MemoryBlock Hospedeiro::estado() const
{
    juce::MemoryBlock bloco;

    if (plugin != nullptr)
        plugin->getStateInformation (bloco);

    return bloco;
}

int Hospedeiro::processar (juce::AudioBuffer<float>& destino, int amostras,
                           const juce::MidiBuffer& midi, const Transporte& transporte) noexcept
{
    const juce::ScopedNoDenormals semDenormais;
    destino.clear (0, amostras);

    ocupado.store (true);
    auto* atual = ativo.load();

    if (atual == nullptr)
    {
        ocupado.store (false);
        return 0;
    }

    // A placa pode pedir mais do que o bloco preparado: o plugin recebe em pedacos.
    for (int inicio = 0; inicio < amostras; inicio += blocoPreparado)
    {
        const auto n = juce::jmin (blocoPreparado, amostras - inicio);

        audio.setSize (canaisDoBloco, n, false, false, true); // cabe no ja alocado
        audio.clear();
        eventos.clear();
        eventos.addEvents (midi, inicio, n, -inicio);

        auto aqui = transporte;
        aqui.amostra += aqui.tocando ? inicio : 0;
        cabeca.atualizar (aqui, taxa);

        atual->processBlock (audio, eventos);

        for (int s = 0; s < (int) saidas.size(); ++s)
        {
            const auto& saida = saidas[(size_t) s];

            for (int lado = 0; lado < 2; ++lado)
            {
                const auto canal = 2 * s + lado;
                const auto origem = saida.primeiroCanal + juce::jmin (lado, saida.canais - 1);

                if (canal < destino.getNumChannels())
                    destino.copyFrom (canal, inicio, audio.getReadPointer (origem), n);
            }
        }
    }

    const auto pares = (int) saidas.size();
    ocupado.store (false);
    return pares;
}

juce::Result Hospedeiro::abrirJanela()
{
    if (mexendo)
        return juce::Result::fail ("plugin_ocupado");

    if (plugin == nullptr)
        return juce::Result::fail ("plugin_faltando");

    if (janela != nullptr)
    {
        janela->toFront (true);
        return juce::Result::ok();
    }

    // Sem hasEditor() antes: ele cria um editor so para responder.
    auto* editor = plugin->createEditorAndMakeActive();

    if (editor == nullptr)
        return juce::Result::fail ("sem_janela");

    janela = std::make_unique<Janela> (nome(), editor, [this] { fecharJanela(); });
    ++aberturas;
    return juce::Result::ok();
}

void Hospedeiro::fecharJanela()
{
    janela.reset();
}

} // namespace homedaw
