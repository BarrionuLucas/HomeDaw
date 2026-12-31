// SPDX-License-Identifier: AGPL-3.0-only
// O relatorio com dados falsos confere com o arquivo de exemplo, e o veredito segue a regra.

#include "nucleo/Relatorio.h"

namespace
{
using namespace homedaw;

/** Hora local, para o texto sair igual em qualquer fuso. */
juce::Time hora (int h, int m)
{
    return { 2026, 11, 31, h, m };
}

DadosDoRelatorio exemplo()
{
    DadosDoRelatorio d;
    d.quando = hora (19, 30);
    d.sonda = "0.1.0";
    d.juce = "JUCE v9.0.7";
    d.sistema = "Windows 11 64 bits";
    d.processador = "Processador de Exemplo";
    d.nucleos = 6;
    d.memoriaEmMb = 16300;

    d.placa = "M-Audio Fast Track";
    d.caminho = "exclusivo";
    d.taxa = 48000;
    d.bloco = 256;
    d.bits = 24;
    d.latenciaInformada = 720;
    d.taxas = { 44100.0, 48000.0 };
    d.blocos = { 128, 256, 512 };
    d.tentativas = { { "asio", "ASIO4ALL", juce::String::fromUTF8 ("a placa não oferece 48000 Hz") },
                     { "exclusivo", "Microfone (Fast Track)", {} } };

    d.plugin = "Kontakt 8";
    d.versaoDoPlugin = "8.1.0";
    d.saidasDoPlugin = 16;
    d.historico.janelas["Kontakt 8"] = 11;

    d.historico.acrescentar (RegistroDeMedida { hora (19, 12), d.placa, "exclusivo", 256,
                                                { 702, 703, 702, 704, 702 }, 702, 2 });
    d.historico.acrescentar (RegistroDeTeste { hora (19, 0), d.placa, "exclusivo", "kit simples",
                                               256, 600, 0, 0.21, 0.35, 0.90, {} });
    d.historico.acrescentar (RegistroDeTeste { hora (19, 14), d.placa, "exclusivo", "Kontakt 8",
                                               256, 600, 0, 1.10, 1.80, 2.45, {} });
    return d;
}

RegistroDeTeste novoTeste (const DadosDoRelatorio& d, const juce::String& instrumento, int segundos,
                           int falhas, const juce::String& motivo = {})
{
    return { hora (20, 0), d.placa, d.caminho, instrumento, d.bloco, segundos, falhas, 1.0, 2.0, 3.0, motivo };
}

struct TesteRelatorio final : public juce::UnitTest
{
    TesteRelatorio() : juce::UnitTest ("Relatorio", "relatorio") {}

    void runTest() override
    {
        testarTexto();
        testarSemDadosPessoais();
        testarVeredito();
        testarHistorico();
    }

    void conferir (const DadosDoRelatorio& d, Veredito esperado, const char* trecho)
    {
        const auto j = julgar (d);
        expect (j.veredito == esperado, "veredito errado: " + j.motivo);
        expect (j.motivo.contains (juce::String::fromUTF8 (trecho)), j.motivo);
    }

    void testarTexto()
    {
        beginTest ("o texto confere com o arquivo de exemplo");
        const auto esperado = juce::File (HOMEDAW_EXEMPLOS).getChildFile ("relatorio.txt")
                                  .loadFileAsString().replace ("\r\n", "\n");
        const auto obtido = textoDoRelatorio (exemplo());
        expect (esperado.isNotEmpty());
        expectEquals (obtido, esperado);
    }

    void testarSemDadosPessoais()
    {
        beginTest ("o nome do usuario e a pasta pessoal nao vao para o arquivo");
        auto d = exemplo();
        d.tentativas = { { "exclusivo", "Fone de Ana", "erro em C:\\Users\\Ana\\AppData\\driver.dll" },
                         { "compartilhado", "Banana", "erro em c:/users/ana/x" } };
        const auto texto = textoDoRelatorio (d, "C:\\Users\\Ana", "Ana");

        expect (! texto.containsIgnoreCase ("users"));
        expect (! texto.containsWholeWordIgnoreCase ("ana"));
        expect (texto.contains ("~\\AppData\\driver.dll"), texto);
        expect (texto.contains (juce::String::fromUTF8 ("Fone de usuário")), texto);
        expect (texto.contains ("(Banana)"), "uma palavra que contem o nome fica inteira");
    }

