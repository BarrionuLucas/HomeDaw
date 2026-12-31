// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Sequenciador.h"

#include <juce_core/juce_core.h>

#include <algorithm>

namespace
{
using homedaw::Nota;
using homedaw::Sequenciador;

struct Evento
{
    std::int64_t onde;
    bool liga;
    int numero;
};

std::unique_ptr<std::vector<Nota>> lista (std::initializer_list<Nota> notas)
{
    return std::make_unique<std::vector<Nota>> (notas);
}

void guardar (const juce::MidiBuffer& buffer, std::int64_t inicio, std::vector<Evento>& eventos)
{
    for (const auto m : buffer)
        eventos.push_back ({ inicio + m.samplePosition, (m.data[0] & 0xf0) == 0x90, m.data[1] });
}

/** Toca [de, ate) em blocos e devolve os eventos com posicao absoluta. */
std::vector<Evento> tocar (Sequenciador& sequenciador, std::int64_t de, std::int64_t ate, int tamanho)
{
    juce::MidiBuffer buffer;
    Sequenciador::reservar (buffer);
    std::vector<Evento> eventos;

    for (auto p = de; p < ate; p += tamanho)
    {
        buffer.clear();
        sequenciador.bloco (p, tamanho, buffer);
        guardar (buffer, p, eventos);
    }

    return eventos;
}

std::vector<std::int64_t> posicoes (const std::vector<Evento>& eventos, int numero, bool liga)
{
    std::vector<std::int64_t> saida;

    for (const auto& e : eventos)
        if (e.numero == numero && e.liga == liga)
            saida.push_back (e.onde);

    return saida;
}

/** Em cada nota, ligar e desligar se alternam e terminam desligados. */
bool cadaNoteOnTemSeuNoteOff (const std::vector<Evento>& eventos)
{
    bool ligada[128] = {};

    for (const auto& e : eventos)
    {
        if (e.liga == ligada[e.numero])
            return false;

        ligada[e.numero] = e.liga;
    }

    return std::none_of (std::begin (ligada), std::end (ligada), [] (bool l) { return l; });
}

struct TesteSequenciador final : public juce::UnitTest
{
    TesteSequenciador() : juce::UnitTest ("Sequenciador", "nucleo") {}

    void runTest() override
    {
        testarPosicaoExata();
        testarTrocaEnquantoToca();
        testarPuloEParada();
        testarCiclo();
        testarLimiteDeEventos();
        testarOrdem();
    }

    void testarPosicaoExata()
    {
        for (const int bloco : { 64, 256, 441, 512 })
        {
            beginTest ("notas na amostra exata, bloco de " + juce::String (bloco));

            const std::int64_t comeco = 3 * bloco;
            const std::int64_t meio = 5 * bloco + bloco / 2;
            const std::int64_t ultima = 7 * bloco + bloco - 1;
            const std::int64_t acabaNaDivisa = 9 * bloco + 10; // dura ate o comeco do bloco 10

            Sequenciador s;
            s.trocarNotas (lista ({ { comeco, 100, 36, 100 },
                                    { meio, 2 * bloco + 7, 38, 90 },
                                    { ultima, 1, 42, 80 },
                                    { acabaNaDivisa, bloco - 10, 49, 70 } }));

            const auto eventos = tocar (s, 0, 16 * bloco, bloco);

            expectEquals ((int) eventos.size(), 8);
            expect (posicoes (eventos, 36, true) == std::vector<std::int64_t> { comeco });
            expect (posicoes (eventos, 36, false) == std::vector<std::int64_t> { comeco + 100 });
            expect (posicoes (eventos, 38, true) == std::vector<std::int64_t> { meio });
            expect (posicoes (eventos, 38, false) == std::vector<std::int64_t> { meio + 2 * bloco + 7 });
            expect (posicoes (eventos, 42, true) == std::vector<std::int64_t> { ultima });
            expect (posicoes (eventos, 42, false) == std::vector<std::int64_t> { ultima + 1 });
            expect (posicoes (eventos, 49, true) == std::vector<std::int64_t> { acabaNaDivisa });
            expect (posicoes (eventos, 49, false) == std::vector<std::int64_t> { 10 * bloco });
        }
    }

    void testarTrocaEnquantoToca()
    {
        beginTest ("trocar as notas tocando nao perde nem duplica note-off");

        Sequenciador s;
        s.trocarNotas (lista ({ { 0, 10000, 36, 100 }, { 500, 20000, 38, 100 }, { 12000, 4000, 36, 100 } }));
        auto eventos = tocar (s, 0, 4096, 256);

        // A nova lista nao tem o bumbo que esta soando e toca a caixa de novo antes de ela acabar.
        s.trocarNotas (lista ({ { 5000, 100, 42, 100 }, { 9000, 3000, 38, 100 } }));
        const auto depois = tocar (s, 4096, 40192, 256);
        eventos.insert (eventos.end(), depois.begin(), depois.end());

        expect (cadaNoteOnTemSeuNoteOff (eventos));
        expect (posicoes (eventos, 36, false) == std::vector<std::int64_t> { 10000 });
        expect (posicoes (eventos, 38, true) == std::vector<std::int64_t> { 500, 9000 });
        expect (posicoes (eventos, 38, false) == std::vector<std::int64_t> { 9000, 12000 });
        expect (posicoes (eventos, 42, true) == std::vector<std::int64_t> { 5000 });
    }

