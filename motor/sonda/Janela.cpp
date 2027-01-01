// SPDX-License-Identifier: AGPL-3.0-only

#include "sonda/Janela.h"

#include <cmath>
#include <utility>

namespace homedaw
{
namespace
{
juce::String u (const char* texto)
{
    return juce::String::fromUTF8 (texto);
}

juce::String minutos (std::uint32_t ms)
{
    const auto s = (int) (ms / 1000);
    return juce::String::formatted ("%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
}

/** A frase que a pessoa le para cada codigo de erro; o que nao for codigo passa direto. */
juce::String explicar (const juce::String& codigo)
{
    static const std::pair<const char*, const char*> frases[] = {
        { "placa_nao_achada", "a placa não foi achada" },
        { "placa_ocupada", "a placa está em uso ou não aceitou abrir" },
        { "taxa_indisponivel", "a placa não oferece 48000 Hz" },
        { "sinal_nao_achado", "o som não voltou: ligue a saída na entrada com um cabo" },
        { "sem_janela", "o plugin não tem janela" },
        { "plugin_faltando", "plugin faltando" },
        { "plugin_ocupado", "o plugin ainda está abrindo" },
        { "arquivo_existe", "o arquivo já existe" },
        { "nao_foi_possivel_criar", "não foi possível criar o arquivo" },
    };

    for (const auto& [chave, frase] : frases)
        if (codigo == chave)
            return u (frase);

    return codigo;
}

juce::String emMs (int amostras)
{
    return juce::String (amostras * 1000.0 / taxaDoProjeto, 1).replaceCharacter ('.', ',') + " ms";
}
} // namespace

void Medidor::definir (float pico)
{
    const auto db = juce::Decibels::gainToDecibels (pico, -60.0f);
    const auto novo = juce::jlimit (0.0f, 1.0f, 1.0f + db / 60.0f);
    const auto antes = nivel;
    const auto estavaNoTeto = teto > 0;
    nivel = juce::jmax (novo, nivel - 0.04f);
    teto = pico >= 0.999f ? 60 : juce::jmax (0, teto - 1); // 2 s a 30 por segundo

    if (std::abs (nivel - antes) > 0.001f || estavaNoTeto != (teto > 0))
        repaint();
}

void Medidor::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRect (area);
    g.setColour (teto > 0 ? juce::Colours::red : juce::Colours::limegreen.darker (0.3f));
    g.fillRect (area.withWidth (area.getWidth() * nivel));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (area.getHeight()));
    g.drawText (nome, getLocalBounds().withTrimmedLeft (4), juce::Justification::centredLeft, false);
}

/** Examina os plugins fora da thread principal, um por vez. */
class Janela::Busca final : public juce::Thread
{
public:
    Busca (Janela& dona, ListaDePlugins atual, bool tentarDeNovoOsQueFalharam)
        : juce::Thread ("procura de plugins"), janela (&dona), lista (std::move (atual)),
          tentarDeNovo (tentarDeNovoOsQueFalharam)
    {
    }

    ~Busca() override
    {
        stopThread (10000); // o examinar para assim que ve o pedido
    }

    void run() override
    {
        const auto procura = Procura::peloProprioPrograma();
        const auto arquivos = Procura::arquivosVst3 (Procura::pastasPadrao());

        for (int i = 0; i < arquivos.size() && ! threadShouldExit(); ++i)
        {
            const auto& arquivo = arquivos[i];

            if (! tentarDeNovo && lista.problemaDe (arquivo) != nullptr)
                continue;

            avisar (u ("procurando ") + juce::String (i + 1) + "/" + juce::String (arquivos.size())
                    + ": " + juce::File (arquivo).getFileName());
            procura.examinar (arquivo, lista);
        }

        if (threadShouldExit())
            return;

        // O que foi desinstalado sai da lista.
        std::erase_if (lista.plugins, [&arquivos] (const juce::PluginDescription& d)
                       { return ! arquivos.contains (d.fileOrIdentifier); });
        std::erase_if (lista.problemas, [&arquivos] (const ProblemaDePlugin& p)
                       { return ! arquivos.contains (p.arquivo); });

        juce::MessageManager::callAsync ([quem = janela, achada = lista]
        {
            if (auto* j = quem.getComponent())
            {
                j->lista = achada;
                if (j->opcoes.pastaDeDados != juce::File())
                    j->lista.salvar (j->opcoes.pastaDeDados.getChildFile ("plugins.xml"));
                j->preencherInstrumentos();
                j->avisoDaBateria.setText (juce::String ((int) j->lista.plugins.size()) + " plugin(s), "
                                               + juce::String ((int) j->lista.problemas.size())
                                               + " com problema",
                                           juce::dontSendNotification);
                j->busca.reset();
                j->atualizarTela();
            }
        });
    }

private:
    void avisar (const juce::String& texto)
    {
        juce::MessageManager::callAsync ([quem = janela, texto]
        {
            if (auto* j = quem.getComponent())
                j->avisoDaBateria.setText (texto, juce::dontSendNotification);
        });
    }

    juce::Component::SafePointer<Janela> janela;
    ListaDePlugins lista;
    const bool tentarDeNovo;
};

