// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/KitSimples.h"

#include <juce_core/juce_core.h>

namespace
{
using homedaw::KitSimples;

constexpr double taxa = 48000.0;

void golpe (juce::MidiBuffer& midi, int nota, int onde, int forca = 127)
{
    midi.addEvent (juce::MidiMessage::noteOn (1, nota, (juce::uint8) forca), onde);
}

juce::AudioBuffer<float> render (KitSimples& kit, const juce::MidiBuffer& midi, int amostras)
{
    juce::AudioBuffer<float> audio (2, amostras);
    audio.clear();
    kit.processar (audio, midi);
    return audio;
}

struct TesteKit final : public juce::UnitTest
{
    TesteKit() : juce::UnitTest ("KitSimples", "nucleo") {}

    void runTest() override
    {
        KitSimples kit;
        kit.preparar (taxa);

        beginTest ("sem notas, silencio");
        expectEquals (render (kit, {}, 4800).getMagnitude (0, 4800), 0.0f);

        beginTest ("o som comeca na amostra da nota");
        {
            juce::MidiBuffer midi;
            golpe (midi, 38, 100);
            const auto audio = render (kit, midi, 512);
            expectEquals (audio.getMagnitude (0, 100), 0.0f);
            expect (audio.getMagnitude (100, 100) > 0.05f);
        }

        beginTest ("16 golpes juntos nao passam de 0 dBFS");
        for (const int nota : { 36, 38, 49 })
        {
            kit.silenciar();
            juce::MidiBuffer midi;

            for (int i = 0; i < KitSimples::numVozes; ++i)
                golpe (midi, nota, 0);

            const auto audio = render (kit, midi, 9600);
            const auto pico = audio.getMagnitude (0, 9600);
            expect (pico <= 1.0f);
            expect (pico > 0.5f);
        }

        beginTest ("toda peca do mapa General MIDI soa");
        for (int nota = 35; nota <= 59; ++nota)
        {
            kit.silenciar();
            juce::MidiBuffer midi;
            golpe (midi, nota, 0, 100);
            expect (render (kit, midi, 4800).getMagnitude (0, 4800) > 0.02f, "nota " + juce::String (nota));
        }

        beginTest ("nota fora do mapa e nota com forca zero nao soam");
        {
            kit.silenciar();
            juce::MidiBuffer midi;
            golpe (midi, 20, 0);
            midi.addEvent (juce::MidiMessage::noteOff (1, 36), 10);
            expectEquals (render (kit, midi, 4800).getMagnitude (0, 4800), 0.0f);
        }

        beginTest ("o chimbal fechado corta o aberto");
        {
            juce::MidiBuffer soAberto, comFechado;
            golpe (soAberto, 46, 0);
            golpe (comFechado, 46, 0);
            golpe (comFechado, 42, 480);

            kit.silenciar();
            const auto a = render (kit, soAberto, 9600);
            kit.silenciar();
            const auto b = render (kit, comFechado, 9600);

            // 100 ms depois, o aberto sozinho ainda soa; cortado, quase nada.
            expect (b.getRMSLevel (0, 4800, 4800) < a.getRMSLevel (0, 4800, 4800) * 0.2f);
        }
    }
};

TesteKit testeKit;
} // namespace
