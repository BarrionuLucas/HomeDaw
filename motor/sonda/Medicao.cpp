// SPDX-License-Identifier: AGPL-3.0-only

#include "sonda/Medicao.h"

#include <algorithm>

namespace homedaw
{

Medicao::Medicao (Placa& p, Som& s)
    : placa (p), som (s)
{
}

Medicao::~Medicao()
{
    som.medir (nullptr);
}

void Medicao::comecar (const Pedido& novo)
{
    pedido = novo;
    resultado = {};
    fase = Fase::abrir;
}

void Medicao::passo (std::uint32_t agora)
{
    if (fase == Fase::parada)
        return;

    if (fase == Fase::abrir)
    {
        som.medir (nullptr);
        placa.fechar(); // so com a placa fechada da para preparar o medidor
        medidor.preparar (taxaDoProjeto);

        if (const auto aberta = placa.abrir (pedido, som); aberta.failed())
        {
            terminar (aberta.getErrorMessage());
            return;
        }

        prazo = agora + prazoPorAbertura;
        fase = Fase::acomodar;
        return;
    }

    if (! placa.aberta())
    {
        terminar (juce::String::fromUTF8 ("a placa sumiu durante a medição"));
        return;
    }

    if (fase == Fase::acomodar)
    {
        if (placa.acomodada (agora))
        {
            som.medir (&medidor);
            fase = Fase::medir;
        }
    }
    else if (medidor.terminou())
    {
        som.medir (nullptr);
        const auto medida = medidor.analisar();

        if (! medida)
        {
            terminar ("sinal_nao_achado");
            return;
        }

        resultado.medidas.push_back (*medida);

        if (feitas() == aberturas)
            terminar ({});
        else
            fase = Fase::abrir;

        return;
    }

    if ((std::int32_t) (agora - prazo) >= 0)
        terminar (juce::String::fromUTF8 ("a placa não respondeu a tempo"));
}

void Medicao::cancelar (const juce::String& motivo)
{
    if (andando())
        terminar (motivo);
}

void Medicao::terminar (const juce::String& erro)
{
    som.medir (nullptr);
    fase = Fase::parada;
    resultado.erro = erro;

    if (erro.isNotEmpty())
        return;

    std::vector<int> medianas;

    for (const auto& m : resultado.medidas)
        medianas.push_back (m.amostras);

    std::sort (medianas.begin(), medianas.end());
    resultado.amostras = medianas[medianas.size() / 2];
    resultado.variacao = medianas.back() - medianas.front();
}

} // namespace homedaw