Janela::Janela (std::vector<TipoNoCaminho> tipos, Opcoes novas)
    : opcoes (std::move (novas)), placa (std::move (tipos), *this)
{
    montar();
    setSize (largura, altura);
    musica = grooveEmbutido();
    som.trocarMusica (musica);
    listarPlacas();
    restaurar();
    atualizarTela();
    startTimerHz (30);
}

Janela::~Janela()
{
    stopTimer();
    busca.reset();

    if (gravador.gravando())
        pararDeGravar(); // o arquivo termina antes de fechar

    medicao.cancelar ("fechando");
    placa.fechar(); // daqui em diante nao ha mais audio
    guardar();      // o estado do plugin e lido com o som parado
    hospedeiro.descarregar();
}

void Janela::montar()
{
    const auto grupo = [this] (juce::GroupComponent& g, const char* titulo)
    {
        g.setText (u (titulo));
        addAndMakeVisible (g);
    };

    grupo (grupoPlaca, "Placa");
    grupo (grupoFalhas, "Falhas");
    grupo (grupoBateria, "Bateria");
    grupo (grupoGravacao, "Gravação");
    grupo (grupoTestes, "Testes");

    const auto botao = [this] (juce::TextButton& b, const char* texto, std::function<void()> acao)
    {
        b.setButtonText (u (texto));
        b.onClick = std::move (acao);
        addAndMakeVisible (b);
    };

    botao (botaoAtualizar, "Atualizar", [this] { listarPlacas(); });
    botao (botaoAbrir, "Abrir", [this] { abrirPlaca(); });
    botao (botaoZerar, "Zerar", [this] { detector.zerar(); falhasDesde = juce::Time::getMillisecondCounter(); });
    botao (botaoProcurar, "Procurar plugins", [this] { procurarPlugins(); });
    botao (botaoJanela, "Abrir janela", [this]
    {
        const auto antes = hospedeiro.aberturasDaJanela();

        if (const auto r = hospedeiro.abrirJanela(); r.failed())
        {
            avisoDaBateria.setText (explicar (r.getErrorMessage()), juce::dontSendNotification);
        }
        else if (hospedeiro.aberturasDaJanela() > antes) // trazer para a frente nao conta
        {
            ++historico.janelas[hospedeiro.nome()];
            salvarHistorico();
        }
    });
    botao (botaoGroove, "Tocar groove", [this] { tocar (grooveEmbutido()); });
    botao (botaoMidi, "Carregar .mid", [this] { carregarMidi(); });
    botao (botaoTocarMidi, "Tocar .mid", [this] { tocar (midiCarregado); });
    botao (botaoParar, "Parar", [this] { parar(); });
    botao (botaoGravar, "Gravar por cima", [this]
    {
        if (gravador.gravando())
            pararDeGravar();
        else
            gravar();
    });
    botao (botaoMedir, "Medir latência", [this] { medir(); });
    botao (botaoTeste, "Teste de 10 minutos", [this]
    {
        if (teste)
            terminarTeste (testeInterrompido);
        else
            comecarTeste();
    });
    botao (botaoRelatorio, "Salvar relatório", [this] { salvarRelatorio(); });

    escolhaCaminho.addItemList ({ u ("automático"), "asio", "exclusivo", "compartilhado" }, 1);
    escolhaCaminho.setSelectedId (1, juce::dontSendNotification);
    escolhaBloco.addItemList ({ "64", "128", "256", "512" }, 1);
    escolhaBloco.setSelectedId (3, juce::dontSendNotification);
    escolhaEntrada.addItemList ({ "Entrada 1", "Entrada 2", "1+2" }, 1);
    escolhaEntrada.setSelectedId (1, juce::dontSendNotification);
    escolhaEntrada.onChange = [this]
    {
        constexpr Som::Entrada quais[] = { Som::Entrada::primeira, Som::Entrada::segunda, Som::Entrada::ambas };
        som.escolherEntrada (quais[juce::jlimit (0, 2, escolhaEntrada.getSelectedId() - 1)]);
    };
    escolhaInstrumento.onChange = [this] { escolherInstrumento(); };

    for (auto* c : { &escolhaPlaca, &escolhaCaminho, &escolhaBloco, &escolhaInstrumento, &escolhaEntrada })
        addAndMakeVisible (c);

    tentarDeNovo.setButtonText (u ("tentar de novo os que falharam"));
    ouvirJunto.setButtonText ("Ouvir junto");
    ouvirJunto.onClick = [this]
    {
        som.ouvirJunto (ouvirJunto.getToggleState());
        atualizarTela();
    };
    addAndMakeVisible (tentarDeNovo);
    addAndMakeVisible (ouvirJunto);

    for (auto* l : { &dadosDaPlaca, &avisoDaPlaca, &contadorDeFalhas, &tempoDeFalhas, &avisoDaBateria,
                     &avisoDaGravacao, &resultadoDaMedida, &resultadoDoTeste, &resultadoDoRelatorio, &faltaNaPlaca,
                     &faltaNaBateria, &faltaNaGravacao, &faltaNosTestes })
    {
        l->setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (l);
    }

    for (auto* l : { &faltaNaPlaca, &faltaNaBateria, &faltaNaGravacao, &faltaNosTestes })
        l->setColour (juce::Label::textColourId, juce::Colours::lightgrey);

    contadorDeFalhas.setFont (juce::FontOptions (40.0f, juce::Font::bold));
    avisoDaPlaca.setColour (juce::Label::textColourId, juce::Colours::orange);

    medidorEntrada1.nomear ("entrada 1");
    medidorEntrada2.nomear ("entrada 2");
    medidorSaida.nomear (u ("saída"));

    for (auto* m : { &medidorEntrada1, &medidorEntrada2, &medidorSaida })
        addAndMakeVisible (m);

    // Um por saida estereo do plugin, ate 8; so aparecem os que ele tem.
    for (size_t i = 0; i < medidoresDoPlugin.size(); ++i)
    {
        medidoresDoPlugin[i].nomear (u ("saída ") + juce::String ((int) i + 1));
        addChildComponent (medidoresDoPlugin[i]);
    }
}

