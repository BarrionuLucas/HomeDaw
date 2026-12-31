// SPDX-License-Identifier: AGPL-3.0-only
// Um plugin carregado: abrir na ordem certa, tocar um bloco e mostrar a janela dele.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace homedaw
{

/** Onde a musica esta no comeco do bloco, para o plugin acompanhar. */
struct Transporte
{
    std::int64_t amostra = 0;
    double bpm = 96.0;
    int numerador = 4;
    int denominador = 4;
    bool tocando = false;
};

/** O AudioPlayHead inteiro. O JUCE so repassa ao plugin o que recebe aqui. */
class CabecaDeLeitura final : public juce::AudioPlayHead
{
public:
    void atualizar (const Transporte& transporte, double taxa) noexcept;
    juce::Optional<PositionInfo> getPosition() const override { return posicao; }

private:
    PositionInfo posicao;
};

/** Carrega, descarrega e mostra a janela so na thread principal. processar() e da thread
    de audio e pode correr ao mesmo tempo que os outros. */
class Hospedeiro
{
public:
    Hospedeiro() = default;
    ~Hospedeiro();

    /** Troca o plugin carregado. estado: o que estado() devolveu antes, se houver.
        A mensagem de erro e um codigo do contrato; o texto do plugin fica em detalhe(). A excecao e
        "plugin_ocupado": um plugin pode rodar a fila de mensagens enquanto abre ou fecha, e um
        pedido feito dali de dentro e recusado, em vez de trocar o plugin pela metade. */
    juce::Result carregar (const juce::PluginDescription& descricao, double taxa, int bloco,
                           const juce::MemoryBlock& estadoSalvo = {});

    void descarregar();

    bool carregado() const noexcept { return plugin != nullptr; }
    const juce::String& detalhe() const noexcept { return ultimoDetalhe; }
    juce::String nome() const;
    juce::String versao() const;

    /** Quantos pares estereo processar() preenche: um por saida ligada do plugin. */
    int saidasEstereo() const noexcept { return (int) saidas.size(); }

    /** false: o plugin nao aceitou ligar todas as saidas. */
    bool todasAsSaidas() const noexcept { return todas; }

    juce::MemoryBlock estado() const;

    /** Thread de audio. Limpa as primeiras `amostras` de destino e escreve a saida i do plugin
        nos canais 2i e 2i+1 (mono vai para os dois). O que nao couber em destino se perde.
        Devolve quantos pares o plugin tem; 0 se nao ha plugin. */
    int processar (juce::AudioBuffer<float>& destino, int amostras,
                   const juce::MidiBuffer& midi, const Transporte& transporte) noexcept;

    /** Com a janela ja aberta, so a traz para a frente. */
    juce::Result abrirJanela();
    void fecharJanela();
    bool janelaAberta() const noexcept { return janela != nullptr; }
    int aberturasDaJanela() const noexcept { return aberturas; }

private:
    class Janela;

    struct Saida
    {
        int primeiroCanal;
        int canais;
    };

    void soltar();

    juce::VST3PluginFormat formato;
    CabecaDeLeitura cabeca;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<juce::DocumentWindow> janela;
    int aberturas = 0;
    bool todas = false;
    bool mexendo = false; // carregando ou descarregando
    juce::String ultimoDetalhe;

    // Preparados antes de publicar o plugin; depois disso, so a thread de audio mexe.
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer eventos;
    std::vector<Saida> saidas;
    int canaisDoBloco = 0;
    int blocoPreparado = 0;
    double taxa = 48000.0;

    std::atomic<juce::AudioPluginInstance*> ativo { nullptr };
    std::atomic<bool> ocupado { false };
};

} // namespace homedaw
