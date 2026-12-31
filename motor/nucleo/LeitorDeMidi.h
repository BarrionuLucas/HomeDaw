// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "nucleo/Nota.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <optional>
#include <vector>

namespace homedaw
{

/** Notas em ordem de inicio e a duracao para repetir, a 48 kHz. A duracao vai ate o fim do
    compasso da ultima nota, ou mais longe se o arquivo terminar em silencio. */
struct Musica
{
    std::vector<Nota> notas;
    std::int64_t duracao = 0;
};

/** Le um arquivo MIDI, juntando as trilhas. Vazio se nao der para ler. Thread principal. */
std::optional<Musica> lerMidi (juce::InputStream& entrada);
std::optional<Musica> lerMidi (const juce::File& arquivo);

/** 4 compassos a 96 BPM: bumbo nos tempos 1 e 3, caixa no 2 e no 4, chimbal em
    colcheias e um crash no primeiro tempo. */
Musica grooveEmbutido();

} // namespace homedaw