void Janela::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void Janela::resized()
{
    auto area = getLocalBounds().reduced (8);

    const auto dentro = [] (juce::GroupComponent& g, juce::Rectangle<int> r)
    {
        g.setBounds (r);
        return r.reduced (12, 8).withTrimmedTop (12);
    };

    const auto linha = [] (juce::Rectangle<int>& r, int h = 26)
    {
        auto l = r.removeFromTop (h);
        r.removeFromTop (4);
        return l;
    };

    const auto coloca = [] (juce::Rectangle<int>& r, juce::Component& c, int w)
    {
        c.setBounds (r.removeFromLeft (w));
        r.removeFromLeft (8);
    };

    {
        auto r = dentro (grupoPlaca, area.removeFromTop (178));
        auto a = linha (r);
        coloca (a, escolhaPlaca, 300);
        coloca (a, botaoAtualizar, 90);
        coloca (a, escolhaCaminho, 150);
        coloca (a, escolhaBloco, 80);
        coloca (a, botaoAbrir, 90);
        dadosDaPlaca.setBounds (linha (r, 22));
        avisoDaPlaca.setBounds (linha (r, 22));
        medidorEntrada1.setBounds (linha (r, 12));
        medidorEntrada2.setBounds (linha (r, 12));
        medidorSaida.setBounds (linha (r, 12));
        faltaNaPlaca.setBounds (r.removeFromTop (20));
    }

    {
        auto r = dentro (grupoFalhas, area.removeFromTop (80));
        r = r.withSizeKeepingCentre (r.getWidth(), 40);
        coloca (r, contadorDeFalhas, 140);
        botaoZerar.setBounds (r.removeFromLeft (90).withSizeKeepingCentre (90, 26));
        r.removeFromLeft (8);
        tempoDeFalhas.setBounds (r);
    }

    {
        auto r = dentro (grupoBateria, area.removeFromTop (172));
        auto a = linha (r);
        coloca (a, escolhaInstrumento, 260);
        coloca (a, botaoProcurar, 140);
        coloca (a, tentarDeNovo, 240);
        coloca (a, botaoJanela, 120);
        auto b = linha (r);
        coloca (b, botaoGroove, 130);
        coloca (b, botaoMidi, 130);
        coloca (b, botaoTocarMidi, 100);
        coloca (b, botaoParar, 90);
        faltaNaBateria.setBounds (b);
        avisoDaBateria.setBounds (linha (r, 22));

        // Duas colunas de quatro.
        auto esquerda = r.removeFromLeft (r.getWidth() / 2 - 4);
        r.removeFromLeft (8);

        for (size_t i = 0; i < medidoresDoPlugin.size(); ++i)
        {
            auto& coluna = i < medidoresDoPlugin.size() / 2 ? esquerda : r;
            medidoresDoPlugin[i].setBounds (coluna.removeFromTop (12));
            coluna.removeFromTop (2);
        }
    }

    {
        auto r = dentro (grupoGravacao, area.removeFromTop (94));
        auto a = linha (r);
        coloca (a, escolhaEntrada, 140);
        coloca (a, botaoGravar, 160);
        coloca (a, ouvirJunto, 110);
        faltaNaGravacao.setBounds (a);
        avisoDaGravacao.setBounds (linha (r, 22));
    }

    {
        auto r = dentro (grupoTestes, area);
        auto a = linha (r);
        coloca (a, botaoMedir, 160);
        coloca (a, botaoTeste, 180);
        coloca (a, botaoRelatorio, 160);
        resultadoDoRelatorio.setBounds (a);
        resultadoDaMedida.setBounds (linha (r, 20));
        resultadoDoTeste.setBounds (linha (r, 20));
        faltaNosTestes.setBounds (linha (r, 20));
    }
}

void Janela::listarPlacas()
{
    const auto escolhida = escolhaPlaca.getText();
    placas = placa.listar();
    escolhaPlaca.clear (juce::dontSendNotification);

    for (int i = 0; i < (int) placas.size(); ++i)
        escolhaPlaca.addItem (placas[(size_t) i].nome, i + 1);

    for (int i = 0; i < (int) placas.size(); ++i)
        if (placas[(size_t) i].nome == escolhida)
            escolhaPlaca.setSelectedId (i + 1, juce::dontSendNotification);

    if (escolhaPlaca.getSelectedId() == 0 && ! placas.empty())
        escolhaPlaca.setSelectedId (1, juce::dontSendNotification);
}

