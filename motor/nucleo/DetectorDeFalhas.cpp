// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/DetectorDeFalhas.h"

#include <algorithm>
#include <cmath>

namespace homedaw
{

void DetectorDeFalhas::preparar (double novaTaxa) noexcept
{
    taxa = novaTaxa > 0.0 ? novaTaxa : 48000.0;
    primeiroComeco = -1.0;
    duracaoAnterior = 0.0;
    xrunsAntes = -1;
    zerar();
}

void DetectorDeFalhas::zerar() noexcept
{
    contagem.store (0);
    blocos.store (0);
    soma.store (0.0);
    maior.store (0.0);

    for (auto& faixa : tabela)
        faixa.store (0, std::memory_order_relaxed);
}

void DetectorDeFalhas::comecoDoBloco (double agora, int amostras) noexcept
{
    falhouNesteBloco = false;
    duracaoAtual = amostras / taxa;

    if (primeiroComeco < 0.0)
        primeiroComeco = agora;
    else if (agora - primeiroComeco > aquecimento && agora - comecoAtual > 1.5 * duracaoAnterior)
        falhouNesteBloco = true;

    comecoAtual = agora;
    duracaoAnterior = duracaoAtual;
}

void DetectorDeFalhas::fimDoBloco (double agora, int xruns) noexcept
{
    const auto levou = std::max (0.0, agora - comecoAtual);

    if (levou > duracaoAtual)
        falhouNesteBloco = true;

    if (xruns >= 0)
    {
        if (xrunsAntes >= 0 && xruns > xrunsAntes)
            falhouNesteBloco = true;

        xrunsAntes = xruns;
    }

    if (falhouNesteBloco)
        contagem.fetch_add (1);

    const auto faixa = std::min (faixas - 1, (int) (levou / larguraDaFaixa));
    tabela[(size_t) faixa].fetch_add (1, std::memory_order_relaxed);
    blocos.fetch_add (1);
    soma.fetch_add (levou); // zerar() de outra thread nao se perde

    if (levou > maior.load())
        maior.store (levou);
}

DetectorDeFalhas::Tempos DetectorDeFalhas::tempos() const noexcept
{
    Tempos t;
    t.blocos = blocos.load();

    if (t.blocos == 0)
        return t;

    t.media = 1000.0 * soma.load() / (double) t.blocos;
    t.maximo = 1000.0 * maior.load();

    const auto alvo = (std::uint64_t) std::ceil (0.99 * (double) t.blocos);
    std::uint64_t acumulado = 0;

    for (int i = 0; i < faixas; ++i)
    {
        acumulado += tabela[(size_t) i].load (std::memory_order_relaxed);

        if (acumulado >= alvo)
        {
            // A borda de cima da faixa, sem passar do maior valor visto.
            t.p99 = std::min (t.maximo, 1000.0 * (i + 1) * larguraDaFaixa);
            return t;
        }
    }

    t.p99 = t.maximo;
    return t;
}

} // namespace homedaw
