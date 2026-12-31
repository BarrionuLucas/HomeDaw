// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Relatorio.h"

#include <algorithm>

namespace homedaw
{
namespace
{
constexpr const char* raiz = "HOMEDAW-RESULTADOS";
constexpr int variacaoMaxima = 48;       // amostras: 1 ms
constexpr int segundosDoTeste = 10 * 60;

juce::String u (const char* texto)
{
    return juce::String::fromUTF8 (texto);
}

juce::String decimal (double valor, int casas)
{
    return juce::String (valor, casas).replaceCharacter ('.', ',');
}

juce::String emMs (int amostras)
{
    return decimal (amostras / 48.0, 1) + " ms";
}

juce::String duracao (int segundos)
{
    return juce::String::formatted ("%02d:%02d", segundos / 60, segundos % 60);
}

template <typename T>
juce::String lista (const juce::Array<T>& valores)
{
    juce::StringArray textos;

    for (const auto v : valores)
        textos.add (juce::String ((int) v));

    return textos.isEmpty() ? juce::String ("-") : textos.joinIntoString (", ");
}

/** Troca a palavra inteira, sem ligar para maiusculas: o usuario "ana" nao estraga "banana". */
juce::String semPalavra (juce::String texto, const juce::String& palavra, const juce::String& nova)
{
    for (int i = 0; (i = texto.indexOfIgnoreCase (i, palavra)) >= 0;)
    {
        const auto fim = i + palavra.length();
        const auto colada = (i > 0 && juce::CharacterFunctions::isLetterOrDigit (texto[i - 1]))
                            || juce::CharacterFunctions::isLetterOrDigit (texto[fim]);

        if (colada)
        {
            i = fim;
            continue;
        }

        texto = texto.substring (0, i) + nova + texto.substring (fim);
        i += nova.length();
    }

    return texto;
}

template <typename T>
void guardarRecentes (std::vector<T>& registros, T novo)
{
    registros.push_back (std::move (novo));

    if ((int) registros.size() > Historico::maximo)
        registros.erase (registros.begin(), registros.end() - Historico::maximo);
}
} // namespace

void Historico::acrescentar (RegistroDeTeste teste)
{
    guardarRecentes (testes, std::move (teste));
}

void Historico::acrescentar (RegistroDeMedida medida)
{
    guardarRecentes (medidas, std::move (medida));
}

Historico Historico::ler (const juce::File& arquivo)
{
    Historico h;
    const auto xml = juce::parseXMLIfTagMatches (arquivo, raiz);

    if (xml == nullptr)
        return h;

    for (const auto* e : xml->getChildIterator())
    {
        const juce::Time quando (e->getStringAttribute ("quando").getLargeIntValue());

        if (e->hasTagName ("TESTE"))
        {
            h.testes.push_back ({ quando, e->getStringAttribute ("placa"), e->getStringAttribute ("caminho"),
                                  e->getStringAttribute ("instrumento"), e->getIntAttribute ("bloco"),
                                  e->getIntAttribute ("segundos"), e->getIntAttribute ("falhas"),
                                  e->getDoubleAttribute ("media"), e->getDoubleAttribute ("p99"),
                                  e->getDoubleAttribute ("pior"), e->getStringAttribute ("motivo") });
        }
        else if (e->hasTagName ("MEDIDA"))
        {
            RegistroDeMedida m;
            m.quando = quando;
            m.placa = e->getStringAttribute ("placa");
            m.caminho = e->getStringAttribute ("caminho");
            m.bloco = e->getIntAttribute ("bloco");
            m.mediana = e->getIntAttribute ("mediana");
            m.variacao = e->getIntAttribute ("variacao");

            for (const auto& v : juce::StringArray::fromTokens (e->getStringAttribute ("medidas"), " ", ""))
                if (v.isNotEmpty())
                    m.medidas.push_back (v.getIntValue());

            h.medidas.push_back (std::move (m));
        }
        else if (e->hasTagName ("JANELA"))
        {
            h.janelas[e->getStringAttribute ("plugin")] = e->getIntAttribute ("vezes");
        }
    }

    return h;
}

juce::Result Historico::salvar (const juce::File& arquivo) const
{
    juce::XmlElement xml (raiz);

    for (const auto& t : testes)
    {
        auto* e = xml.createNewChildElement ("TESTE");
        e->setAttribute ("quando", juce::String (t.quando.toMilliseconds()));
        e->setAttribute ("placa", t.placa);
        e->setAttribute ("caminho", t.caminho);
        e->setAttribute ("instrumento", t.instrumento);
        e->setAttribute ("bloco", t.bloco);
        e->setAttribute ("segundos", t.segundos);
        e->setAttribute ("falhas", t.falhas);
        e->setAttribute ("media", t.media);
        e->setAttribute ("p99", t.p99);
        e->setAttribute ("pior", t.pior);
        e->setAttribute ("motivo", t.motivo);
    }

    for (const auto& m : medidas)
    {
        auto* e = xml.createNewChildElement ("MEDIDA");
        e->setAttribute ("quando", juce::String (m.quando.toMilliseconds()));
        e->setAttribute ("placa", m.placa);
        e->setAttribute ("caminho", m.caminho);
        e->setAttribute ("bloco", m.bloco);
        e->setAttribute ("mediana", m.mediana);
        e->setAttribute ("variacao", m.variacao);

        juce::StringArray valores;

        for (const auto v : m.medidas)
            valores.add (juce::String (v));

        e->setAttribute ("medidas", valores.joinIntoString (" "));
    }

    for (const auto& [plugin, vezes] : janelas)
    {
        auto* e = xml.createNewChildElement ("JANELA");
        e->setAttribute ("plugin", plugin);
        e->setAttribute ("vezes", vezes);
    }

    if (auto pasta = arquivo.getParentDirectory().createDirectory(); pasta.failed())
        return pasta;

    return arquivo.replaceWithText (xml.toString()) ? juce::Result::ok()
                                                    : juce::Result::fail ("nao_foi_possivel_salvar");
}

namespace
{
bool daCombinacao (const juce::String& placa, const juce::String& caminho, int bloco, const DadosDoRelatorio& d)
{
    return placa == d.placa && caminho == d.caminho && bloco == d.bloco;
}

const RegistroDeMedida* ultimaMedida (const DadosDoRelatorio& d)
{
    for (auto m = d.historico.medidas.rbegin(); m != d.historico.medidas.rend(); ++m)
        if (daCombinacao (m->placa, m->caminho, m->bloco, d))
            return &*m;

    return nullptr;
}
} // namespace

Julgamento julgar (const DadosDoRelatorio& d)
{
    if (d.caminho.isEmpty())
    {
        if (d.tentativas.empty())
            return { Veredito::incompleto, u ("nenhuma placa foi aberta") };

        return { Veredito::naoPassou, u ("a placa não abriu") };
    }

    // O teste mais novo de cada instrumento; um interrompido sem falhas nao conta.
    std::map<juce::String, const RegistroDeTeste*> ultimos;

    for (const auto& t : d.historico.testes)
        if (daCombinacao (t.placa, t.caminho, t.bloco, d)
            && (t.falhas > 0 || t.segundos >= segundosDoTeste || t.motivo == testeSemPlaca))
            ultimos[t.instrumento] = &t;

    for (const auto& [instrumento, teste] : ultimos)
    {
        if (teste->falhas > 0)
            return { Veredito::naoPassou,
                     juce::String (teste->falhas) + " falha(s) no teste com " + instrumento };

        if (teste->segundos < segundosDoTeste)
            return { Veredito::naoPassou, u ("a placa sumiu no teste com ") + instrumento };
    }

    if (ultimos.empty())
        return { Veredito::incompleto, u ("falta o teste de 10 minutos com esta placa, caminho e bloco") };

    juce::StringArray ressalvas;

    if (d.caminho == "compartilhado")
        ressalvas.add (u ("pelo caminho compartilhado"));

    if (d.taxa != 48000)
        ressalvas.add (u ("a ") + juce::String (d.taxa) + " Hz");

    const auto* medida = ultimaMedida (d);

    if (medida == nullptr)
        ressalvas.add (u ("sem medir a latência"));
    else if (medida->variacao >= variacaoMaxima)
        ressalvas.add (u ("a latência variou ") + juce::String (medida->variacao) + " amostras");

    if (! ressalvas.isEmpty())
        return { Veredito::ressalva, u ("sem falhas, mas ") + ressalvas.joinIntoString (" e ") };

    return { Veredito::passou, d.caminho + u (", 48 kHz, 10 minutos sem falhas e latência variando ")
                                   + juce::String (medida->variacao) + " amostra(s)" };
}

juce::String nomeDoVeredito (Veredito veredito)
{
    switch (veredito)
    {
        case Veredito::passou: return "PASSOU";
        case Veredito::ressalva: return "PASSOU COM RESSALVA";
        case Veredito::naoPassou: return u ("NÃO PASSOU");
        case Veredito::incompleto: break;
    }

    return "INCOMPLETO";
}

juce::String textoDoRelatorio (const DadosDoRelatorio& d, const juce::String& pastaDoUsuario,
                               const juce::String& usuario)
{
    juce::StringArray l;
    const auto quando = [] (const juce::Time& t) { return t.formatted ("%d/%m/%Y %H:%M"); };

    l.add (u ("HomeDaw Sonda, relatório de ") + quando (d.quando));
    l.add ({});
    l.add ("Programa");
    l.add ("  sonda " + d.sonda + ", " + d.juce);
    l.add ("  " + d.sistema);
    l.add ("  " + d.processador + " (" + juce::String (d.nucleos) + u (" núcleos), ")
           + juce::String (juce::roundToInt (d.memoriaEmMb / 1024.0)) + u (" GB de memória"));
    l.add ({});

    l.add ("Placa");
    l.add ("  " + (d.placa.isEmpty() ? u ("nenhuma") : d.placa));

    if (d.caminho.isNotEmpty())
    {
        l.add ("  aberta em " + d.caminho + ", " + juce::String (d.taxa) + " Hz, bloco " + juce::String (d.bloco)
               + ", " + juce::String (d.bits) + " bits");
        l.add ("  taxas oferecidas: " + lista (d.taxas));
        l.add ("  blocos oferecidos: " + lista (d.blocos));
        l.add (u ("  latência informada: ") + juce::String (d.latenciaInformada) + " amostras ("
               + emMs (d.latenciaInformada) + ")");
    }

    for (const auto& t : d.tentativas)
        l.add ("  " + t.caminho + " (" + t.nome + "): " + (t.motivo.isEmpty() ? juce::String ("abriu") : t.motivo));

    l.add ({});
    l.add (u ("Latência medida"));

    if (d.historico.medidas.empty())
        l.add ("  nenhuma");

    for (const auto& m : d.historico.medidas)
    {
        juce::StringArray valores;

        for (const auto v : m.medidas)
            valores.add (juce::String (v));

        l.add ("  " + quando (m.quando) + ", " + m.placa + ", " + m.caminho + ", bloco " + juce::String (m.bloco)
               + ": " + valores.joinIntoString (", ") + "; mediana " + juce::String (m.mediana) + " ("
               + emMs (m.mediana) + u ("), variação ") + juce::String (m.variacao));
    }

    l.add ({});
    l.add ("Plugin");

    if (d.plugin.isEmpty())
    {
        l.add ("  nenhum (kit simples)");
    }
    else
    {
        const auto janela = d.historico.janelas.find (d.plugin);
        const auto vezes = janela == d.historico.janelas.end() ? 0 : janela->second;
        l.add ("  " + d.plugin + " " + d.versaoDoPlugin + ", " + juce::String (d.saidasDoPlugin)
               + u (" saída(s) estéreo, janela aberta ") + juce::String (vezes) + " vez(es)");
    }

    l.add ({});
    l.add ("Testes de 10 minutos");

    if (d.historico.testes.empty())
        l.add ("  nenhum");

    for (const auto& t : d.historico.testes)
    {
        auto linha = "  " + quando (t.quando) + ", " + t.placa + ", " + t.caminho + ", bloco "
                     + juce::String (t.bloco) + ", " + t.instrumento + ": " + duracao (t.segundos) + ", "
                     + juce::String (t.falhas) + u (" falha(s); processamento média ") + decimal (t.media, 2)
                     + " ms, 99% " + decimal (t.p99, 2) + " ms, pior " + decimal (t.pior, 2) + " ms";

        if (t.motivo.isNotEmpty())
            linha << " (" << t.motivo << ")";

        l.add (linha);
    }

    const auto julgamento = julgar (d);
    l.add ({});
    l.add (nomeDoVeredito (julgamento.veredito) + ": " + julgamento.motivo + ".");

    auto texto = l.joinIntoString ("\n") + "\n";

    if (pastaDoUsuario.isNotEmpty())
    {
        texto = texto.replace (pastaDoUsuario, "~", true);
        texto = texto.replace (pastaDoUsuario.replaceCharacter ('\\', '/'), "~", true);
    }

    if (usuario.isNotEmpty())
        texto = semPalavra (texto, usuario, u ("usuário"));

    return texto;
}

} // namespace homedaw