Pedido Janela::pedido() const
{
    Pedido p;
    p.nome = escolhaPlaca.getText();
    p.bloco = escolhaBloco.getText().getIntValue();

    switch (escolhaCaminho.getSelectedId())
    {
        case 2: p.caminho = Caminho::asio; break;
        case 3: p.caminho = Caminho::exclusivo; break;
        case 4: p.caminho = Caminho::compartilhado; break;
        default: break;
    }

    return p;
}

void Janela::abrirPlaca()
{
    avisoDaPlaca.setText ({}, juce::dontSendNotification);
    const auto aberta = placa.abrir (pedido(), som);
    tentativas = placa.tentativas();

    if (aberta.failed())
    {
        juce::String motivos;
        juce::StringArray porLinha;

        for (const auto& t : tentativas)
        {
            motivos << nomeDoCaminho (t.caminho) << ": " << t.motivo << "   ";
            porLinha.add (nomeDoCaminho (t.caminho) + " (" + t.nome + "): " + t.motivo);
        }

        avisoDaPlaca.setText (u ("não abriu (") + explicar (aberta.getErrorMessage()) + ")  " + motivos,
                              juce::dontSendNotification);

        // O aviso de uma linha corta o texto; a caixa mostra tudo.
        mostrarPorQueNaoAbriu (explicar (aberta.getErrorMessage()), porLinha);
    }

    ultimaAberta = placa.aberta();
    falhasDesde = juce::Time::getMillisecondCounter();
    atualizarTela();
}

void Janela::mostrarPorQueNaoAbriu (const juce::String& resumo, const juce::StringArray& motivos)
{
    auto caixa = juce::MessageBoxOptions()
                     .withIconType (juce::MessageBoxIconType::WarningIcon)
                     .withTitle (u ("A placa não abriu"))
                     .withMessage (escolhaPlaca.getText() + ": " + resumo + "\n\n" + motivos.joinIntoString ("\n\n"))
                     .withAssociatedComponent (this);

   #if JUCE_WINDOWS
    caixa = caixa.withButton (u ("Abrir o som do Windows"), 1);
   #endif

    caixaDeAviso = juce::AlertWindow::showScopedAsync (caixa.withButton ("Fechar", 0), [] (int botao)
    {
        if (botao == 1)
            juce::Process::openDocument ("control.exe", "mmsys.cpl");
    });
}

void Janela::preencherInstrumentos()
{
    const auto antes = ajustes.plugin;
    escolhaInstrumento.clear (juce::dontSendNotification);
    escolhaInstrumento.addItem ("Kit simples", 1);

    int escolher = 1;

    for (int i = 0; i < (int) lista.plugins.size(); ++i)
    {
        const auto& d = lista.plugins[(size_t) i];
        escolhaInstrumento.addItem (d.name + " (" + d.manufacturerName + ")", i + 2);

        if (d.createIdentifierString() == antes)
            escolher = i + 2;
    }

    escolhaInstrumento.setSelectedId (escolher, juce::dontSendNotification);
}

void Janela::escolherInstrumento()
{
    const auto id = escolhaInstrumento.getSelectedId();

    if (id <= 1)
    {
        ajustes.plugin.clear();
        ajustes.estado.reset();
        som.usarPlugin (false);
        hospedeiro.descarregar();
        avisoDaBateria.setText ({}, juce::dontSendNotification);
    }
    else if (const auto i = (size_t) (id - 2); i < lista.plugins.size())
    {
        // Se for o plugin salvo (depois de ele falhar ao abrir, por exemplo), o kit dele vem junto.
        const auto identificador = lista.plugins[i].createIdentifierString();

        if (identificador != ajustes.plugin)
            ajustes.estado.reset();

        ajustes.plugin = identificador;
        carregarPlugin (lista.plugins[i], ajustes.estado);
    }

    atualizarTela();
}

void Janela::carregarPlugin (const juce::PluginDescription& descricao, const juce::MemoryBlock& estado)
{
    carregando = true;
    avisoDaBateria.setText (u ("carregando ") + descricao.name + "...", juce::dontSendNotification);
    atualizarTela();

    // Um instante para a tela mostrar o aviso: o Kontakt demora e prende a thread principal.
    juce::Timer::callAfterDelay (100, [quem = juce::Component::SafePointer<Janela> (this), descricao, estado]
    {
        auto* j = quem.getComponent();

        if (j == nullptr)
            return;

        const auto aberta = j->placa.aberta();
        const auto bloco = aberta ? aberta->bloco : j->pedido().bloco;
        j->som.usarPlugin (true);
        const auto r = j->hospedeiro.carregar (descricao, taxaDoProjeto, bloco, estado);
        j->carregando = false;

        if (r.failed()) // volta ao kit; o plugin salvo fica para a proxima abertura
        {
            j->som.usarPlugin (false);
            j->escolhaInstrumento.setSelectedId (1, juce::dontSendNotification);
        }

        j->avisoDaBateria.setText (r.wasOk() ? j->hospedeiro.nome() + " " + j->hospedeiro.versao()
                                                   + ", " + juce::String (j->hospedeiro.saidasEstereo())
                                                   + u (" saída(s) estéreo")
                                             : u ("plugin faltando: ") + j->hospedeiro.detalhe(),
                                   juce::dontSendNotification);
        j->atualizarTela();
    });
}

