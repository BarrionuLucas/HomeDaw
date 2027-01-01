// SPDX-License-Identifier: AGPL-3.0-only
// A janela unica da sonda, em cinco blocos: placa, falhas, bateria, gravacao e testes.
#pragma once

#include "nucleo/DetectorDeFalhas.h"
#include "nucleo/Gravador.h"
#include "nucleo/Relatorio.h"
#include "placa/Placa.h"
#include "plugins/Hospedeiro.h"
#include "plugins/Procura.h"
#include "sonda/Ajustes.h"
#include "sonda/Medicao.h"
#include "sonda/Som.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace homedaw
{

/** Uma barra de pico, de -60 a 0 dB, que cai devagar. Fica vermelha por 2 s se chegar ao teto. */
class Medidor final : public juce::Component
{
public:
    void nomear (const juce::String& novo) { nome = novo; }
    void definir (float pico);
    void paint (juce::Graphics& g) override;

private:
    juce::String nome;
    float nivel = 0.0f;
    int teto = 0; // tiques que faltam em vermelho
};

class Janela final : public juce::Component,
                     private juce::Timer,
                     private Placa::Avisos
{
public:
    struct Opcoes
    {
        juce::File pastaDeDados;     // sonda.xml, plugins.xml e resultados.xml; vazia: nao le nem grava
        juce::File pastaDeGravacoes;
        juce::File pastaDeRelatorios;
    };

    static constexpr int largura = 900;
    static constexpr int altura = 680;
    static constexpr std::uint32_t duracaoDoTeste = 10 * 60 * 1000; // ms

    Janela (std::vector<TipoNoCaminho> tipos, Opcoes opcoes);
    ~Janela() override;

    /** Abre a primeira placa, toca o groove por 5 s e chama fim com 0 se tocou. */
    void autoteste (std::function<void (int, juce::String)> fim);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Busca;

    struct Teste
    {
        std::uint32_t comeco = 0;
        RegistroDeTeste registro; // com o que o teste comecou; o resto entra no fim
    };

    void timerCallback() override;
    void placaSumiu (const juce::String& nome, const juce::String& motivo) override;
    void placaVoltou (const juce::String& nome) override;

    void montar();
    void listarPlacas();
    Pedido pedido() const;
    void abrirPlaca();
    void mostrarPorQueNaoAbriu (const juce::String& resumo, const juce::StringArray& motivos);
    void escolherInstrumento();
    void preencherInstrumentos();
    void carregarPlugin (const juce::PluginDescription& descricao, const juce::MemoryBlock& estado);
    void procurarPlugins();
    void carregarMidi();
    void tocar (const Musica& musica);
    void parar();
    void gravar();
    void pararDeGravar();
    void medir();
    void comecarTeste();
    void terminarTeste (const juce::String& motivo);
    DadosDoRelatorio dadosDoRelatorio() const;
    void salvarRelatorio();
    void salvarHistorico() const;
    void atualizarTela();
    int latencia (bool& medida) const;
    void passoDoAutoteste (std::uint32_t agora);
    void restaurar();
    void guardar();

    Opcoes opcoes;

    // Nesta ordem: a placa e fechada no destrutor antes de o resto sumir.
    Hospedeiro hospedeiro;
    Gravador gravador;
    DetectorDeFalhas detector;
    Som som { hospedeiro, gravador, detector };
    Placa placa;
    Medicao medicao { placa, som };

    std::vector<PlacaListada> placas;
    ListaDePlugins lista;
    std::unique_ptr<Busca> busca;
    Musica musica, midiCarregado;
    Ajustes ajustes;
    Historico historico; // testes e medidas, inclusive de antes de fechar o programa

    // O que se sabe da ultima placa aberta e da ultima medida (o relatorio usa).
    std::vector<Tentativa> tentativas;
    std::optional<Placa::Aberta> ultimaAberta;
    std::optional<std::pair<juce::String, int>> medidaPara; // caminho e bloco da latencia medida
    juce::File ultimaGravacao;

    std::optional<Teste> teste;
    std::uint32_t falhasDesde = 0;
    bool carregando = false;
    int tiques = 0;

    std::function<void (int, juce::String)> fimDoAutoteste;
    std::uint32_t autotesteDesde = 0;

    juce::GroupComponent grupoPlaca, grupoFalhas, grupoBateria, grupoGravacao, grupoTestes;

    juce::ComboBox escolhaPlaca, escolhaCaminho, escolhaBloco, escolhaInstrumento, escolhaEntrada;
    juce::TextButton botaoAtualizar, botaoAbrir, botaoZerar, botaoProcurar, botaoJanela,
        botaoGroove, botaoMidi, botaoTocarMidi, botaoParar, botaoGravar, botaoMedir, botaoTeste, botaoRelatorio;
    juce::ToggleButton tentarDeNovo, ouvirJunto;

    juce::Label dadosDaPlaca, avisoDaPlaca, contadorDeFalhas, tempoDeFalhas, avisoDaBateria,
        avisoDaGravacao, resultadoDaMedida, resultadoDoTeste, resultadoDoRelatorio, faltaNaPlaca, faltaNaBateria,
        faltaNaGravacao, faltaNosTestes;

    Medidor medidorEntrada1, medidorEntrada2, medidorSaida;
    std::array<Medidor, Som::medidoresDoPlugin> medidoresDoPlugin;

    std::unique_ptr<juce::FileChooser> escolhaDeArquivo;
    juce::ScopedMessageBox caixaDeAviso; // fecha junto com a janela

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Janela)
};

} // namespace homedaw
