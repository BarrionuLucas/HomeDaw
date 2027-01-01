// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Gravador.h"
#include "placa/Placa.h"
#include "placa/PlacaFalsa.h"

#include <atomic>
#include <vector>

namespace
{
using namespace homedaw;

/** Toca um estalo no primeiro bloco, anota quando ele volta e grava a entrada. */
struct Cliente final : public juce::AudioIODeviceCallback
{
    std::atomic<std::int64_t> recebidas { 0 };
    std::atomic<std::int64_t> voltouEm { -1 };
    std::atomic<int> comecos { 0 };
    Gravador* gravador = nullptr;

    void audioDeviceAboutToStart (juce::AudioIODevice*) override { ++comecos; }
    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const* entradas, int numEntradas,
                                           float* const* saidas, int numSaidas, int amostras,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        const auto antes = recebidas.load();

        for (int c = 0; c < numSaidas; ++c)
            juce::FloatVectorOperations::clear (saidas[c], amostras);

        if (antes == 0)
            for (int c = 0; c < numSaidas; ++c)
                saidas[c][0] = 1.0f;

        for (int i = 0; i < amostras && numEntradas > 0; ++i)
            if (voltouEm.load() < 0 && entradas[0][i] > 0.5f)
                voltouEm = antes + i;

        if (gravador != nullptr)
            gravador->escrever (entradas, amostras);

        recebidas = antes + amostras;
    }
};

struct Avisos final : public Placa::Avisos
{
    int sumiu = 0, voltou = 0;
    juce::String nome, motivo;
    Gravador* gravador = nullptr;
    ResultadoDaGravacao gravacao;

    void placaSumiu (const juce::String& n, const juce::String& m) override
    {
        ++sumiu;
        nome = n;
        motivo = m;

        if (gravador != nullptr)
            gravacao = gravador->terminar();
    }

    void placaVoltou (const juce::String&) override { ++voltou; }
};

/** Como um aparelho some de verdade no Windows: cada jeito deixa um sinal diferente. */
enum class Sumico { comErro, calada, foraDaLista };

std::unique_ptr<TipoFalso> tipo (const juce::String& nome, std::initializer_list<AparelhoFalso> aparelhos,
                                 bool separados = false)
{
    auto t = std::make_unique<TipoFalso> (nome, separados);

    for (const auto& a : aparelhos)
        t->acrescentar (a);

    return t;
}

AparelhoFalso aparelho (const juce::String& saida, const juce::String& entrada)
{
    AparelhoFalso a;
    a.saida = saida;
    a.entrada = entrada;
    return a;
}

struct TestePlaca final : public juce::UnitTest
{
    TestePlaca() : juce::UnitTest ("Placa", "placa") {}

    void runTest() override
    {
        testarLista();
        testarEscada();
        testarTaxaEBloco();
        testarSomEVolta();
        testarNumerosNosNomes();
        testarDriverQueNaoInicia();
        testarEntradaPedida();
        testarBlocoRecusado();
        testarPlacaQueSome (Sumico::comErro);
        testarPlacaQueSome (Sumico::calada);
        testarPlacaQueSome (Sumico::foraDaLista);
        testarRitmoErrado (100, "a placa entregou menos da metade do som", 2200);
        testarRitmoErrado (0, "a placa disparou e mandou som demais", 200);
        testarDriverQueReinicia();
        testarReinicioLogoDepoisDeAbrir();
        testarLeituraQueFalha();
        testarAparelhoQueSaiuAntes();
        testarAbrirCedoDemais();
        testarOutraPorta();
        testarAsioSemCabo ("Placa", "Placa", "Placa");
        testarAsioSemCabo ("Driver do fabricante", "Alto-falantes (Interface)", "Microfone (Interface)");
        testarSoNoAsio();
    }

    /** Uma placa so, num tipo so, aberta pelo nome "Placa". */
    struct Bancada
    {
        TipoFalso* controle = nullptr;
        Avisos avisos;
        Cliente cliente;
        std::unique_ptr<Placa> placa;