void Janela::procurarPlugins()
{
    busca = std::make_unique<Busca> (*this, lista, tentarDeNovo.getToggleState());
    busca->startThread();
    atualizarTela();
}

void Janela::carregarMidi()
{
    escolhaDeArquivo = std::make_unique<juce::FileChooser> (u ("Arquivo MIDI"), juce::File(), "*.mid;*.midi");
    escolhaDeArquivo->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                   [this] (const juce::FileChooser& escolha)
    {
        const auto arquivo = escolha.getResult();

        if (arquivo == juce::File())
            return;

        if (const auto lida = lerMidi (arquivo))
        {
            midiCarregado = *lida;
            botaoTocarMidi.setTooltip (arquivo.getFileName());
            tocar (midiCarregado);
        }
        else
            avisoDaBateria.setText (u ("não deu para ler ") + arquivo.getFileName(), juce::dontSendNotification);
    });
}

void Janela::tocar (const Musica& nova)
{
    musica = nova;
    som.trocarMusica (musica);
    som.tocar (true);
    atualizarTela();
}

void Janela::parar()
{
    som.tocar (false);
    atualizarTela();
}

void Janela::gravar()
{
    const auto carimbo = juce::Time::getCurrentTime().formatted ("%Y-%m-%d-%H%M%S");
    opcoes.pastaDeGravacoes.createDirectory();
    const auto arquivo = opcoes.pastaDeGravacoes.getNonexistentChildFile ("gravacao-" + carimbo, ".wav", false);
    const auto canais = som.entradaEscolhida() == Som::Entrada::ambas ? 2 : 1;

    if (const auto r = gravador.comecar (arquivo, canais); r.failed())
    {
        avisoDaGravacao.setText (u ("não deu para gravar: ") + explicar (r.getErrorMessage()),
                                 juce::dontSendNotification);
        return;
    }

    ultimaGravacao = arquivo;
    som.gravar();
    avisoDaGravacao.setText (u ("gravando ") + arquivo.getFileName(), juce::dontSendNotification);
    atualizarTela();
}

void Janela::pararDeGravar()
{
    som.pararDeGravar();
    som.tocar (false);
    const auto r = gravador.terminar();

    auto texto = r.arquivo.getFileName() + ", " + juce::String (r.amostras / taxaDoProjeto, 1) + " s";

    if (r.tetoEm)
        texto << u (", o som bateu no teto: baixe o ganho");

    if (r.falhas > 0 || r.incompleto)
        texto << u (", com falhas do disco");

    juce::WavAudioFormat wav;

    if (auto leitor = std::unique_ptr<juce::AudioFormatReader> (
            wav.createReaderFor (r.arquivo.createInputStream().release(), true)))
    {
        auto audio = std::make_unique<juce::AudioBuffer<float>> ((int) leitor->numChannels,
                                                                 (int) leitor->lengthInSamples);
        leitor->read (audio.get(), 0, audio->getNumSamples(), 0, true, true);
        som.trocarGravacao (std::move (audio));
    }

    avisoDaGravacao.setText (texto, juce::dontSendNotification);
    atualizarTela();
}

int Janela::latencia (bool& medida) const
{
    const auto aberta = placa.aberta();
    const auto& r = medicao.ultimo();
    medida = aberta && medidaPara && r.erro.isEmpty()
             && medidaPara->first == nomeDoCaminho (aberta->caminho) && medidaPara->second == aberta->bloco;

    if (medida)
        return r.amostras;

    return aberta ? aberta->latenciaEntrada + aberta->latenciaSaida : 0;
}

void Janela::medir()
{
    som.tocar (false);
    medidaPara.reset();
    medicao.comecar (pedido());
    resultadoDaMedida.setText (u ("medindo: ligue a saída na entrada com um cabo"), juce::dontSendNotification);
    atualizarTela();
}

void Janela::comecarTeste()
{
    const auto aberta = placa.aberta();

    if (! aberta)
        return;

    if (! som.tocando())
        som.tocar (true);

    detector.zerar();
    falhasDesde = juce::Time::getMillisecondCounter();
    teste = Teste { falhasDesde, {} };
    teste->registro.quando = juce::Time::getCurrentTime();
    teste->registro.placa = aberta->nome;
    teste->registro.caminho = nomeDoCaminho (aberta->caminho);
    teste->registro.bloco = aberta->bloco;
    teste->registro.instrumento = hospedeiro.carregado() ? hospedeiro.nome() : juce::String ("kit simples");
    resultadoDoTeste.setText ({}, juce::dontSendNotification);
    atualizarTela();
}

