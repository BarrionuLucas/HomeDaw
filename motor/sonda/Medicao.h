// SPDX-License-Identifier: AGPL-3.0-only
// A medicao de latencia: abre a placa 5 vezes e toca os 5 pulsos em cada uma.
#pragma once

#include "nucleo/MedidorDeLatencia.h"
#include "placa/Placa.h"
#include "sonda/Som.h"

#include <vector>

namespace homedaw
{

/** Uma maquina de estados na thread principal: chame passo() a cada poucos decimos de
    segundo, junto com Placa::vigiar(). */
class Medicao
{
public:
    static constexpr int aberturas = 5;
    static constexpr int prazoPorAbertura = 15000; // ms

    struct Resultado
    {
        std::vector<MedidorDeLatencia::Latencia> medidas; // uma por abertura
        int amostras = 0;  // mediana das 5 medianas
        int variacao = 0;  // maior menos menor mediana
        juce::String erro; // vazio se deu certo
    };

    Medicao (Placa& placa, Som& som);
    ~Medicao();

    void comecar (const Pedido& pedido);
    void passo (std::uint32_t agora);
    void cancelar (const juce::String& motivo);

    bool andando() const noexcept { return fase != Fase::parada; }
    int feitas() const noexcept { return (int) resultado.medidas.size(); }
    const Resultado& ultimo() const noexcept { return resultado; }

private:
    enum class Fase { parada, abrir, acomodar, medir };

    void terminar (const juce::String& erro);

    Placa& placa;
    Som& som;
    MedidorDeLatencia medidor;
    Pedido pedido;
    Resultado resultado;
    Fase fase = Fase::parada;
    std::uint32_t prazo = 0;
};

} // namespace homedaw
