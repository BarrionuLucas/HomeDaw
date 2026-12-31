// SPDX-License-Identifier: AGPL-3.0-only
// O relatorio em texto da sonda e o historico dos testes, que sobrevive a fechar o programa.
#pragma once

#include <juce_core/juce_core.h>

#include <map>
#include <vector>

namespace homedaw
{

/** Por que um teste acabou antes da hora; vai no registro e no relatorio. */
inline constexpr const char* testeInterrompido = "interrompido";
inline constexpr const char* testeSemPlaca = "a placa sumiu";

/** Um teste de 10 minutos, inteiro ou interrompido. */
struct RegistroDeTeste
{
    juce::Time quando;
    juce::String placa, caminho, instrumento;
    int bloco = 0;
    int segundos = 0;
    int falhas = 0;
    double media = 0.0, p99 = 0.0, pior = 0.0; // ms por bloco
    juce::String motivo;                        // vazio: foi ate o fim
};

/** Uma medicao de latencia: uma mediana por abertura da placa. */
struct RegistroDeMedida
{
    juce::Time quando;
    juce::String placa, caminho;
    int bloco = 0;
    std::vector<int> medidas;
    int mediana = 0;
    int variacao = 0;
};

/** Fica em %APPDATA%/HomeDaw/resultados.xml: o roteiro de teste fecha e abre a sonda no meio,
    e os testes feitos antes tambem entram no relatorio. */
struct Historico
{
    static constexpr int maximo = 50; // de cada tipo; os mais antigos saem

    std::vector<RegistroDeTeste> testes;     // em ordem de tempo
    std::vector<RegistroDeMedida> medidas;
    std::map<juce::String, int> janelas;     // quantas vezes a janela de cada plugin abriu

    void acrescentar (RegistroDeTeste teste);
    void acrescentar (RegistroDeMedida medida);

    /** Vazio se o arquivo nao existir ou nao der para ler. */
    static Historico ler (const juce::File& arquivo);
    juce::Result salvar (const juce::File& arquivo) const;
};

struct DadosDoRelatorio
{
    struct Tentativa
    {
        juce::String caminho, nome, motivo; // motivo vazio: foi este que abriu
    };

    juce::Time quando;
    juce::String sonda, juce, sistema, processador;
    int nucleos = 0;
    int memoriaEmMb = 0;

    // A placa escolhida e como ela abriu por ultimo.
    juce::String placa;
    juce::String caminho; // vazio: nao abriu
    int taxa = 0, bloco = 0, bits = 0, latenciaInformada = 0;
    juce::Array<double> taxas;
    juce::Array<int> blocos;
    std::vector<Tentativa> tentativas;

    juce::String plugin, versaoDoPlugin; // plugin vazio: kit simples
    int saidasDoPlugin = 0;

    Historico historico;
};

enum class Veredito { passou, ressalva, naoPassou, incompleto };

struct Julgamento
{
    Veredito veredito = Veredito::incompleto;
    juce::String motivo;
};

/** Olha a placa, o caminho e o bloco em uso: o teste mais novo de cada instrumento e a
    medida mais nova dessa combinacao. */
Julgamento julgar (const DadosDoRelatorio& dados);

/** "PASSOU", "PASSOU COM RESSALVA", "NÃO PASSOU" ou "INCOMPLETO". */
juce::String nomeDoVeredito (Veredito veredito);

/** O relatorio inteiro; a ultima linha e o veredito. A pasta do usuario e o nome dele sao
    trocados, porque o arquivo vai ser mandado por mensagem. */
juce::String textoDoRelatorio (const DadosDoRelatorio& dados, const juce::String& pastaDoUsuario = {},
                               const juce::String& usuario = {});

} // namespace homedaw