void Janela::terminarTeste (const juce::String& motivo)
{
    if (! teste)
        return;

    const auto durou = juce::Time::getMillisecondCounter() - teste->comeco;
    const auto falhas = detector.falhas();
    const auto tempos = detector.tempos();

    auto registro = teste->registro;
    registro.segundos = (int) (durou / 1000);
    registro.falhas = falhas;
    registro.media = tempos.media;
    registro.p99 = tempos.p99;
    registro.pior = tempos.maximo;
    registro.motivo = motivo;
    historico.acrescentar (std::move (registro));
    salvarHistorico();

    teste.reset();
    som.tocar (false);

    auto texto = u ("teste de ") + minutos (durou) + ": " + juce::String (falhas) + " falha(s)";

    if (motivo.isNotEmpty())
        texto << " (" << motivo << ")";

    resultadoDoTeste.setText (texto, juce::dontSendNotification);
    atualizarTela();
}

void Janela::placaSumiu (const juce::String& nome, const juce::String& motivo)
{
    if (gravador.gravando())
        pararDeGravar();

    terminarTeste (testeSemPlaca);
    medicao.cancelar (u ("a placa sumiu"));
    som.tocar (false);
    avisoDaPlaca.setText (nome + " sumiu: " + motivo, juce::dontSendNotification);
    atualizarTela();
}

void Janela::placaVoltou (const juce::String& nome)
{
    avisoDaPlaca.setText (nome + u (" voltou. Clique em Abrir para usar de novo."), juce::dontSendNotification);
    listarPlacas();
    atualizarTela();
}

void Janela::timerCallback()
{
    const auto agora = juce::Time::getMillisecondCounter();

    medidorEntrada1.definir (som.picoDaEntrada[0].ler());
    medidorEntrada2.definir (som.picoDaEntrada[1].ler());
    medidorSaida.definir (som.picoDaSaida.ler());

    for (size_t i = 0; i < medidoresDoPlugin.size(); ++i)
        medidoresDoPlugin[i].definir (som.picoDoPlugin[i].ler());

    if (++tiques % 3 != 0)
        return;

    placa.vigiar (agora);

    if (medicao.andando())
    {
        medicao.passo (agora);

        if (medicao.andando())
        {
            resultadoDaMedida.setText (u ("medindo ") + juce::String (medicao.feitas() + 1) + "/"
                                           + juce::String (Medicao::aberturas),
                                       juce::dontSendNotification);
        }
        else
        {
            const auto& r = medicao.ultimo();
            ultimaAberta = placa.aberta();
            tentativas = placa.tentativas();

            if (r.erro.isEmpty() && ultimaAberta)
            {
                medidaPara = { nomeDoCaminho (ultimaAberta->caminho), ultimaAberta->bloco };

                RegistroDeMedida registro;
                registro.quando = juce::Time::getCurrentTime();
                registro.placa = ultimaAberta->nome;
                registro.caminho = medidaPara->first;
                registro.bloco = medidaPara->second;
                registro.mediana = r.amostras;
                registro.variacao = r.variacao;

                for (const auto& m : r.medidas)
                    registro.medidas.push_back (m.amostras);

                historico.acrescentar (std::move (registro));
                salvarHistorico();
                resultadoDaMedida.setText (u ("latência medida: ") + juce::String (r.amostras) + " amostras ("
                                               + emMs (r.amostras) + u ("), variação ")
                                               + juce::String (r.variacao),
                                           juce::dontSendNotification);
            }
            else
            {
                resultadoDaMedida.setText (u ("não mediu: ") + explicar (r.erro), juce::dontSendNotification);
            }

        }
    }

    if (teste && agora - teste->comeco >= duracaoDoTeste)
        terminarTeste ({});

    if (fimDoAutoteste)
        passoDoAutoteste (agora);

    som.recolher();
    atualizarTela();
}

