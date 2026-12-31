// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace homedaw
{

/** Conta os blocos em que o som falhou e mede quanto tempo o processamento leva.

    A thread de audio chama comecoDoBloco e fimDoBloco; qualquer thread le e zera.
    Um bloco conta no maximo uma falha: chegou tarde, demorou demais ou a placa
    avisou de um xrun. O tempo vem de fora, em segundos, para o teste usar um relogio falso.
*/
class DetectorDeFalhas
{
public:
    /** Nos primeiros 2 s a placa ainda esta se acertando: atraso nao conta. */
    static constexpr double aquecimento = 2.0;

    struct Tempos // em milissegundos
    {
        double media = 0.0;
        double p99 = 0.0;
        double maximo = 0.0;
        std::uint64_t blocos = 0;
    };

    /** Com o audio parado. */
    void preparar (double taxa) noexcept;

    void comecoDoBloco (double agora, int amostras) noexcept;

    /** xruns e AudioIODevice::getXRunCount(); negativo quer dizer que a placa nao conta. */
    void fimDoBloco (double agora, int xruns) noexcept;

    void zerar() noexcept;
    int falhas() const noexcept { return contagem.load(); }
    Tempos tempos() const noexcept;

private:
    static constexpr int faixas = 4096;
    static constexpr double larguraDaFaixa = 10.0e-6; // 10 us: vai ate 40 ms

    double taxa = 48000.0;
    double primeiroComeco = -1.0;
    double comecoAtual = 0.0;
    double duracaoAnterior = 0.0;
    double duracaoAtual = 0.0;
    int xrunsAntes = -1;
    bool falhouNesteBloco = false;

    std::atomic<int> contagem { 0 };
    std::atomic<std::uint64_t> blocos { 0 };
    std::atomic<double> soma { 0.0 };
    std::atomic<double> maior { 0.0 };
    std::array<std::atomic<std::uint32_t>, faixas> tabela {};
};

} // namespace homedaw
