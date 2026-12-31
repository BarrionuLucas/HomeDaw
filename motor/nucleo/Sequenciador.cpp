// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Sequenciador.h"

#include <algorithm>

namespace homedaw
{
namespace
{
/** Divisao que arredonda para baixo, para posicoes negativas (contagem). divisor > 0. */
std::int64_t dividirParaBaixo (std::int64_t valor, std::int64_t divisor) noexcept
{
    const auto quociente = valor / divisor;
    return (valor % divisor != 0 && valor < 0) ? quociente - 1 : quociente;
}
} // namespace

void Sequenciador::trocarNotas (std::unique_ptr<std::vector<Nota>> notas, std::int64_t ciclo)
{
    auto conteudo = std::make_unique<Conteudo>();

    if (notas != nullptr)
        conteudo->notas = std::move (*notas);

    std::stable_sort (conteudo->notas.begin(), conteudo->notas.end(),
                      [] (const Nota& a, const Nota& b) { return a.inicio < b.inicio; });

    conteudo->ciclo = std::max<std::int64_t> (0, ciclo);
    troca.publicar (std::move (conteudo));
}

void Sequenciador::bloco (std::int64_t inicio, int amostras, juce::MidiBuffer& saida) noexcept
{
    const auto* conteudo = troca.pegar();
    eventos = 0;

    if (amostras <= 0)
        return;

    // Pulou de posicao: o que estava soando para aqui, antes de qualquer nota nova.
    if (inicio != posicaoEsperada)
        soltarTudo (0, saida);

    const auto fim = inicio + amostras;
    posicaoEsperada = fim;

    if (conteudo != nullptr && ! conteudo->notas.empty())
    {
        const auto ciclo = conteudo->ciclo;

        if (ciclo == 0)
        {
            emitir (conteudo->notas, 0, inicio, fim, inicio, saida);
        }
        else
        {
            // Cada repeticao que encosta no bloco.
            for (auto base = dividirParaBaixo (inicio, ciclo) * ciclo; base < fim; base += ciclo)
                emitir (conteudo->notas, base,
                        std::max<std::int64_t> (inicio - base, 0), std::min (fim - base, ciclo),
                        inicio, saida);
        }
    }

    soltarAte (fim - 1, inicio, saida);
}

void Sequenciador::parar (juce::MidiBuffer& saida) noexcept
{
    // Depois de bloco() no mesmo buffer, soltar na posicao 0 poria o note-off antes do
    // note-on, e a nota ficaria presa.
    if (soando > 0)
        soltarTudo (saida.getLastEventTime(), saida);
}

void Sequenciador::soltarTudo (int onde, juce::MidiBuffer& saida) noexcept
{
    for (int numero = 0; numero < 128; ++numero)
        if (ligada[(size_t) numero])
            soltar (numero, onde, saida);
}

void Sequenciador::emitir (const std::vector<Nota>& notas, std::int64_t base, std::int64_t de, std::int64_t ate,
                           std::int64_t inicioDoBloco, juce::MidiBuffer& saida) noexcept
{
    auto nota = std::lower_bound (notas.begin(), notas.end(), de,
                                  [] (const Nota& n, std::int64_t valor) { return n.inicio < valor; });

    for (; nota != notas.end() && nota->inicio < ate; ++nota)
    {
        const auto quando = base + nota->inicio;
        const auto numero = std::min<int> (nota->numero, 127);

        soltarAte (quando, inicioDoBloco, saida);

        // Guarda lugar para este note-on e para o note-off de tudo que fica soando: um
        // note-off nunca e descartado, so note-on. Soltar uma nota nao muda essa soma,
        // entao depois de cheio nao cabe mais nada neste bloco.
        if (eventos + soando + 2 > maxEventosPorBloco)
            break;

        const auto onde = (int) (quando - inicioDoBloco);

        if (ligada[(size_t) numero])
            soltar (numero, onde, saida);

        const juce::uint8 ligar[] = { (juce::uint8) (0x90 | (canalMidi - 1)),
                                      (juce::uint8) numero,
                                      (juce::uint8) juce::jlimit (1, 127, (int) nota->forca) };
        saida.addEvent (ligar, 3, onde);

        ligada[(size_t) numero] = true;
        fimDe[(size_t) numero] = quando + std::max<std::int64_t> (1, nota->duracao);
        ++soando;
        ++eventos;
    }
}

void Sequenciador::soltarAte (std::int64_t limite, std::int64_t inicioDoBloco, juce::MidiBuffer& saida) noexcept
{
    if (soando == 0)
        return;

    for (int numero = 0; numero < 128; ++numero)
        if (ligada[(size_t) numero] && fimDe[(size_t) numero] <= limite)
            soltar (numero, (int) std::max<std::int64_t> (0, fimDe[(size_t) numero] - inicioDoBloco), saida);
}

void Sequenciador::soltar (int numero, int onde, juce::MidiBuffer& saida) noexcept
{
    const juce::uint8 desligar[] = { (juce::uint8) (0x80 | (canalMidi - 1)), (juce::uint8) numero, 0 };
    saida.addEvent (desligar, 3, onde);

    ligada[(size_t) numero] = false;
    --soando;
    ++eventos;
}

} // namespace homedaw