void Janela::atualizarTela()
{
    const auto agora = juce::Time::getMillisecondCounter();
    const auto aberta = placa.aberta();
    const auto pronta = aberta && placa.acomodada (agora);
    const auto gravando = gravador.gravando();
    const auto medindo = medicao.andando();
    const auto testando = teste.has_value();
    const auto ocupado = gravando || medindo || testando;

    escolhaPlaca.setEnabled (! ocupado);
    escolhaCaminho.setEnabled (! ocupado);
    escolhaBloco.setEnabled (! ocupado);
    botaoAtualizar.setEnabled (! ocupado);
    botaoAbrir.setEnabled (! ocupado && ! placas.empty());

    if (aberta)
    {
        bool medida = false;
        const auto lat = latencia (medida);
        dadosDaPlaca.setText (nomeDoCaminho (aberta->caminho) + ", " + juce::String ((int) aberta->taxa)
                                  + " Hz, bloco " + juce::String (aberta->bloco) + u (", latência ")
                                  + (medida ? "medida " : "informada ") + juce::String (lat) + " (" + emMs (lat) + ")",
                              juce::dontSendNotification);
    }
    else
    {
        dadosDaPlaca.setText (placas.empty() ? u ("nenhuma placa encontrada") : u ("nenhuma placa aberta"),
                              juce::dontSendNotification);
    }

    contadorDeFalhas.setText (juce::String (detector.falhas()), juce::dontSendNotification);

    juce::String desde;

    if (aberta)
    {
        const auto tempos = detector.tempos();
        const auto ms = [] (double valor) { return juce::String (valor, 2).replaceCharacter ('.', ',') + " ms"; };
        desde << u ("há ") << minutos (agora - falhasDesde) << u (". Processamento: média ") << ms (tempos.media)
              << u (", pior ") << ms (tempos.maximo) << ", de " << ms (aberta->bloco * 1000.0 / aberta->taxa)
              << " por bloco.";
    }

    tempoDeFalhas.setText (desde, juce::dontSendNotification);
    botaoZerar.setEnabled (! testando);

    const auto procurando = busca != nullptr;
    botaoProcurar.setEnabled (! procurando && ! ocupado && ! carregando);
    tentarDeNovo.setEnabled (! procurando);
    escolhaInstrumento.setEnabled (! ocupado && ! carregando);
    botaoJanela.setEnabled (hospedeiro.carregado() && ! carregando);
    botaoGroove.setEnabled (aberta.has_value() && ! medindo && ! gravando);
    botaoMidi.setEnabled (! medindo && ! gravando && ! testando);
    botaoTocarMidi.setEnabled (aberta.has_value() && ! midiCarregado.notas.empty() && ! medindo && ! gravando
                               && ! testando);
    botaoParar.setEnabled (som.tocando() && ! gravando && ! testando);

    botaoGravar.setButtonText (gravando ? u ("Parar gravação") : u ("Gravar por cima"));
    botaoGravar.setEnabled (gravando || (pronta && ! medindo && ! testando && ! carregando));
    escolhaEntrada.setEnabled (! gravando && ! medindo);
    ouvirJunto.setEnabled (ultimaGravacao != juce::File() && ! gravando);

    botaoMedir.setEnabled (pronta && ! gravando && ! testando && ! medindo);
    botaoTeste.setButtonText (testando ? u ("Parar o teste") : u ("Teste de 10 minutos"));
    botaoTeste.setEnabled (testando || (pronta && ! gravando && ! medindo && ! carregando));
    botaoRelatorio.setEnabled (! testando && ! medindo && ! carregando);

    // Para cada botao apagado, uma frase curta dizendo o que falta.
    const auto frase = [] (juce::Label& l, const juce::StringArray& partes)
    {
        l.setText (partes.joinIntoString (" "), juce::dontSendNotification);
    };

    const auto espera = ! aberta ? u ("abra a placa.")
                        : ! pronta ? u ("aguarde a placa se acomodar.")
                        : medindo ? u ("aguarde a medição.")
                        : testando ? u ("pare o teste.")
                        : gravando ? u ("pare a gravação.")
                        : carregando ? u ("aguarde o plugin.")
                                     : juce::String();

    juce::StringArray naPlaca;

    if (ocupado)
        naPlaca.add (u ("Para trocar de placa, ") + espera);

    frase (faltaNaPlaca, naPlaca);

    juce::StringArray naBateria;

    if (! botaoJanela.isEnabled())
        naBateria.add (u ("Abrir janela: escolha um plugin."));

    if (! aberta)
        naBateria.add (u ("Tocar: abra a placa."));
    else if (midiCarregado.notas.empty())
        naBateria.add (u ("Tocar .mid: carregue um."));

    frase (faltaNaBateria, naBateria);

    juce::StringArray naGravacao;

    if (! botaoGravar.isEnabled())
        naGravacao.add ("Gravar: " + espera);

    bool medida = false;
    som.definirRecuo (latencia (medida));

    if (ultimaGravacao == juce::File())
        naGravacao.add (u ("Ouvir junto: grave antes."));
    else if (ouvirJunto.getToggleState() && ! medida)
        naGravacao.add (u ("Latência informada: meça para alinhar."));

    frase (faltaNaGravacao, naGravacao);

    juce::StringArray nosTestes;

    if (testando)
        nosTestes.add (u ("Teste em andamento: ") + minutos (agora - teste->comeco) + " de 00:10:00.");
    else if (! botaoMedir.isEnabled())
        nosTestes.add (u ("Medir e testar: ") + espera);

    frase (faltaNosTestes, nosTestes);

    for (int i = 0; i < Som::medidoresDoPlugin; ++i)
        medidoresDoPlugin[(size_t) i].setVisible (hospedeiro.carregado() && i < hospedeiro.saidasEstereo());
}

void Janela::autoteste (std::function<void (int, juce::String)> fim)
{
    fimDoAutoteste = std::move (fim);
    autotesteDesde = 0;
    abrirPlaca();
}

void Janela::passoDoAutoteste (std::uint32_t agora)
{
    const auto terminar = [this] (int codigo, const juce::String& motivo)
    {
        auto fim = std::move (fimDoAutoteste);
        fimDoAutoteste = nullptr;
        fim (codigo, motivo);
    };

    if (! placa.aberta())
    {
        terminar (1, u ("a placa não abriu ou sumiu: ") + avisoDaPlaca.getText());
        return;
    }

    if (autotesteDesde == 0)
    {
        if (placa.acomodada (agora))
        {
            botaoGroove.triggerClick();
            autotesteDesde = agora;
        }

        return;
    }

    if (agora - autotesteDesde < 5000)
        return;

    const auto tocadas = som.posicao();

    if (tocadas < (std::int64_t) (3.0 * taxaDoProjeto))
        terminar (1, u ("o groove não andou: ") + juce::String (tocadas) + " amostras");
    else
        terminar (0, u ("tocou ") + juce::String (tocadas) + " amostras, " + juce::String (detector.falhas())
                         + " falha(s)");
}

