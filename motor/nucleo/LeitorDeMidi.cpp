// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/LeitorDeMidi.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace homedaw
{
namespace
{
constexpr double taxa = 48000.0;

std::int64_t emAmostras (double segundos)
{
    return (std::int64_t) std::llround (segundos * taxa);
}

/** Le a formula de compasso conferindo tamanho e limites. O getTimeSignatureInfo do JUCE
    nao confere, e um arquivo defeituoso daria divisao por zero. */
bool lerFormula (const juce::MidiMessage& mensagem, int& numerador, int& denominador)
{
    if (mensagem.getMetaEventLength() < 2)
        return false;

    const auto* dados = mensagem.getMetaEventData();

    if (dados[0] == 0 || dados[1] > 6) // ate semifusa (64)
        return false;

    numerador = dados[0];
    denominador = 1 << dados[1];
    return true;
}

/** Tique em que termina o ultimo compasso. Vale o compasso em que a ultima nota comeca (o
    que ela passa da barra nao cria outro) e o silencio ate o fim da trilha, com uma
    seminima de folga. */
double fimDaMusica (const juce::MidiFile& arquivo, double ultimoInicio, double fimDaTrilha)
{
    const auto porSeminima = (double) arquivo.getTimeFormat();

    juce::MidiMessageSequence formulas;
    arquivo.findAllTimeSigEvents (formulas);

    int numerador = 4, denominador = 4;
    double base = 0.0;

    for (const auto* evento : formulas)
    {
        if (evento->message.getTimeStamp() > ultimoInicio)
            break;

        if (lerFormula (evento->message, numerador, denominador))
            base = evento->message.getTimeStamp();
    }

    const auto compasso = porSeminima * 4.0 * numerador / denominador;
    const auto ateAUltimaNota = std::floor ((ultimoInicio - base) / compasso) + 1.0;
    const auto ateOFim = std::ceil ((fimDaTrilha - base - porSeminima) / compasso);
    return base + std::max (ateAUltimaNota, ateOFim) * compasso;
}
} // namespace

std::optional<Musica> lerMidi (juce::InputStream& entrada)
{
    juce::MidiFile arquivo;

    if (! arquivo.readFrom (entrada, true) || arquivo.getTimeFormat() == 0)
        return std::nullopt;

    const auto trilhas = arquivo.getNumTracks();
    double ultimoInicio = 0.0, fimDaTrilha = 0.0;

    for (int t = 0; t < trilhas; ++t)
    {
        for (const auto* evento : *arquivo.getTrack (t))
        {
            const auto& mensagem = evento->message;

            if (mensagem.isNoteOn())
                ultimoInicio = std::max (ultimoInicio, mensagem.getTimeStamp());
            else if (mensagem.isEndOfTrackMetaEvent())
                fimDaTrilha = std::max (fimDaTrilha, mensagem.getTimeStamp());
        }
    }

    const auto temCompasso = arquivo.getTimeFormat() > 0; // tempo em SMPTE nao tem compasso

    // Uma marca no fim do compasso passa pela mesma conversao das notas, com as mesmas
    // mudancas de andamento.
    if (temCompasso)
    {
        juce::MidiMessageSequence marca;
        marca.addEvent (juce::MidiMessage::textMetaEvent (6, "fim"),
                        fimDaMusica (arquivo, ultimoInicio, fimDaTrilha));
        arquivo.addTrack (marca);
    }

    arquivo.convertTimestampTicksToSeconds();

    Musica musica;

    for (int t = 0; t < trilhas; ++t)
    {
        for (const auto* evento : *arquivo.getTrack (t))
        {
            const auto& mensagem = evento->message;

            if (! mensagem.isNoteOn())
                continue;

            const auto inicio = emAmostras (mensagem.getTimeStamp());
            const auto fim = evento->noteOffObject != nullptr
                                 ? emAmostras (evento->noteOffObject->message.getTimeStamp())
                                 : inicio + 7500;
            const auto duracao = juce::jlimit<std::int64_t> (1, std::numeric_limits<std::int32_t>::max(),
                                                             fim - inicio);

            musica.notas.push_back ({ inicio, (std::int32_t) duracao,
                                      (std::uint8_t) mensagem.getNoteNumber(),
                                      mensagem.getVelocity() });
        }
    }

    std::stable_sort (musica.notas.begin(), musica.notas.end(),
                      [] (const Nota& a, const Nota& b) { return a.inicio < b.inicio; });

    if (! musica.notas.empty())
    {
        if (temCompasso)
            musica.duracao = emAmostras (arquivo.getTrack (trilhas)->getStartTime());
        else
            for (const auto& n : musica.notas)
                musica.duracao = std::max (musica.duracao, n.inicio + n.duracao);
    }

    return musica;
}

std::optional<Musica> lerMidi (const juce::File& arquivo)
{
    juce::FileInputStream entrada (arquivo);

    if (! entrada.openedOk())
        return std::nullopt;

    return lerMidi (entrada);
}

Musica grooveEmbutido()
{
    constexpr std::int64_t semicolcheia = 7500; // 96 BPM a 48 kHz
    constexpr int semicolcheiasPorCompasso = 16;
    constexpr int compassos = 4;

    Musica musica;
    musica.duracao = compassos * semicolcheiasPorCompasso * semicolcheia;

    const auto por = [&musica] (int passo, int numero, int forca)
    {
        musica.notas.push_back ({ passo * semicolcheia, (std::int32_t) semicolcheia,
                                  (std::uint8_t) numero, (std::uint8_t) forca });
    };

    for (int c = 0; c < compassos; ++c)
    {
        const auto comeco = c * semicolcheiasPorCompasso;

        for (int passo = 0; passo < semicolcheiasPorCompasso; passo += 2)
        {
            if (c == 0 && passo == 0)
                por (comeco, 49, 105); // crash

            if (passo == 0 || passo == 8)
                por (comeco + passo, 36, 110); // bumbo nos tempos 1 e 3

            if (passo == 4 || passo == 12)
                por (comeco + passo, 38, 100); // caixa no 2 e no 4

            por (comeco + passo, 42, passo % 4 == 0 ? 85 : 65); // chimbal em colcheias
        }
    }

    return musica;
}

} // namespace homedaw