        explicit Bancada (AparelhoFalso a = aparelho ("Placa", "Placa"),
                          Placa::Prazos prazos = { 2000, Placa::entreConferencias })
        {
            auto falso = tipo ("falsa", { a });
            controle = falso.get();
            std::vector<TipoNoCaminho> tipos;
            tipos.push_back ({ Caminho::compartilhado, std::move (falso) });
            placa = std::make_unique<Placa> (std::move (tipos), avisos, prazos);
        }

        juce::Result abrir()
        {
            Pedido pedido;
            pedido.nome = "Placa";
            return placa->abrir (pedido, cliente);
        }
    };

    void testarNumerosNosNomes()
    {
        beginTest ("os numeros que o Windows e o JUCE poem nos nomes nao atrapalham");

        expectEquals (nomeSemNumeros ("Microfone (2- Fast Track) (2)"), juce::String ("Microfone (Fast Track)"));
        expectEquals (nomeSemNumeros ("3- Fast Track"), juce::String ("Fast Track"));
        expectEquals (nomeSemNumeros ("Alto-falantes (Fast Track)"), juce::String ("Alto-falantes (Fast Track)"));

        const auto outraPorta = aparelho ("Alto-falantes (2- Fast Track)", "Microfone (2- Fast Track)");
        const auto copia = aparelho ("Alto-falantes (Fast Track) (2)", "Microfone (Fast Track) (2)");
        const auto asio4all = aparelho ("ASIO4ALL v2", "ASIO4ALL v2");

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, tipo ("ASIO", { asio4all }) });
        tipos.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { outraPorta, copia }, true) });
        tipos.push_back ({ Caminho::compartilhado, tipo ("compartilhado", { outraPorta, copia }, true) });

        const auto placas = listarPlacas (tipos);
        expectEquals ((int) placas.size(), 3);

        if (placas.size() != 3)
            return;

        expectEquals (placas[0].nome, juce::String ("Fast Track"));
        expectEquals ((int) placas[0].caminhos.size(), 2);
        expectEquals (placas[0].caminhos[0].entrada, juce::String ("Microfone (2- Fast Track)"));
        expectEquals (placas[1].nome, juce::String ("Alto-falantes (Fast Track) (2)"));
        expectEquals (placas[1].caminhos[0].entrada, juce::String ("Microfone (Fast Track) (2)"));
        expectEquals (placas[2].nome, juce::String ("ASIO4ALL v2"));
    }

    void testarDriverQueNaoInicia()
    {
        beginTest ("o driver ASIO que nao inicia guarda o motivo e nao fala em taxa");

        auto asio = aparelho ("Placa", "Placa");
        asio.naoInicia = "o aparelho esta desligado";

        Avisos avisos;
        Cliente cliente;
        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, tipo ("ASIO", { asio }) });
        Placa placa (std::move (tipos), avisos);

        Pedido pedido;
        pedido.nome = "Placa";
        expectEquals (placa.abrir (pedido, cliente).getErrorMessage(), juce::String ("placa_ocupada"));
        expectEquals ((int) placa.tentativas().size(), 1);

        if (placa.tentativas().size() == 1)
            expectEquals (placa.tentativas()[0].motivo, juce::String ("o aparelho esta desligado"));
    }

    void testarEntradaPedida()
    {
        beginTest ("so abre por um caminho que tenha a entrada pedida");

        const auto asio = aparelho ("Fast Track ASIO", "Fast Track ASIO");
        const auto placaWindows = aparelho ("Alto-falantes (Fast Track)", "Microfone (Fast Track)");
        const auto webcam = aparelho ({}, "Microfone (Webcam)");

        Avisos avisos;
        Cliente cliente;
        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, tipo ("ASIO", { asio }) });
        tipos.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { placaWindows, webcam }, true) });
        Placa placa (std::move (tipos), avisos);

        Pedido pedido;
        pedido.nome = "Fast Track";
        pedido.nomeEntrada = "Microfone (Webcam)";
        expect (placa.abrir (pedido, cliente).wasOk());
        expect (placa.aberta().has_value() && placa.aberta()->caminho == Caminho::exclusivo);
        expect (placa.tentativas().size() == 2
                && placa.tentativas()[0].motivo.startsWith (juce::String::fromUTF8 ("não tem a entrada")));

        // A entrada da propria placa vale em qualquer caminho.
        pedido.nomeEntrada = "Microfone (Fast Track)";
        expect (placa.abrir (pedido, cliente).wasOk());
        expect (placa.aberta().has_value() && placa.aberta()->caminho == Caminho::asio);

        pedido.nomeEntrada = "Microfone que nao existe";
        expectEquals (placa.abrir (pedido, cliente).getErrorMessage(), juce::String ("placa_nao_achada"));

        beginTest ("recusar um caminho pela entrada nao esconde que o problema era a taxa");

        auto de44100 = placaWindows;
        de44100.taxas = { 44100.0 };
        std::vector<TipoNoCaminho> outros;
        outros.push_back ({ Caminho::asio, tipo ("ASIO", { asio }) });
        outros.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { de44100, webcam }, true) });
        Placa outra (std::move (outros), avisos);
        pedido.nomeEntrada = "Microfone (Webcam)";
        expectEquals (outra.abrir (pedido, cliente).getErrorMessage(), juce::String ("taxa_indisponivel"));
    }

    void testarBlocoRecusado()
    {
        beginTest ("no exclusivo, um bloco recusado faz tentar o seguinte");

        auto a = aparelho ("Placa", "Placa");
        a.blocosRecusados = { 256 };

        Avisos avisos;
        Cliente cliente;
        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { a }) });
        Placa placa (std::move (tipos), avisos);

        Pedido pedido;
        pedido.nome = "Placa";
        expect (placa.abrir (pedido, cliente).wasOk());
        expectEquals (placa.aberta()->bloco, 512);
        expect (placa.tentativas().size() == 1 && placa.tentativas()[0].motivo.isEmpty());
    }

    void testarRitmoErrado (int intervalo, const juce::String& motivo, int espera)
    {
        beginTest (motivo);

        Bancada b;
        expect (b.abrir().wasOk());
        b.controle->mudarRitmo ("Placa", intervalo);
        juce::Thread::sleep (espera);
        b.placa->vigiar (juce::Time::getMillisecondCounter());

        expectEquals (b.avisos.sumiu, 1);
        expectEquals (b.avisos.motivo, motivo);
        expect (b.cliente.recebidas.load() < 3 * 48000, juce::String (b.cliente.recebidas.load()));
    }

    void testarAbrirCedoDemais()
    {
        beginTest ("tentar abrir antes de a placa voltar nao cancela a procura");

        Bancada b;
        expect (b.abrir().wasOk());
        b.controle->sumir ("Placa", true);
        juce::Thread::sleep (50);

        const auto agora = juce::Time::getMillisecondCounter();
        b.placa->vigiar (agora);
        expectEquals (b.avisos.sumiu, 1);
        expectEquals (b.abrir().getErrorMessage(), juce::String ("placa_nao_achada"));

        b.controle->voltar ("Placa");
        b.placa->vigiar (agora + 3000);
        expectEquals (b.avisos.voltou, 1);
    }

    void testarOutraPorta()
    {
        beginTest ("religada em outra porta, com outro numero no nome, tambem volta");

        const auto antes = aparelho ("Alto-falantes (Fast Track)", "Microfone (Fast Track)");
        const auto depois = aparelho ("Alto-falantes (2- Fast Track)", "Microfone (2- Fast Track)");

        auto falso = tipo ("compartilhado", { antes, depois }, true);
        auto* controle = falso.get();
        controle->sumir (depois.saida, false);

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::compartilhado, std::move (falso) });

        Avisos avisos;
        Cliente cliente;
        Placa placa (std::move (tipos), avisos);
        Pedido pedido;
        pedido.nome = "Fast Track";
        expect (placa.abrir (pedido, cliente).wasOk());

        juce::Thread::sleep (50);
        controle->sumir (antes.saida, true);
        juce::Thread::sleep (50);

        const auto agora = juce::Time::getMillisecondCounter();
        placa.vigiar (agora);
        placa.vigiar (agora + 3000);
        expectEquals (avisos.sumiu, 1);
        expectEquals (avisos.voltou, 0);

        controle->voltar (depois.saida);
        placa.vigiar (agora + 6000);
        expectEquals (avisos.voltou, 1);
    }

    /** O driver ASIO cujo nome nada tem a ver com os do Windows. */
    void testarSoNoAsio()
    {
        for (const auto religouCedo : { true, false })
        {
            beginTest (religouCedo ? "so no ASIO: religar antes da primeira procura tambem avisa"
                                   : "so no ASIO: um aparelho novo no Windows nao conta como volta");

            auto doAsio = aparelho ("Driver do fabricante", "Driver do fabricante");
            doAsio.ficaNaLista = true;
            auto asio = tipo ("ASIO", { doAsio });
            auto windows = tipo ("compartilhado", { aparelho ("Alto-falantes (Interface)", "Microfone (Interface)"),
                                                    aparelho ("Alto-falantes (HDMI)", {}) }, true);
            auto* controleAsio = asio.get();
            auto* controleWindows = windows.get();
            controleWindows->sumir ("Alto-falantes (HDMI)", false);

            std::vector<TipoNoCaminho> tipos;
            tipos.push_back ({ Caminho::asio, std::move (asio) });
            tipos.push_back ({ Caminho::compartilhado, std::move (windows) });

            Avisos avisos;
            Cliente cliente;
            Placa placa (std::move (tipos), avisos);
            Pedido pedido;
            pedido.nome = "Driver do fabricante";
            expect (placa.abrir (pedido, cliente).wasOk());

            juce::Thread::sleep (50);
            controleAsio->sumir (pedido.nome, true);

            if (religouCedo)
                controleWindows->sumir ("Alto-falantes (Interface)", false);

            juce::Thread::sleep (50);
            const auto agora = juce::Time::getMillisecondCounter();
            placa.vigiar (agora);
            expectEquals (avisos.sumiu, 1);

            if (religouCedo)
                controleWindows->voltar ("Alto-falantes (Interface)");
            else
                controleWindows->voltar ("Alto-falantes (HDMI)");

            placa.vigiar (agora + 3000);
            placa.vigiar (agora + 6000);
            expectEquals (avisos.voltou, religouCedo ? 1 : 0);
        }
    }

    /** O driver ASIO continua na lista com o cabo fora; nao pode contar como volta. */
    void testarAsioSemCabo (const juce::String& nomeAsio, const juce::String& saida, const juce::String& entrada)
    {
        beginTest ("ASIO sem cabo ainda na lista: so volta quando o Windows ve (" + nomeAsio + ")");

        auto doAsio = aparelho (nomeAsio, nomeAsio);
        doAsio.ficaNaLista = true;
        auto asio = tipo ("ASIO", { doAsio });
        auto windows = tipo ("compartilhado", { aparelho (saida, entrada) }, true);
        auto* controleAsio = asio.get();
        auto* controleWindows = windows.get();

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, std::move (asio) });
        tipos.push_back ({ Caminho::compartilhado, std::move (windows) });

        Avisos avisos;
        Cliente cliente;
        Placa placa (std::move (tipos), avisos);
        Pedido pedido;
        pedido.nome = nomeAsio;
        expect (placa.abrir (pedido, cliente).wasOk());
        expect (placa.aberta().has_value() && placa.aberta()->caminho == Caminho::asio);

        juce::Thread::sleep (50);
        controleAsio->sumir (nomeAsio, true);
        controleWindows->sumir (saida, false);
        juce::Thread::sleep (50);

        const auto agora = juce::Time::getMillisecondCounter();
        placa.vigiar (agora);
        expectEquals (avisos.sumiu, 1);
        placa.vigiar (agora + 3000);
        placa.vigiar (agora + 6000);
        expectEquals (avisos.voltou, 0);

        controleAsio->voltar (nomeAsio);
        controleWindows->voltar (saida);
        placa.vigiar (agora + 9000);
        expectEquals (avisos.voltou, 1);
    }

    void testarReinicioLogoDepoisDeAbrir()
    {
        beginTest ("o driver reinicia logo depois de abrir: a placa segue aberta");

        Bancada b;
        expect (b.abrir().wasOk());
        const auto abriu = juce::Time::getMillisecondCounter();
        expect (! b.placa->acomodada (abriu));
        expect (b.placa->acomodada (abriu + 2500));

        juce::Thread::sleep (50);
        b.controle->reiniciar ("Placa", 48000.0);
        juce::Thread::sleep (50);
        const auto depoisDoReinicio = b.cliente.recebidas.load();
        juce::Thread::sleep (100);
        b.placa->vigiar (juce::Time::getMillisecondCounter());

        expectEquals (b.avisos.sumiu, 0);
        expectEquals (b.cliente.comecos.load(), 2);
        expect (b.cliente.recebidas.load() > depoisDoReinicio);
        expect (b.placa->aberta().has_value());
    }

    void testarLeituraQueFalha()
    {
        beginTest ("uma olhada sem a placa na lista nao basta para dar por perdida");

        Bancada b (aparelho ("Placa", "Placa"), { 2000, 30 });
        expect (b.abrir().wasOk());

        b.controle->esconder ("Placa");
        juce::Thread::sleep (40);
        b.placa->vigiar (juce::Time::getMillisecondCounter());
        b.controle->voltar ("Placa");
        juce::Thread::sleep (40);
        b.placa->vigiar (juce::Time::getMillisecondCounter());
        b.controle->esconder ("Placa");
        juce::Thread::sleep (40);
        b.placa->vigiar (juce::Time::getMillisecondCounter());

        expectEquals (b.avisos.sumiu, 0);
    }

    /** So no ASIO, um fone tirado bem antes da queda nao e a placa voltando. */
    void testarAparelhoQueSaiuAntes()
    {
        beginTest ("so no ASIO: o que saiu muito antes da queda nao conta como volta");

        auto doAsio = aparelho ("Driver do fabricante", "Driver do fabricante");
        doAsio.ficaNaLista = true;
        auto asio = tipo ("ASIO", { doAsio });
        auto windows = tipo ("compartilhado", { aparelho ("Alto-falantes (Interface)", "Microfone (Interface)"),
                                                aparelho ("Fones (USB)", {}) }, true);
        auto* controleAsio = asio.get();
        auto* controleWindows = windows.get();

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, std::move (asio) });
        tipos.push_back ({ Caminho::compartilhado, std::move (windows) });

        Avisos avisos;
        Cliente cliente;
        Placa placa (std::move (tipos), avisos, { 2000, 30 });
        Pedido pedido;
        pedido.nome = "Driver do fabricante";
        expect (placa.abrir (pedido, cliente).wasOk());

        controleWindows->sumir ("Fones (USB)", false);

        for (int i = 0; i < 6; ++i)
        {
            juce::Thread::sleep (40);
            placa.vigiar (juce::Time::getMillisecondCounter());
        }

        expectEquals (avisos.sumiu, 0);
        controleAsio->sumir (pedido.nome, true);
        controleWindows->sumir ("Alto-falantes (Interface)", false);
        juce::Thread::sleep (50);
        const auto agora = juce::Time::getMillisecondCounter();
        placa.vigiar (agora);
        expectEquals (avisos.sumiu, 1);

        controleWindows->voltar ("Fones (USB)");
        placa.vigiar (agora + 3000);
        expectEquals (avisos.voltou, 0);

        controleWindows->voltar ("Alto-falantes (Interface)");
        placa.vigiar (agora + 6000);
        expectEquals (avisos.voltou, 1);
    }

    void testarDriverQueReinicia()
    {
        beginTest ("o driver reinicia sozinho: o take acaba ali e a placa fecha");

        // Sem prazo de acomodacao, todo reinicio ja conta.
        Bancada b (aparelho ("Placa", "Placa"), { 0, Placa::entreConferencias });
        expect (b.abrir().wasOk());

        juce::Thread::sleep (100);
        b.controle->reiniciar ("Placa", 48000.0);
        juce::Thread::sleep (50);
        const auto ateAParada = b.cliente.recebidas.load();
        juce::Thread::sleep (100);

        // Depois do buraco, nada mais chega ao cliente.
        expect (ateAParada > 0);
        expectEquals (b.cliente.recebidas.load(), ateAParada);
        expectEquals (b.cliente.comecos.load(), 1);

        b.placa->vigiar (juce::Time::getMillisecondCounter());
        expectEquals (b.avisos.sumiu, 1);
        expectEquals (b.avisos.motivo, juce::String ("o driver reiniciou a placa"));
        expect (! b.placa->aberta().has_value());

        beginTest ("reiniciou em outra taxa: fecha e diz por que");

        expect (b.abrir().wasOk());
        b.controle->reiniciar ("Placa", 44100.0);
        juce::Thread::sleep (50);
        b.placa->vigiar (juce::Time::getMillisecondCounter());
        expectEquals (b.avisos.sumiu, 2);
        expectEquals (b.avisos.motivo, juce::String ("a placa saiu de 48000 Hz"));
    }

    void testarLista()
    {
        beginTest ("junta os nomes do mesmo aparelho em cada caminho");

        const auto asio = aparelho ("M-Audio Fast Track ASIO", "M-Audio Fast Track ASIO");
        const auto wasapi = aparelho ("Alto-falantes (Fast Track)", "Microfone (Fast Track)");
        const auto hdmi = aparelho ("Alto-falantes (HDMI)", {});
        const auto webcam = aparelho ({}, "Microfone (Webcam)");

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, tipo ("ASIO", { asio }) });
        tipos.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { wasapi, hdmi, webcam }, true) });
        tipos.push_back ({ Caminho::compartilhado, tipo ("compartilhado", { wasapi, hdmi, webcam }, true) });

        const auto placas = listarPlacas (tipos);
        expectEquals ((int) placas.size(), 3);

        if (placas.size() != 3)
            return;

        expectEquals (placas[0].nome, juce::String ("Fast Track"));
        expectEquals ((int) placas[0].caminhos.size(), 3);
        expect (placas[0].caminhos[0].caminho == Caminho::asio);
        expect (placas[0].caminhos[1].caminho == Caminho::exclusivo);
        expectEquals (placas[0].caminhos[1].entrada, juce::String ("Microfone (Fast Track)"));
        expectEquals (placas[1].nome, juce::String ("Alto-falantes (HDMI)"));
        expectEquals ((int) placas[1].caminhos.size(), 2);
        expectEquals (placas[2].nome, juce::String ("Microfone (Webcam)"));
    }

    static std::vector<TipoNoCaminho> escada (AparelhoFalso asio, AparelhoFalso exclusivo)
    {
        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::asio, tipo ("ASIO", { asio }) });
        tipos.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { exclusivo }) });
        tipos.push_back ({ Caminho::compartilhado, tipo ("compartilhado", { exclusivo }) });
        return tipos;
    }

    void testarEscada()
    {
        beginTest ("ASIO recusa, o exclusivo abre e o motivo fica guardado");

        auto asio = aparelho ("Placa", "Placa");
        asio.erroAoAbrir = "o driver esta ocupado";

        Avisos avisos;
        Cliente cliente;
        Placa placa (escada (asio, aparelho ("Placa", "Placa")), avisos);

        Pedido pedido;
        pedido.nome = "Placa";
        expect (placa.abrir (pedido, cliente).wasOk());
        expect (placa.aberta().has_value() && placa.aberta()->caminho == Caminho::exclusivo);
        expectEquals ((int) placa.tentativas().size(), 2);
        expect (placa.tentativas()[0].caminho == Caminho::asio);
        expectEquals (placa.tentativas()[0].motivo, juce::String ("o driver esta ocupado"));
        expect (placa.tentativas()[1].motivo.isEmpty());

        beginTest ("so o caminho pedido");
        pedido.caminho = Caminho::asio;
        const auto r = placa.abrir (pedido, cliente);
        expectEquals (r.getErrorMessage(), juce::String ("placa_ocupada"));
        expectEquals ((int) placa.tentativas().size(), 1);
        expect (! placa.aberta().has_value());

        beginTest ("nome que nao existe");
        pedido.nome = "Outra";
        pedido.caminho.reset();
        expectEquals (placa.abrir (pedido, cliente).getErrorMessage(), juce::String ("placa_nao_achada"));
    }

    void testarTaxaEBloco()
    {
        beginTest ("placa so de 44100: erro com as taxas");

        auto so44 = aparelho ("Placa", "Placa");
        so44.taxas = { 44100.0 };

        Avisos avisos;
        Cliente cliente;
        std::vector<TipoNoCaminho> semConversao; // no compartilhado o Windows converte a taxa
        semConversao.push_back ({ Caminho::asio, tipo ("ASIO", { so44 }) });
        semConversao.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { so44 }) });
        Placa placa (std::move (semConversao), avisos);
        Pedido pedido;
        pedido.nome = "Placa";

        expectEquals (placa.abrir (pedido, cliente).getErrorMessage(), juce::String ("taxa_indisponivel"));
        expectEquals ((int) placa.tentativas().size(), 2);
        expect (placa.tentativas()[0].motivo.contains ("44100"));

        for (const auto& t : placa.tentativas())
            expect (t.motivo.startsWith (juce::String::fromUTF8 ("não oferece 48000 Hz")));

        expect (placa.tentativas()[1].motivo.contains (juce::String::fromUTF8 ("Reprodução e em Gravação")));

        beginTest ("o compartilhado que nao abre nao e por causa da taxa");

        auto ocupada = so44;
        ocupada.erroAoAbrir = "ocupada";
        std::vector<TipoNoCaminho> tres;
        tres.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { so44 }) });
        tres.push_back ({ Caminho::compartilhado, tipo ("compartilhado", { ocupada }) });
        Placa presa (std::move (tres), avisos);
        expectEquals (presa.abrir (pedido, cliente).getErrorMessage(), juce::String ("placa_ocupada"));
        expectEquals ((int) presa.tentativas().size(), 2);
        expect (presa.tentativas()[1].motivo.startsWith ("ocupada"));
        expect (presa.tentativas()[1].motivo.contains ("microfone"));

        beginTest ("ASIO e exclusivo recusam a taxa e o compartilhado abre com a conversao");

        auto convertida = so44;
        convertida.taxasSemListar = { 48000.0 };
        std::vector<TipoNoCaminho> comoNoWindows;
        comoNoWindows.push_back ({ Caminho::asio, tipo ("ASIO", { so44 }) });
        comoNoWindows.push_back ({ Caminho::exclusivo, tipo ("exclusivo", { so44 }) });
        comoNoWindows.push_back ({ Caminho::compartilhado, tipo ("compartilhado", { convertida }) });
        Placa convertendo (std::move (comoNoWindows), avisos);
        expect (convertendo.abrir (pedido, cliente).wasOk());
        expect (convertendo.aberta().has_value() && convertendo.aberta()->caminho == Caminho::compartilhado);
        expectEquals ((int) convertendo.tentativas().size(), 3);
        expect (convertendo.tentativas()[2].motivo.isEmpty());

        beginTest ("no WASAPI, abre a 48000 mesmo sem a taxa na lista");

        auto semListar = so44;
        semListar.taxasSemListar = { 48000.0 };

        for (const auto caminho : { Caminho::exclusivo, Caminho::compartilhado })
        {
            std::vector<TipoNoCaminho> windows;
            windows.push_back ({ caminho, tipo ("WASAPI", { semListar }) });
            Placa wasapi (std::move (windows), avisos);
            expect (wasapi.abrir (pedido, cliente).wasOk());
            expect (wasapi.aberta().has_value() && wasapi.aberta()->caminho == caminho);
            expect (wasapi.aberta().has_value() && std::abs (wasapi.aberta()->taxa - taxaDoProjeto) < 1.0);
        }

        beginTest ("no ASIO a lista de taxas vale");

        std::vector<TipoNoCaminho> soAsio;
        soAsio.push_back ({ Caminho::asio, tipo ("ASIO", { semListar }) });
        Placa asio (std::move (soAsio), avisos);
        expectEquals (asio.abrir (pedido, cliente).getErrorMessage(), juce::String ("taxa_indisponivel"));

        beginTest ("pedido de 256 numa placa de 160, 480 e 960 abre com 480");

        auto blocos = aparelho ("Placa", "Placa");
        blocos.blocos = { 160, 480, 960 };
        Placa outra (escada (blocos, blocos), avisos);
        pedido.bloco = 256;
        expect (outra.abrir (pedido, cliente).wasOk());
        expectEquals (outra.aberta()->bloco, 480);

        expectEquals (escolherBloco ({ 64, 128 }, 256), 128);
        expectEquals (escolherBloco ({ 512, 256, 1024 }, 256), 256);
    }

    void testarSomEVolta()
    {
        beginTest ("o som passa e volta com o atraso da placa");

        auto a = aparelho ("Placa", "Placa");
        a.atraso = 1234;

        std::vector<TipoNoCaminho> tipos;
        tipos.push_back ({ Caminho::compartilhado, tipo ("falsa", { a }) });

        Avisos avisos;
        Cliente cliente;
        Placa placa (std::move (tipos), avisos);
        Pedido pedido;
        pedido.nome = "Placa";
        expect (placa.abrir (pedido, cliente).wasOk());
        expectEquals (placa.aberta()->latenciaEntrada + placa.aberta()->latenciaSaida, 1234);

        juce::Thread::sleep (200);
        placa.vigiar (juce::Time::getMillisecondCounter());
        expectEquals (avisos.sumiu, 0);
        placa.fechar();
        expectEquals (cliente.voltouEm.load(), (std::int64_t) 1234);
        expect (! placa.aberta().has_value());
    }

    void testarPlacaQueSome (Sumico como)
    {
        const juce::String sinal = como == Sumico::comErro ? "a placa deu erro"
                                   : como == Sumico::calada ? "a placa ficou 2 s sem responder"
                                                            : "o Windows deixou de ver a placa";
        beginTest ("a placa some no meio da gravacao: " + sinal);

        auto a = aparelho ("Placa", "Placa");
        a.ficaNaLista = como != Sumico::foraDaLista;

        const juce::TemporaryFile temporario (".wav");
        temporario.getFile().deleteFile();

        Gravador gravador;
        expect (gravador.comecar (temporario.getFile(), 1).wasOk());

        Bancada b (a, { 2000, 30 });
        b.avisos.gravador = &gravador;
        b.cliente.gravador = &gravador;
        auto* controle = b.controle;
        auto& avisos = b.avisos;
        auto& cliente = b.cliente;
        auto& placa = *b.placa;
        expect (b.abrir().wasOk());

        juce::Thread::sleep (200);

        if (como == Sumico::foraDaLista)
            controle->esconder ("Placa");
        else
            controle->sumir ("Placa", como == Sumico::comErro);

        juce::Thread::sleep (50);

        // Fora da lista, sao precisas duas olhadas.
        if (como == Sumico::foraDaLista)
        {
            placa.vigiar (juce::Time::getMillisecondCounter());
            juce::Thread::sleep (40);
        }

        // Calada, so o relogio revela; o teste o adianta em vez de esperar 2 s.
        const auto agora = juce::Time::getMillisecondCounter() + (como == Sumico::calada ? 2500u : 0u);
        placa.vigiar (agora);
        placa.vigiar (agora + 100);

        expectEquals (avisos.sumiu, 1);
        expectEquals (avisos.nome, juce::String ("Placa"));
        expectEquals (avisos.motivo, sinal);
        expect (! placa.aberta().has_value());
        expect (cliente.recebidas.load() > 0);
        expectEquals (avisos.gravacao.amostras, cliente.recebidas.load());

        beginTest ("avisa quando ela volta, sem reabrir sozinha");

        // Calada, o nome nunca saiu da lista: volta a ser anunciada na primeira procura.
        if (como == Sumico::calada || como == Sumico::comErro)
            controle->esconder ("Placa");

        placa.vigiar (agora + 3000);
        expectEquals (avisos.voltou, 0);
        controle->voltar ("Placa");
        placa.vigiar (agora + 6000);
        placa.vigiar (agora + 9000);
        expectEquals (avisos.voltou, 1);
        expectEquals (avisos.sumiu, 1);
        expect (! placa.aberta().has_value());
    }
};

TestePlaca testePlaca;
} // namespace