void Janela::salvarHistorico() const
{
    if (opcoes.pastaDeDados != juce::File())
        historico.salvar (opcoes.pastaDeDados.getChildFile ("resultados.xml"));
}

DadosDoRelatorio Janela::dadosDoRelatorio() const
{
    DadosDoRelatorio d;
    d.quando = juce::Time::getCurrentTime();
    d.sonda = HOMEDAW_VERSAO;
    d.juce = juce::SystemStats::getJUCEVersion();
    d.sistema = juce::SystemStats::getOperatingSystemName()
                + (juce::SystemStats::isOperatingSystem64Bit() ? " 64 bits" : " 32 bits");
    d.processador = juce::SystemStats::getCpuModel();
    d.nucleos = juce::SystemStats::getNumPhysicalCpus();
    d.memoriaEmMb = juce::SystemStats::getMemorySizeInMegabytes();

    // A ultima que abriu, mesmo que tenha sumido depois.
    d.placa = ultimaAberta ? ultimaAberta->nome : escolhaPlaca.getText();

    if (ultimaAberta)
    {
        d.caminho = nomeDoCaminho (ultimaAberta->caminho);
        d.taxa = juce::roundToInt (ultimaAberta->taxa);
        d.bloco = ultimaAberta->bloco;
        d.bits = ultimaAberta->bits;
        d.latenciaInformada = ultimaAberta->latenciaEntrada + ultimaAberta->latenciaSaida;
        d.taxas = ultimaAberta->taxas;
        d.blocos = ultimaAberta->blocos;
    }

    for (const auto& t : tentativas)
        d.tentativas.push_back ({ nomeDoCaminho (t.caminho), t.nome, t.motivo });

    if (hospedeiro.carregado())
    {
        d.plugin = hospedeiro.nome();
        d.versaoDoPlugin = hospedeiro.versao();
        d.saidasDoPlugin = hospedeiro.saidasEstereo();
    }

    d.historico = historico;
    return d;
}

void Janela::salvarRelatorio()
{
    const auto dados = dadosDoRelatorio();
    const auto texto = textoDoRelatorio (
        dados, juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName(),
        juce::SystemStats::getLogonName());
    const auto arquivo = opcoes.pastaDeRelatorios.getChildFile (
        dados.quando.formatted ("relatorio-%Y-%m-%d-%H%M.txt"));

    const auto salvou = arquivo.getParentDirectory().createDirectory().wasOk() && arquivo.replaceWithText (texto);

    resultadoDoRelatorio.setText (salvou ? u ("salvo em Documentos, pasta HomeDaw: ")
                                               + nomeDoVeredito (julgar (dados).veredito)
                                         : u ("não foi possível salvar o relatório"),
                                  juce::dontSendNotification);
}

void Janela::restaurar()
{
    if (opcoes.pastaDeDados == juce::File())
    {
        preencherInstrumentos();
        return;
    }

    lista = ListaDePlugins::ler (opcoes.pastaDeDados.getChildFile ("plugins.xml"));
    historico = Historico::ler (opcoes.pastaDeDados.getChildFile ("resultados.xml"));
    ajustes = Ajustes::ler (opcoes.pastaDeDados.getChildFile ("sonda.xml"));

    for (int i = 0; i < (int) placas.size(); ++i)
        if (placas[(size_t) i].nome == ajustes.placa)
            escolhaPlaca.setSelectedId (i + 1, juce::dontSendNotification);

    escolhaCaminho.setText (ajustes.caminho.isEmpty() ? u ("automático") : ajustes.caminho,
                            juce::dontSendNotification);
    escolhaBloco.setText (juce::String (ajustes.bloco), juce::dontSendNotification);
    escolhaEntrada.setSelectedId (ajustes.entrada, juce::sendNotificationSync);

    preencherInstrumentos();

    for (const auto& d : lista.plugins)
        if (d.createIdentifierString() == ajustes.plugin)
        {
            carregarPlugin (d, ajustes.estado);
            break;
        }

    if (ajustes.plugin.isNotEmpty() && escolhaInstrumento.getSelectedId() == 1)
        avisoDaBateria.setText (u ("o plugin salvo não está na lista: procure os plugins"), juce::dontSendNotification);

    if (escolhaPlaca.getText() == ajustes.placa)
        abrirPlaca();
}

void Janela::guardar()
{
    if (opcoes.pastaDeDados == juce::File())
        return;

    ajustes.placa = escolhaPlaca.getText();
    ajustes.caminho = escolhaCaminho.getSelectedId() <= 1 ? juce::String() : escolhaCaminho.getText();
    ajustes.bloco = escolhaBloco.getText().getIntValue();
    ajustes.entrada = escolhaEntrada.getSelectedId();

    if (hospedeiro.carregado())
        ajustes.estado = hospedeiro.estado();

    ajustes.salvar (opcoes.pastaDeDados.getChildFile ("sonda.xml"));
}

} // namespace homedaw
