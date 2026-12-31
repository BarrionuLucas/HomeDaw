// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <atomic>
#include <optional>
#include <vector>

namespace homedaw
{

/** Mede quanto o som demora para sair pela placa e voltar, com um cabo da saida na entrada.

    Toca 5 varreduras de 200 a 8000 Hz, grava o que volta e acha cada uma por correlacao.
    preparar e analisar sao da thread principal; processar e da thread de audio.
*/
class MedidorDeLatencia
{
public:
    static constexpr int pulsos = 5;

    struct Latencia
    {
        int amostras = 0;  // mediana
        int variacao = 0;  // maior menos menor
        int validos = 0;
    };

    /** Com o audio parado. Aloca tudo que a medida vai usar e volta para o comeco. */
    void preparar (double taxa);

    /** Thread de audio. Escreve os pulsos em saida e guarda entrada (que pode ser nula). */
    void processar (const float* entrada, float* saida, int amostras) noexcept;

    bool terminou() const noexcept { return pronto.load(); }

    /** Depois de terminou(). Vazio quer dizer sinal_nao_achado. */
    std::optional<Latencia> analisar() const;

private:
    std::vector<float> pulso;
    std::vector<float> gravado;
    int espera = 0;
    int intervalo = 0;
    std::size_t posicao = 0;
    std::atomic<bool> pronto { false };
};

} // namespace homedaw
