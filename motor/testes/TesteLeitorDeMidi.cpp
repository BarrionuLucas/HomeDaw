// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/LeitorDeMidi.h"

#include <juce_core/juce_core.h>

namespace
{
using homedaw::Musica;

void nota (juce::MidiMessageSequence& trilha, int numero, double tique, double duracao)
{
    trilha.addEvent (juce::MidiMessage::noteOn (10, numero, (juce::uint8) 100), tique);
    trilha.addEvent (juce::MidiMessage::noteOff (10, numero), tique + duracao);
}

juce::MemoryBlock arquivoDeTeste()
{
    juce::MidiMessageSequence andamento, baixos, pratos;
    andamento.addEvent (juce::MidiMessage::tempoMetaEvent (625000), 0);      // 96 BPM
    andamento.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    andamento.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 3840);   // 120 BPM no compasso 2
    nota (baixos, 36, 0, 240);
    nota (baixos, 38, 960, 240);
    nota (baixos, 36, 4800, 240);
    nota (pratos, 42, 1920, 120);

    juce::MidiFile arquivo;
    arquivo.setTicksPerQuarterNote (960);
    arquivo.addTrack (andamento);
    arquivo.addTrack (baixos);
    arquivo.addTrack (pratos);

    juce::MemoryOutputStream saida;
    arquivo.writeTo (saida);
    return saida.getMemoryBlock();
}

/** Uma trilha a 960 tiques por seminima, sem andamento: 120 BPM, compasso de 96.000 amostras. */
std::int64_t duracaoDe (const juce::MidiMessageSequence& trilha)
{
    juce::MidiFile arquivo;
    arquivo.setTicksPerQuarterNote (960);
    arquivo.addTrack (trilha);

    juce::MemoryOutputStream saida;
    arquivo.writeTo (saida);
    juce::MemoryInputStream entrada (saida.getData(), saida.getDataSize(), false);
    const auto musica = homedaw::lerMidi (entrada);
    return musica.has_value() ? musica->duracao : -1;
}

struct TesteLeitorDeMidi final : public juce::UnitTest
{
    TesteLeitorDeMidi() : juce::UnitTest ("LeitorDeMidi", "nucleo") {}

    void runTest() override
    {
        beginTest ("junta as trilhas e acha a amostra certa com mudanca de andamento");
        {
            const auto dados = arquivoDeTeste();
            juce::MemoryInputStream entrada (dados, false);
            const auto musica = homedaw::lerMidi (entrada);

            expect (musica.has_value());

            if (musica.has_value())
                conferir (*musica);
        }

        beginTest ("le do disco");
        {
            const juce::TemporaryFile temporario (".mid");
            const auto dados = arquivoDeTeste();
            expect (temporario.getFile().replaceWithData (dados.getData(), dados.getSize()));

            const auto musica = homedaw::lerMidi (temporario.getFile());
            expect (musica.has_value() && musica->notas.size() == 4);
        }

        beginTest ("o que nao e MIDI devolve vazio");
        {
            juce::MemoryInputStream entrada ("isto nao e um arquivo MIDI", 26, false);
            expect (! homedaw::lerMidi (entrada).has_value());
            expect (! homedaw::lerMidi (juce::File ("/nao/existe.mid")).has_value());
        }

        beginTest ("nota que passa um pouco da barra nao cria compasso");
        {
            juce::MidiMessageSequence trilha;
            nota (trilha, 36, 0, 240);
            nota (trilha, 49, 3600, 250);
            expectEquals (duracaoDe (trilha), (std::int64_t) 96000);
        }

        beginTest ("o silencio ate o fim da trilha conta");
        {
            juce::MidiMessageSequence trilha;
            nota (trilha, 36, 0, 240);
            trilha.addEvent (juce::MidiMessage::endOfTrack(), 4 * 3840);
            expectEquals (duracaoDe (trilha), (std::int64_t) 384000);
        }

        beginTest ("formula de compasso nova no tempo da ultima nota vale para ela");
        {
            juce::MidiMessageSequence trilha;
            nota (trilha, 36, 0, 240);
            trilha.addEvent (juce::MidiMessage::timeSignatureMetaEvent (3, 4), 3840);
            nota (trilha, 38, 3840, 240);
            expectEquals (duracaoDe (trilha), (std::int64_t) (96000 + 72000));
        }

        beginTest ("formula de compasso invalida e ignorada");
        {
            const juce::uint8 grandeDemais[] = { 0xff, 0x58, 0x04, 4, 40, 24, 8 };

            juce::MidiMessageSequence trilha;
            trilha.addEvent (juce::MidiMessage::timeSignatureMetaEvent (0, 4), 0);
            trilha.addEvent (juce::MidiMessage (grandeDemais, (int) sizeof (grandeDemais)), 0);
            nota (trilha, 36, 0, 240);
            expectEquals (duracaoDe (trilha), (std::int64_t) 96000);
        }

        beginTest ("tempo em SMPTE nao tem compasso: a duracao vai ate o fim da ultima nota");
        {
            juce::MidiMessageSequence trilha;
            nota (trilha, 36, 0, 500); // 1.000 tiques por segundo

            juce::MidiFile arquivo;
            arquivo.setSmpteTimeFormat (25, 40);
            arquivo.addTrack (trilha);

            juce::MemoryOutputStream saida;
            arquivo.writeTo (saida);
            juce::MemoryInputStream entrada (saida.getData(), saida.getDataSize(), false);
            const auto musica = homedaw::lerMidi (entrada);

            expect (musica.has_value() && musica->duracao == 24000);
        }

        beginTest ("o groove embutido");
        {
            const auto groove = homedaw::grooveEmbutido();

            expectEquals (groove.duracao, (std::int64_t) 480000);
            expectEquals ((int) groove.notas.size(), 49); // 8 bumbos, 8 caixas, 32 chimbais, 1 crash
            expectEquals (inicios (groove, 36).front(), (std::int64_t) 0);
            expectEquals (inicios (groove, 36)[1], (std::int64_t) 60000);
            expectEquals (inicios (groove, 38).front(), (std::int64_t) 30000);
            expectEquals (inicios (groove, 38)[1], (std::int64_t) 90000);
            expectEquals (inicios (groove, 42)[1], (std::int64_t) 15000);
            expect (inicios (groove, 49) == std::vector<std::int64_t> { 0 });

            for (const auto& n : groove.notas)
                expectEquals (n.duracao, (std::int32_t) 7500);
        }
    }

    static std::vector<std::int64_t> inicios (const Musica& musica, int numero)
    {
        std::vector<std::int64_t> saida;

        for (const auto& n : musica.notas)
            if (n.numero == numero)
                saida.push_back (n.inicio);

        return saida;
    }

    void conferir (const Musica& musica)
    {
        // A 96 BPM sao 31,25 amostras por tique; a 120 BPM, 25.
        expectEquals ((int) musica.notas.size(), 4);
        expect (inicios (musica, 36) == std::vector<std::int64_t> { 0, 144000 });
        expect (inicios (musica, 38) == std::vector<std::int64_t> { 30000 });
        expect (inicios (musica, 42) == std::vector<std::int64_t> { 60000 });
        expectEquals (musica.notas.front().duracao, (std::int32_t) 7500);
        expectEquals ((int) musica.notas.front().forca, 100);
        expectEquals (musica.duracao, (std::int64_t) 216000); // dois compassos inteiros
    }
};

TesteLeitorDeMidi testeLeitorDeMidi;
} // namespace
