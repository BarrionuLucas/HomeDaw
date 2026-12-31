// SPDX-License-Identifier: AGPL-3.0-only
// A escada de caminhos ate a placa: ASIO, WASAPI exclusivo, WASAPI compartilhado.
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

#include <memory>
#include <optional>
#include <vector>

namespace homedaw
{

/** Os projetos sao sempre a 48 kHz. */
constexpr double taxaDoProjeto = 48000.0;

enum class Caminho { asio, exclusivo, compartilhado };

/** "asio", "exclusivo" ou "compartilhado", como no contrato. */
juce::String nomeDoCaminho (Caminho caminho);

/** Um tipo de driver do JUCE e o degrau que ele ocupa. A lista vem na ordem da escada. */
struct TipoNoCaminho
{
    Caminho caminho;
    std::unique_ptr<juce::AudioIODeviceType> tipo;
};

struct NomeNoCaminho
{
    Caminho caminho;
    juce::String saida;    // vazio: este aparelho so grava
    juce::String entrada;  // vazio: este aparelho so toca
};

/** Um aparelho e os nomes com que cada caminho o enxerga. */
struct PlacaListada
{
    juce::String nome;
    std::vector<NomeNoCaminho> caminhos;
};

/** Procura os aparelhos de todos os tipos e junta os nomes do mesmo aparelho. */
std::vector<PlacaListada> listarPlacas (std::vector<TipoNoCaminho>& tipos);

/** Tira o que o Windows poe no nome quando o aparelho muda de porta, e o JUCE quando
    ha nomes repetidos: "Microfone (2- Fast Track) (2)" vira "Microfone (Fast Track)". */
juce::String nomeSemNumeros (const juce::String& nome);

struct Pedido
{
    juce::String nome;                // nome mostrado ou o da saida em algum caminho
    juce::String nomeEntrada;         // so se a entrada for outra
    std::optional<Caminho> caminho;   // vazio: subir a escada
    int bloco = 256;
};

/** O que aconteceu em um degrau. motivo vazio: foi este que abriu. */
struct Tentativa
{
    Caminho caminho;
    juce::String nome;
    juce::String motivo;
};

struct Subida
{
    std::unique_ptr<juce::AudioIODevice> placa; // aberta, ou nula
    Caminho caminho = Caminho::compartilhado;
    juce::StringArray nomesNoWindows;           // como o Windows chama o que abriu; pode ser vazio
    std::vector<Tentativa> tentativas;
    juce::String erro;                          // codigo do contrato, se nada abriu
};

/** Tenta abrir a placa a 48 kHz, degrau por degrau. So a thread principal. */
Subida abrirPelaEscada (std::vector<TipoNoCaminho>& tipos, const Pedido& pedido);

/** O menor bloco oferecido que seja pelo menos o pedido; se nao houver, o maior. */
int escolherBloco (const juce::Array<int>& oferecidos, int pedido);

} // namespace homedaw
