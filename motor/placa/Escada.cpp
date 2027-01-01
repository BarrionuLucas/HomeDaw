// SPDX-License-Identifier: AGPL-3.0-only

#include "placa/Escada.h"

#include <algorithm>
#include <cmath>

namespace homedaw
{
namespace
{
/** Os textos com acento precisam disto: juce::String (const char*) so aceita ASCII. */
juce::String texto (const char* utf8)
{
    return juce::String::fromUTF8 (utf8);
}

/** Onde abre o ultimo parentese do nome, contando os de dentro; -1 se nao termina em um. */
int abreDoUltimoGrupo (const juce::String& nome)
{
    if (! nome.endsWithChar (')'))
        return -1;

    int nivel = 0;

    for (int i = nome.length() - 1; i >= 0; --i)
    {
        if (nome[i] == ')')
            ++nivel;
        else if (nome[i] == '(' && --nivel == 0)
            return i;
    }

    return -1;
}

/** "Alto-falantes (Fast Track)" -> "Fast Track". Sem parenteses no fim, o nome inteiro. */
juce::String grupoDe (const juce::String& nome)
{
    const auto abre = abreDoUltimoGrupo (nome);
    return (abre < 0 ? nome : nome.substring (abre + 1, nome.length() - 1)).trim();
}

/** O numero que o JUCE acrescenta a nomes repetidos, em "Nome (2)". Vazio se nao houver. */
juce::String numeroDaCopia (const juce::String& nome)
{
    const auto grupo = grupoDe (nome);
    return abreDoUltimoGrupo (nome) > 1 && grupo.isNotEmpty() && grupo.containsOnly ("0123456789")
               ? grupo : juce::String();
}

juce::String semCopia (const juce::String& nome)
{
    return numeroDaCopia (nome).isEmpty() ? nome.trim()
                                          : nome.substring (0, abreDoUltimoGrupo (nome)).trim();
}

/** O que identifica o aparelho nos nomes do Windows: o ultimo parentese, sem os numeros. */
juce::String chaveDe (const juce::String& nome)
{
    return grupoDe (nomeSemNumeros (nome));
}

struct Par
{
    juce::String saida, entrada;
};

/** Os pares de um tipo: no ASIO o nome vale para os dois lados; no WASAPI casa pelo parentese. */
std::vector<Par> paresDe (juce::AudioIODeviceType& tipo)
{
    tipo.scanForDevices();
    const auto saidas = tipo.getDeviceNames (false);
    std::vector<Par> pares;

    if (! tipo.hasSeparateInputsAndOutputs())
    {
        for (const auto& nome : saidas)
            pares.push_back ({ nome, nome });

        return pares;
    }

    auto entradas = tipo.getDeviceNames (true);

    for (const auto& saida : saidas)
        pares.push_back ({ saida, {} });

    const auto casar = [&pares, &entradas] (auto&& identidade)
    {
        for (auto& par : pares)
        {
            if (par.saida.isEmpty() || par.entrada.isNotEmpty())
                continue;

            const auto procurada = identidade (par.saida);

            for (int i = 0; i < entradas.size(); ++i)
            {
                if (identidade (entradas[i]).equalsIgnoreCase (procurada))
                {
                    par.entrada = entradas[i];
                    entradas.remove (i);
                    break;
                }
            }
        }
    };

    // Primeiro com os numeros, para duas placas iguais nao trocarem de lado.
    casar ([] (const juce::String& n) { return grupoDe (semCopia (n)) + "#" + numeroDaCopia (n); });
    casar ([] (const juce::String& n) { return chaveDe (n); });

    for (const auto& entrada : entradas)
        pares.push_back ({ {}, entrada });

    return pares;
}

bool temCaminho (const PlacaListada& placa, Caminho caminho)
{
    return std::any_of (placa.caminhos.begin(), placa.caminhos.end(),
                        [caminho] (const NomeNoCaminho& n) { return n.caminho == caminho; });
}

/** O mesmo aparelho em caminhos diferentes. O nome do ASIO costuma conter o do aparelho. */
bool mesmoAparelho (const PlacaListada& placa, const juce::String& chave, Caminho caminho)
{
    if (temCaminho (placa, caminho) || chave.isEmpty())
        return false;

    const auto outra = chaveDe (placa.nome);

    if (outra.equalsIgnoreCase (chave))
        return true;

    constexpr int curtoDemais = 4; // um nome curto esta contido em quase qualquer outro
    const auto envolveAsio = caminho == Caminho::asio || temCaminho (placa, Caminho::asio);

    return envolveAsio && chave.length() >= curtoDemais && outra.length() >= curtoDemais
           && (outra.containsIgnoreCase (chave) || chave.containsIgnoreCase (outra));
}

bool atende (const PlacaListada& placa, const juce::String& nome)
{
    if (placa.nome.equalsIgnoreCase (nome))
        return true;

    return std::any_of (placa.caminhos.begin(), placa.caminhos.end(), [&nome] (const NomeNoCaminho& n)
    {
        return n.saida.equalsIgnoreCase (nome) || n.entrada.equalsIgnoreCase (nome);
    });
}

/** Para um nome salvo antes de o aparelho mudar de porta. */
bool atendeSemNumeros (const PlacaListada& placa, const juce::String& nome)
{
    const auto simples = nomeSemNumeros (nome);

    if (chaveDe (placa.nome).equalsIgnoreCase (chaveDe (nome)))
        return true;

    return std::any_of (placa.caminhos.begin(), placa.caminhos.end(), [&simples] (const NomeNoCaminho& n)
    {
        return nomeSemNumeros (n.saida).equalsIgnoreCase (simples)
               || nomeSemNumeros (n.entrada).equalsIgnoreCase (simples);
    });
}

bool entradaDaPropria (const PlacaListada& placa, const juce::String& nome)
{
    return std::any_of (placa.caminhos.begin(), placa.caminhos.end(), [&nome] (const NomeNoCaminho& n)
    {
        return n.entrada.isNotEmpty() && nomeSemNumeros (n.entrada).equalsIgnoreCase (nomeSemNumeros (nome));
    });
}

juce::BigInteger ateDoisCanais (const juce::StringArray& nomes)
{
    juce::BigInteger canais;
    canais.setRange (0, juce::jmin (2, nomes.size()), true);
    return canais;
}

juce::String listar (const juce::Array<double>& taxas)
{
    juce::StringArray textos;

    for (const auto taxa : taxas)
        textos.add (juce::String ((int) std::lround (taxa)));

    return textos.joinIntoString (", ");
}

juce::String semTaxaDoProjeto (const juce::Array<double>& taxas)
{
    return texto ("não oferece 48000 Hz; taxas: ") + listar (taxas);
}

/** O bloco a tentar. No exclusivo, um bloco pode falhar e um maior abrir. */
juce::Array<int> blocosATentar (const juce::Array<int>& oferecidos, int pedido, Caminho caminho)
{
    juce::Array<int> blocos { escolherBloco (oferecidos, pedido) };

    if (caminho == Caminho::exclusivo)
    {
        auto emOrdem = oferecidos;
        emOrdem.sort();

        for (const auto bloco : emOrdem)
            if (bloco > blocos.getLast() && blocos.size() < 3)
                blocos.add (bloco);
    }

    return blocos;
}

void acrescentarNome (juce::StringArray& nomes, const juce::String& nome)
{
    if (nome.isNotEmpty())
        nomes.addIfNotAlreadyThere (nome);
}
} // namespace

juce::String nomeDoCaminho (Caminho caminho)
{
    switch (caminho)
    {
        case Caminho::asio:          return "asio";
        case Caminho::exclusivo:     return "exclusivo";
        case Caminho::compartilhado: return "compartilhado";
    }

    return {};
}

juce::String nomeSemNumeros (const juce::String& nome)
{
    const auto limpo = semCopia (nome);
    const auto inicio = abreDoUltimoGrupo (limpo) + 1; // 0 se nao ha parentese
    const auto traco = limpo.indexOf (inicio, "- ");

    if (traco > inicio && limpo.substring (inicio, traco).containsOnly ("0123456789"))
        return limpo.substring (0, inicio) + limpo.substring (traco + 2);

    return limpo;
}

std::vector<PlacaListada> listarPlacas (std::vector<TipoNoCaminho>& tipos)
{
    // O ASIO entra por ultimo na juncao, para o nome mostrado ser o do aparelho.
    std::vector<TipoNoCaminho*> ordem;

    for (auto& t : tipos)
        if (t.caminho != Caminho::asio)
            ordem.push_back (&t);

    for (auto& t : tipos)
        if (t.caminho == Caminho::asio)
            ordem.push_back (&t);

    std::vector<PlacaListada> placas;

    for (auto* t : ordem)
    {
        for (const auto& par : paresDe (*t->tipo))
        {
            const auto completo = par.saida.isNotEmpty() ? par.saida : par.entrada;
            const auto chave = chaveDe (completo);
            const NomeNoCaminho nome { t->caminho, par.saida, par.entrada };

            // Os dois WASAPI usam os mesmos nomes: esses se juntam primeiro.
            auto achada = std::find_if (placas.begin(), placas.end(), [&] (const PlacaListada& p)
            {
                return ! temCaminho (p, t->caminho)
                       && std::any_of (p.caminhos.begin(), p.caminhos.end(), [&par] (const NomeNoCaminho& n)
                          { return n.saida == par.saida && n.entrada == par.entrada; });
            });

            if (achada == placas.end())
                achada = std::find_if (placas.begin(), placas.end(), [&] (const PlacaListada& p)
                {
                    return mesmoAparelho (p, chave, t->caminho);
                });

            if (achada != placas.end())
            {
                achada->caminhos.push_back (nome);
                continue;
            }

            const auto repetida = std::any_of (placas.begin(), placas.end(), [&chave] (const PlacaListada& p)
            {
                return p.nome.equalsIgnoreCase (chave);
            });

            // Com par, mostra o nome do aparelho; sem par, o nome inteiro.
            const auto pareado = par.saida.isNotEmpty() && par.entrada.isNotEmpty();
            placas.push_back ({ pareado && ! repetida && chave.isNotEmpty() ? chave : completo, { nome } });
        }
    }

    for (auto& placa : placas)
        std::stable_sort (placa.caminhos.begin(), placa.caminhos.end(),
                          [] (const NomeNoCaminho& a, const NomeNoCaminho& b) { return a.caminho < b.caminho; });

    return placas;
}

int escolherBloco (const juce::Array<int>& oferecidos, int pedido)
{
    int menorQueServe = 0, maior = 0;

    for (const auto bloco : oferecidos)
    {
        maior = juce::jmax (maior, bloco);

        if (bloco >= pedido && (menorQueServe == 0 || bloco < menorQueServe))
            menorQueServe = bloco;
    }

    if (menorQueServe != 0)
        return menorQueServe;

    return maior != 0 ? maior : pedido;
}

Subida abrirPelaEscada (std::vector<TipoNoCaminho>& tipos, const Pedido& pedido)
{
    Subida subida;
    const auto placas = listarPlacas (tipos);

    auto placa = std::find_if (placas.begin(), placas.end(),
                               [&pedido] (const PlacaListada& p) { return atende (p, pedido.nome); });

    if (placa == placas.end())
        placa = std::find_if (placas.begin(), placas.end(),
                              [&pedido] (const PlacaListada& p) { return atendeSemNumeros (p, pedido.nome); });

    if (placa == placas.end())
    {
        subida.erro = "placa_nao_achada";
        return subida;
    }

    bool soPorTaxa = true, soPorEntrada = true;

    for (const auto& nome : placa->caminhos)
    {
        if (pedido.caminho.has_value() && *pedido.caminho != nome.caminho)
            continue;

        auto tipo = std::find_if (tipos.begin(), tipos.end(),
                                  [&nome] (const TipoNoCaminho& t) { return t.caminho == nome.caminho; });

        auto entrada = nome.entrada;
        Tentativa tentativa { nome.caminho, nome.saida.isNotEmpty() ? nome.saida : nome.entrada, {} };

        // Gravar da fonte errada sem avisar e pior do que nao abrir.
        if (pedido.nomeEntrada.isNotEmpty())
        {
            if (tipo->tipo->hasSeparateInputsAndOutputs()
                  && tipo->tipo->getDeviceNames (true).contains (pedido.nomeEntrada))
            {
                entrada = pedido.nomeEntrada;
            }
            else if (! entradaDaPropria (*placa, pedido.nomeEntrada))
            {
                tentativa.motivo = texto ("não tem a entrada ") + pedido.nomeEntrada;
                subida.tentativas.push_back (tentativa);
                continue;
            }
        }

        std::unique_ptr<juce::AudioIODevice> aparelho (tipo->tipo->createDevice (nome.saida, entrada));
        const auto taxas = aparelho != nullptr ? aparelho->getAvailableSampleRates() : juce::Array<double>();

        if (aparelho == nullptr)
        {
            tentativa.motivo = texto ("o driver não criou o dispositivo");
            soPorTaxa = soPorEntrada = false;
        }
        else if (taxas.isEmpty())
        {
            // O driver nem iniciou (desligado ou em uso), e quem sabe o motivo e o open().
            const auto erro = aparelho->open ({}, {}, taxaDoProjeto, pedido.bloco);
            tentativa.motivo = erro.isNotEmpty() ? erro : texto ("o driver não respondeu");
            aparelho->close();
            soPorTaxa = soPorEntrada = false;
        }
        // No WASAPI a lista de taxas do JUCE não é completa: no compartilhado ele lista só a
        // taxa do Windows, mas abre em outra com a conversão do próprio Windows, e no exclusivo
        // testa as outras só com o formato da taxa atual. Lá vale tentar antes de recusar.
        else if (! taxas.contains (taxaDoProjeto) && nome.caminho == Caminho::asio)
        {
            tentativa.motivo = semTaxaDoProjeto (taxas);
            soPorEntrada = false;
        }
        else
        {
            const auto listada = taxas.contains (taxaDoProjeto);
            soPorEntrada = false;
            bool abriu = false;

            for (const auto bloco : blocosATentar (aparelho->getAvailableBufferSizes(), pedido.bloco, nome.caminho))
            {
                const auto erro = aparelho->open (ateDoisCanais (aparelho->getInputChannelNames()),
                                                  ateDoisCanais (aparelho->getOutputChannelNames()),
                                                  taxaDoProjeto, bloco);

                if (erro.isNotEmpty())
                {
                    tentativa.motivo = erro;
                    // Fora da lista, a taxa só pode ser a causa no exclusivo: no compartilhado o
                    // Windows converte, e a recusa é por outro motivo.
                    soPorTaxa = soPorTaxa && ! listada && nome.caminho == Caminho::exclusivo;
                    continue;
                }

                if (std::abs (aparelho->getCurrentSampleRate() - taxaDoProjeto) > 1.0)
                {
                    tentativa.motivo = "abriu a " + juce::String (aparelho->getCurrentSampleRate()) + " Hz";
                    aparelho->close();
                    break;
                }

                abriu = true;
                break;
            }

            if (abriu)
            {
                tentativa.motivo.clear();
                subida.tentativas.push_back (tentativa);
                subida.caminho = nome.caminho;

                if (nome.caminho == Caminho::asio)
                {
                    // O ASIO e o mesmo aparelho que o Windows lista por conta propria.
                    for (const auto& outro : placa->caminhos)
                    {
                        if (outro.caminho != Caminho::asio)
                        {
                            acrescentarNome (subida.nomesNoWindows, outro.saida);
                            acrescentarNome (subida.nomesNoWindows, outro.entrada);
                        }
                    }
                }
                else
                {
                    acrescentarNome (subida.nomesNoWindows, nome.saida);
                    acrescentarNome (subida.nomesNoWindows, entrada);
                }

                subida.placa = std::move (aparelho);
                return subida;
            }

            if (nome.caminho == Caminho::compartilhado)
                tentativa.motivo << texto (". Feche outros programas que usem a placa e veja se o Windows "
                                           "libera o microfone");
            else if (! listada)
                tentativa.motivo = semTaxaDoProjeto (taxas)
                                   + texto (". Mude para 48000 Hz em Reprodução e em Gravação, no som do Windows")
                                   + " (ao tentar mesmo assim: " + tentativa.motivo + ")";
        }

        // O aparelho e destruido antes do proximo degrau (o ASIO exige).
        aparelho.reset();
        subida.tentativas.push_back (tentativa);
    }

    subida.erro = subida.tentativas.empty() || soPorEntrada ? "placa_nao_achada"
                                            : (soPorTaxa ? "taxa_indisponivel" : "placa_ocupada");
    return subida;
}

} // namespace homedaw
