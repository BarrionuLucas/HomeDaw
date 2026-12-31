// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <memory>
#include <optional>

namespace homedaw
{

/** O que ficou de uma gravacao. */
struct ResultadoDaGravacao
{
    juce::File arquivo;
    std::int64_t amostras = 0;           // duracao do arquivo
    float pico = 0.0f;                   // maior valor absoluto recebido
    std::optional<std::int64_t> tetoEm;  // amostra do arquivo em que bateu 3 vezes em 0 dBFS
    int falhas = 0;                      // blocos que nao couberam na memoria
    bool incompleto = false;             // o arquivo terminou antes do que foi recebido
};

/** Se o cabecalho de um WAV prometer mais som do que ha no arquivo (o disco encheu no
    meio), corrige os tamanhos para o que existe. Devolve true se mexeu.
    So para fechar uma gravacao: o som gravado nao muda, so os tamanhos no cabecalho. */
bool consertarWav (const juce::File& arquivo);

/** Grava WAV de 24 bits a 48 kHz sem tocar no disco pela thread de audio.

    O cabecalho e regravado a cada segundo: se o programa morrer, o arquivo abre ate ali.
    comecar e terminar sao da thread principal; escrever e da thread de audio.
*/
class Gravador
{
public:
    static constexpr double taxa = 48000.0;

    /** memoria: amostras guardadas ate o disco alcancar (4 s por padrao). */
    explicit Gravador (int memoria = 4 * 48000);
    ~Gravador();

    /** Canais 1 ou 2. Falha se o arquivo ja existir: uma gravacao nunca e sobrescrita. */
    juce::Result comecar (const juce::File& arquivo, int canais);

    /** Thread de audio. Um ponteiro por canal. Nao faz nada se nao estiver gravando. */
    void escrever (const float* const* dados, int amostras) noexcept;

    ResultadoDaGravacao terminar();

    bool gravando() const noexcept { return ativo.load() != nullptr; }

private:
    void medir (const float* const* dados, int amostras) noexcept;

    const int memoria;
    juce::TimeSliceThread disco { "HomeDaw disco" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> escritor;

    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> ativo { nullptr };
    std::atomic<bool> ocupado { false };

    // Da thread de audio enquanto grava; a principal so le depois de parar.
    std::int64_t recebidas = 0;
    std::int64_t silencioDevendo = 0;
    std::array<int, 2> seguidasNoTeto {};
    ResultadoDaGravacao resultado;
    int canais = 0;

    std::array<float, 512> silencio {};
};

} // namespace homedaw