    void testarVeredito()
    {
        beginTest ("passou, ressalva, nao passou e incompleto");
        conferir (exemplo(), Veredito::passou, "exclusivo, 48 kHz");

        auto d = exemplo();
        d.historico.medidas.back().variacao = 47;
        conferir (d, Veredito::passou, "47");
        d.historico.medidas.back().variacao = 48;
        conferir (d, Veredito::ressalva, "variou 48 amostras");

        d = exemplo();
        d.historico.medidas.clear();
        conferir (d, Veredito::ressalva, "sem medir");

        d = exemplo();
        d.caminho = "compartilhado";
        d.historico.acrescentar (novoTeste (d, "kit simples", 600, 0));
        conferir (d, Veredito::ressalva, "compartilhado");

        d = exemplo();
        d.historico.acrescentar (novoTeste (d, "Kontakt 8", 600, 3));
        conferir (d, Veredito::naoPassou, "3 falha(s) no teste com Kontakt 8");
        d.historico.acrescentar (novoTeste (d, "Kontakt 8", 600, 0));
        conferir (d, Veredito::passou, "exclusivo"); // o teste mais novo e o que vale

        d = exemplo();
        d.historico.acrescentar (novoTeste (d, "kit simples", 40, 1, testeInterrompido));
        conferir (d, Veredito::naoPassou, "1 falha(s)");

        d = exemplo();
        d.historico.acrescentar (novoTeste (d, "kit simples", 40, 0, testeSemPlaca));
        conferir (d, Veredito::naoPassou, "a placa sumiu");

        d = exemplo();
        d.historico.testes.clear();
        conferir (d, Veredito::incompleto, "falta o teste");
        d.historico.acrescentar (novoTeste (d, "kit simples", 599, 0, testeInterrompido));
        conferir (d, Veredito::incompleto, "falta o teste");

        d = exemplo();
        d.bloco = 512; // os testes e a medida foram com 256
        conferir (d, Veredito::incompleto, "bloco");

        d = exemplo();
        d.caminho.clear();
        conferir (d, Veredito::naoPassou, "não abriu");
        expect (textoDoRelatorio (d).contains (juce::String::fromUTF8 ("NÃO PASSOU: a placa não abriu.")));
        d.tentativas.clear();
        conferir (d, Veredito::incompleto, "nenhuma placa");
    }

    void testarHistorico()
    {
        beginTest ("o historico volta do arquivo como foi salvo");
        const juce::TemporaryFile arquivo (".xml");
        auto d = exemplo();
        d.historico.acrescentar (novoTeste (d, juce::String::fromUTF8 ("Câmara <1>"), 12, 2, testeSemPlaca));
        expect (d.historico.salvar (arquivo.getFile()).wasOk());

        const auto lido = Historico::ler (arquivo.getFile());
        auto copia = d;
        copia.historico = lido;
        expectEquals (textoDoRelatorio (copia), textoDoRelatorio (d));
        expectEquals ((int) lido.testes.size(), 3);
        expectEquals ((int) lido.medidas.size(), 1);

        beginTest ("o historico guarda os 50 mais novos");
        Historico h;

        for (int i = 0; i < Historico::maximo + 5; ++i)
            h.acrescentar (novoTeste (d, juce::String (i), 600, 0));

        expectEquals ((int) h.testes.size(), Historico::maximo);
        expectEquals (h.testes.front().instrumento, juce::String ("5"));
        expect (Historico::ler (juce::File (HOMEDAW_EXEMPLOS).getChildFile ("nao-existe.xml")).testes.empty());
    }
};

TesteRelatorio testeRelatorio;
} // namespace
