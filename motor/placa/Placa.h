// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "placa/Escada.h"

#include <atomic>

namespace homedaw
{

/** A placa aberta. Usa AudioIODeviceType direto, sem AudioDeviceManager, que pula sozinho
    para outro dispositivo quando a placa some. Se ela sumir, a Placa fecha, avisa uma vez e
    passa a procurar a cada 2 s. Reabrir e decisao da pessoa.

    abrir, fechar, vigiar e listar so na thread de mensagens do JUCE: e nela que os drivers
    reiniciam e que o COM do Windows esta iniciado.

    O Windows nem sempre conta que o cabo saiu (ver docs/notas-tecnicas.md), por isso a perda
    tem varios sinais: erro, parada ou reinicio que ninguem pediu, outra taxa, o nome fora da
    lista do Windows, silencio, e som chegando muito devagar ou muito depressa.
*/
class Placa final : private juce::AudioIODeviceCallback
{
public:
    static constexpr int tempoSemSom = 2000;         // ms
    static constexpr int janelaDoRitmo = 2000;       // ms
    static constexpr int entreConferencias = 1000;   // ms, da lista do Windows
    static constexpr int entreProcuras = 2000;       // ms

    /** Prazos que os testes encurtam ou zeram. */
    struct Prazos
    {
        int acomodacao = 2000;                    // ms depois de abrir em que o driver pode reiniciar
        int conferencia = entreConferencias;      // ms entre duas olhadas na lista do Windows
    };

    /** Chamado na thread principal, de dentro de vigiar(). */
    class Avisos
    {
    public:
        virtual ~Avisos() = default;
        virtual void placaSumiu (const juce::String& nome, const juce::String& motivo) = 0; // ja fechada
        virtual void placaVoltou (const juce::String& nome) = 0;
    };

    struct Aberta
    {
        juce::String nome;
        Caminho caminho = Caminho::compartilhado;
        double taxa = 0.0;
        int bloco = 0;
        int bits = 0;
        int latenciaEntrada = 0;
        int latenciaSaida = 0;
        juce::Array<double> taxas;
        juce::Array<int> blocos;
        juce::StringArray entradas, saidas;
    };

    Placa (std::vector<TipoNoCaminho> tipos, Avisos& avisos, Prazos prazos = { 2000, entreConferencias });
    ~Placa() override;

    std::vector<PlacaListada> listar() { return listarPlacas (tipos); }

    /** Fecha a que estiver aberta, sobe a escada e liga o som no cliente. A mensagem de erro
        e um codigo do contrato; os detalhes ficam em tentativas(). Se nao abrir, a procura
        por uma placa que sumiu continua. */
    juce::Result abrir (const Pedido& pedido, juce::AudioIODeviceCallback& cliente);

    void fechar();

    const std::vector<Tentativa>& tentativas() const noexcept { return ultimasTentativas; }
    std::optional<Aberta> aberta() const { return dados; }

    /** Falso logo depois de abrir, enquanto o driver ainda pode reiniciar por causa da taxa
        pedida. Nao grave nem meca antes disto. */
    bool acomodada (std::uint32_t agora) const noexcept;

    /** Pode ser chamado da thread de audio, com o som ligado. -1 se a placa nao conta. */
    int xruns() const noexcept { return aparelho != nullptr ? aparelho->getXRunCount() : -1; }

    /** Chame a cada poucos decimos de segundo com juce::Time::getMillisecondCounter(). */
    void vigiar (std::uint32_t agora);

private:
    void audioDeviceIOCallbackWithContext (const float* const* entradas, int numEntradas,
                                           float* const* saidas, int numSaidas, int amostras,
                                           const juce::AudioIODeviceCallbackContext& contexto) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String& mensagem) override;

    void encerrar();
    juce::String motivoDaPerda (std::uint32_t agora);
    void procurar();
    juce::StringArray nomesDoWindows();
    void anotarSumidos (const juce::StringArray& vistos);
    bool deVolta (const juce::String& nome, const juce::StringArray& vistos) const;

    std::vector<TipoNoCaminho> tipos;
    Avisos& avisos;
    const Prazos prazos;
    std::unique_ptr<juce::AudioIODevice> aparelho;
    juce::AudioIODeviceCallback* cliente = nullptr;
    std::optional<Aberta> dados;
    std::vector<Tentativa> ultimasTentativas;

    // Thread principal.
    juce::StringArray nomesDaPlaca;   // como o Windows a chama; vazio se so existe no ASIO
    std::vector<juce::StringArray> ultimasListas; // o que o Windows viu nas ultimas olhadas
    juce::StringArray nomesDeAntes;   // o que ele via pouco antes da perda
    juce::StringArray sumidos;        // desses, o que deixou de ver depois
    int ausencias = 0;                // olhadas seguidas sem a placa na lista
    std::uint32_t proximaConferencia = 0;
    std::uint32_t marcaDoRitmo = 0;
    std::int64_t entreguesNaMarca = 0;
    juce::String procurando;          // nome da placa que sumiu
    std::uint32_t proximaProcura = 0;

    // Escritos pelo som, lidos em vigiar().
    std::atomic<std::uint32_t> ultimaChamada { 0 };
    std::atomic<std::int64_t> entregues { 0 };
    std::atomic<bool> disparou { false };
    std::atomic<bool> paradaPedida { false };
    std::atomic<bool> parouSozinha { false };
    std::atomic<bool> recomecou { false };
    std::atomic<bool> deuErro { false };
    std::atomic<std::uint32_t> abertaEm { 0 };
    std::atomic<bool> parouAcomodando { false };
    std::atomic<bool> recontar { false }; // o driver reiniciou e o ritmo comeca de novo

    // So a thread de audio, preparados antes de o som comecar.
    std::uint32_t marcaDoDisparo = 0;
    std::int64_t amostrasDesdeAMarca = 0;
    std::int64_t limiteDoDisparo = 0;
};

/** Os tipos de driver desta maquina. Fora do Windows, so a placa falsa. */
std::vector<TipoNoCaminho> tiposDoSistema();

} // namespace homedaw
