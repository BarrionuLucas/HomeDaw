// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "nucleo/Nota.h"
#include "nucleo/TrocaSemTrava.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <memory>
#include <vector>

namespace homedaw
{

/** Transforma uma lista de notas em note-on e note-off na amostra exata de cada bloco.

    A thread principal publica as notas com trocarNotas; a de audio chama bloco e parar.
    Todo note-on emitido ganha um note-off: no fim da nota, ao parar, ao pular de posicao
    ou quando a mesma nota e tocada de novo antes de acabar.
*/
class Sequenciador
{
public:
    static constexpr int maxEventosPorBloco = 512;

    /** Cada evento ocupa 9 bytes no MidiBuffer: 512 eventos sao 4608, mais a folga
        para os note-offs de um parar() no mesmo bloco. */
    static constexpr int bytesReservados = 8192;

    static constexpr int canalMidi = 1;

    /** Thread principal, antes de o audio comecar, em todo buffer passado a bloco(). */
    static void reservar (juce::MidiBuffer& buffer) { buffer.ensureSize (bytesReservados); }

    /** Thread principal. Com ciclo maior que zero, as notas entre 0 e ciclo se repetem. */
    void trocarNotas (std::unique_ptr<std::vector<Nota>> notas, std::int64_t ciclo = 0);

    /** Thread principal. Libera a versao que a thread de audio ja devolveu. */
    void recolher() { troca.recolher(); }

    /** Thread de audio. Acrescenta em saida os eventos de [inicio, inicio + amostras). */
    void bloco (std::int64_t inicio, int amostras, juce::MidiBuffer& saida) noexcept;

    /** Thread de audio. Note-off de tudo que esta soando, depois do ultimo evento que ja esta
        no buffer: no comeco do bloco, se ele estiver vazio. */
    void parar (juce::MidiBuffer& saida) noexcept;

private:
    struct Conteudo
    {
        std::vector<Nota> notas;
        std::int64_t ciclo = 0;
    };

    void soltarTudo (int onde, juce::MidiBuffer& saida) noexcept;
    void emitir (const std::vector<Nota>& notas, std::int64_t base, std::int64_t de, std::int64_t ate,
                 std::int64_t inicioDoBloco, juce::MidiBuffer& saida) noexcept;
    void soltarAte (std::int64_t limite, std::int64_t inicioDoBloco, juce::MidiBuffer& saida) noexcept;
    void soltar (int numero, int onde, juce::MidiBuffer& saida) noexcept;

    TrocaSemTrava<Conteudo> troca;

    std::array<bool, 128> ligada {};
    std::array<std::int64_t, 128> fimDe {};
    int soando = 0;
    int eventos = 0;
    std::int64_t posicaoEsperada = 0;
};

} // namespace homedaw