    void testarPuloEParada()
    {
        beginTest ("pular de posicao solta o que esta soando");

        Sequenciador s;
        s.trocarNotas (lista ({ { 0, 100000, 36, 100 } }));

        auto eventos = tocar (s, 0, 256, 256);
        const auto depois = tocar (s, 50000, 50256, 256);
        eventos.insert (eventos.end(), depois.begin(), depois.end());

        expect (cadaNoteOnTemSeuNoteOff (eventos));
        expect (posicoes (eventos, 36, false) == std::vector<std::int64_t> { 50000 });

        beginTest ("parar solta tudo no comeco do bloco, uma vez so");

        s.trocarNotas (lista ({ { 100000, 50000, 36, 100 }, { 100000, 50000, 38, 100 } }));
        eventos = tocar (s, 100000, 100512, 256);

        juce::MidiBuffer buffer;
        Sequenciador::reservar (buffer);
        s.parar (buffer);
        expectEquals (buffer.getNumEvents(), 2);
        guardar (buffer, 100512, eventos);
        expect (cadaNoteOnTemSeuNoteOff (eventos));

        buffer.clear();
        s.parar (buffer);
        expectEquals (buffer.getNumEvents(), 0);
    }

    void testarCiclo()
    {
        beginTest ("repete a cada ciclo, inclusive a nota que passa da volta");

        Sequenciador s;
        s.trocarNotas (lista ({ { 10, 20, 36, 100 }, { 990, 50, 38, 100 }, { 1500, 10, 42, 100 } }), 1000);
        const auto eventos = tocar (s, 0, 441 * 8, 441); // 3528 amostras

        expect (posicoes (eventos, 36, true) == std::vector<std::int64_t> { 10, 1010, 2010, 3010 });
        expect (posicoes (eventos, 36, false) == std::vector<std::int64_t> { 30, 1030, 2030, 3030 });
        expect (posicoes (eventos, 38, true) == std::vector<std::int64_t> { 990, 1990, 2990 });
        expect (posicoes (eventos, 38, false) == std::vector<std::int64_t> { 1040, 2040, 3040 });
        expect (posicoes (eventos, 42, true).empty()); // fora do ciclo

        beginTest ("ciclo menor que o bloco");

        Sequenciador curto;
        curto.trocarNotas (lista ({ { 0, 10, 36, 100 } }), 100);
        const auto repetidos = tocar (curto, 0, 512, 512);
        expect (posicoes (repetidos, 36, true) == std::vector<std::int64_t> { 0, 100, 200, 300, 400, 500 });
    }

    void testarLimiteDeEventos()
    {
        beginTest ("no maximo 512 eventos por bloco e sem alocar");

        std::vector<Nota> muitas;

        for (int i = 0; i < 1000; ++i)
            muitas.push_back ({ i / 4, 100000, (std::uint8_t) (i % 128), 100 });

        Sequenciador s;
        s.trocarNotas (std::make_unique<std::vector<Nota>> (muitas));

        juce::MidiBuffer buffer;
        Sequenciador::reservar (buffer);
        const auto* memoria = buffer.data.begin();

        s.bloco (0, 512, buffer);
        expect (buffer.getNumEvents() <= Sequenciador::maxEventosPorBloco);

        s.parar (buffer); // os note-offs do mesmo bloco tambem cabem
        expect (buffer.data.begin() == memoria);

        beginTest ("no limite, nenhuma nota fica presa");

        Sequenciador t;
        t.trocarNotas (std::make_unique<std::vector<Nota>> (muitas));
        auto eventos = tocar (t, 0, 512, 512);
        buffer.clear();
        t.parar (buffer);
        guardar (buffer, 512, eventos);
        expect (cadaNoteOnTemSeuNoteOff (eventos));
    }

    void testarOrdem()
    {
        beginTest ("parar depois de bloco, no mesmo buffer, nao passa na frente do note-on");

        Sequenciador p;
        p.trocarNotas (lista ({ { 100, 10000, 36, 100 } }));
        juce::MidiBuffer buffer;
        Sequenciador::reservar (buffer);
        p.bloco (0, 512, buffer);
        p.parar (buffer);

        std::vector<Evento> noBuffer;
        guardar (buffer, 0, noBuffer);
        expectEquals ((int) noBuffer.size(), 2);
        expect (cadaNoteOnTemSeuNoteOff (noBuffer));
        expectEquals (noBuffer.back().onde, (std::int64_t) 100);

        beginTest ("notas fora de ordem sao ordenadas ao trocar");

        Sequenciador s;
        s.trocarNotas (lista ({ { 400, 10, 38, 100 }, { 100, 10, 36, 100 } }));
        const auto eventos = tocar (s, 0, 512, 512);

        expectEquals ((int) eventos.size(), 4);
        expectEquals (eventos.front().numero, 36);
    }
};

TesteSequenciador testeSequenciador;
} // namespace
