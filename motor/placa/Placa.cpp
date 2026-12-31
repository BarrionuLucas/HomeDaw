// SPDX-License-Identifier: AGPL-3.0-only

#include "placa/Placa.h"
#include "placa/PlacaFalsa.h"

#include <algorithm>
#include <cmath>

namespace homedaw
{
namespace
{
/** Janela em que se conta se o som esta chegando depressa demais. */
constexpr std::uint32_t janelaDoDisparo = 500; // ms

/** Quantas olhadas na lista do Windows contam como "pouco antes da perda". */
constexpr std::size_t listasGuardadas = 4;

/** Uma leitura que falha devolve a lista vazia: so duas ausencias seguidas valem. */
constexpr int ausenciasParaPerder = 2;

bool jaPassou (std::uint32_t agora, std::uint32_t quando) noexcept
{
    return (std::int32_t) (agora - quando) >= 0;
}
} // namespace

Placa::Placa (std::vector<TipoNoCaminho> t, Avisos& a, Prazos p)
    : tipos (std::move (t)), avisos (a), prazos (p)
{
}

Placa::~Placa()
{
    encerrar();
}

juce::Result Placa::abrir (const Pedido& pedido, juce::AudioIODeviceCallback& novoCliente)
{
    encerrar();

    auto subida = abrirPelaEscada (tipos, pedido);
    ultimasTentativas = std::move (subida.tentativas);

    if (subida.placa == nullptr)
        return juce::Result::fail (subida.erro);

    procurando.clear();
    aparelho = std::move (subida.placa);
    cliente = &novoCliente;

    Aberta a;
    a.nome = pedido.nome;
    a.caminho = subida.caminho;
    a.taxa = aparelho->getCurrentSampleRate();
    a.bloco = aparelho->getCurrentBufferSizeSamples();
    a.bits = aparelho->getCurrentBitDepth();
    a.latenciaEntrada = aparelho->getInputLatencyInSamples();
    a.latenciaSaida = aparelho->getOutputLatencyInSamples();
    a.taxas = aparelho->getAvailableSampleRates();
    a.blocos = aparelho->getAvailableBufferSizes();
    a.entradas = aparelho->getInputChannelNames();
    a.saidas = aparelho->getOutputChannelNames();
    dados = a;

    nomesDaPlaca = subida.nomesNoWindows;
    ultimasListas = { nomesDoWindows() };
    sumidos.clear();
    ausencias = 0;

    paradaPedida = false;
    parouSozinha = false;
    recomecou = false;
    deuErro = false;
    disparou = false;
    parouAcomodando = false;
    recontar = false;
    entregues = 0;
    entreguesNaMarca = 0;
    limiteDoDisparo = (std::int64_t) (a.taxa * 1.5); // 1,5 s de som em meio segundo

    const auto agora = juce::Time::getMillisecondCounter();
    marcaDoRitmo = agora;
    proximaConferencia = agora + (std::uint32_t) prazos.conferencia;
    ultimaChamada = agora;
    abertaEm = agora;
    aparelho->start (this);

    return juce::Result::ok();
}

bool Placa::acomodada (std::uint32_t agora) const noexcept
{
    return aparelho != nullptr && (std::int32_t) (agora - abertaEm.load()) >= prazos.acomodacao;
}

void Placa::fechar()
{
    procurando.clear();
    encerrar();
}

void Placa::encerrar()
{
    if (aparelho != nullptr)
    {
        paradaPedida = true;
        aparelho->stop(); // so volta quando nao ha mais chamada de audio
        aparelho->close();
        aparelho.reset();
    }

    cliente = nullptr;
    dados.reset();
}

juce::StringArray Placa::nomesDoWindows()
{
    juce::StringArray nomes;

    for (auto& t : tipos)
    {
        if (t.caminho == Caminho::asio)
            continue; // o ASIO lista o driver mesmo sem o aparelho

        t.tipo->scanForDevices();

        for (const auto entradas : { false, true })
            for (const auto& nome : t.tipo->getDeviceNames (entradas))
                nomes.addIfNotAlreadyThere (nome);
    }

    return nomes;
}

juce::String Placa::motivoDaPerda (std::uint32_t agora)
{
    if (recontar.exchange (false))
    {
        marcaDoRitmo = agora;
        entreguesNaMarca = entregues.load();
    }

    if (deuErro.load())
        return "a placa deu erro";

    if (std::abs (dados->taxa - taxaDoProjeto) > 1.0)
        return "a placa saiu de 48000 Hz";

    if (recomecou.load())
        return "o driver reiniciou a placa";

    if (parouSozinha.load())
        return "a placa parou sozinha";

    if (jaPassou (agora, proximaConferencia))
    {
        proximaConferencia = agora + (std::uint32_t) prazos.conferencia;

        const auto vistos = nomesDoWindows();

        ultimasListas.push_back (vistos);

        if (ultimasListas.size() > listasGuardadas)
            ultimasListas.erase (ultimasListas.begin());

        if (! nomesDaPlaca.isEmpty())
        {
            const auto aindaVisto = [&vistos] (const juce::String& n) { return vistos.contains (n); };

            // No ASIO so vale sumir tudo; no WASAPI basta sumir um dos lados em uso.
            const auto saiu = dados->caminho == Caminho::asio
                                  ? std::none_of (nomesDaPlaca.begin(), nomesDaPlaca.end(), aindaVisto)
                                  : ! std::all_of (nomesDaPlaca.begin(), nomesDaPlaca.end(), aindaVisto);

            ausencias = saiu ? ausencias + 1 : 0;

            if (ausencias >= ausenciasParaPerder)
                return "o Windows deixou de ver a placa";
        }
    }

    if (disparou.load())
        return "a placa disparou e mandou som demais";

    if ((std::int32_t) (agora - ultimaChamada.load()) > tempoSemSom)
        return "a placa ficou 2 s sem responder";

    if (const auto passou = (std::int32_t) (agora - marcaDoRitmo); passou >= janelaDoRitmo)
    {
        const auto chegaram = entregues.load() - entreguesNaMarca;
        marcaDoRitmo = agora;
        entreguesNaMarca += chegaram;

        if ((double) chegaram < 0.5 * dados->taxa * passou / 1000.0)
            return "a placa entregou menos da metade do som";
    }

    return {};
}

void Placa::vigiar (std::uint32_t agora)
{
    if (aparelho != nullptr)
    {
        dados->taxa = aparelho->getCurrentSampleRate();
        dados->bloco = aparelho->getCurrentBufferSizeSamples();
        dados->latenciaEntrada = aparelho->getInputLatencyInSamples();
        dados->latenciaSaida = aparelho->getOutputLatencyInSamples();

        const auto motivo = motivoDaPerda (agora);

        if (motivo.isNotEmpty())
        {
            const auto nome = dados->nome;
            encerrar();

            procurando = nome;
            proximaProcura = agora + entreProcuras;

            nomesDeAntes.clear();

            for (const auto& lista : ultimasListas)
                for (const auto& visto : lista)
                    nomesDeAntes.addIfNotAlreadyThere (visto);

            sumidos.clear();
            anotarSumidos (nomesDoWindows());
            avisos.placaSumiu (nome, motivo);
        }

        return;
    }

    if (procurando.isNotEmpty() && jaPassou (agora, proximaProcura))
    {
        proximaProcura = agora + entreProcuras;
        procurar();
    }
}

void Placa::anotarSumidos (const juce::StringArray& vistos)
{
    for (const auto& nome : nomesDeAntes)
        if (! vistos.contains (nome))
            sumidos.addIfNotAlreadyThere (nome);
}

bool Placa::deVolta (const juce::String& nome, const juce::StringArray& vistos) const
{
    if (vistos.contains (nome))
        return true;

    // Em outra porta USB o Windows poe um numero no nome. So vale um nome que nao existia.
    const auto simples = nomeSemNumeros (nome);

    return std::any_of (vistos.begin(), vistos.end(), [this, &simples] (const juce::String& visto)
    {
        return ! nomesDeAntes.contains (visto) && nomeSemNumeros (visto).equalsIgnoreCase (simples);
    });
}

void Placa::procurar()
{
    const auto vistos = nomesDoWindows();
    anotarSumidos (vistos);

    const auto presente = [this, &vistos] (const juce::String& nome) { return deVolta (nome, vistos); };

    // Uma placa que so existe no ASIO nao tem nome conhecido no Windows: vale voltar algo
    // que sumiu junto com ela. Se nada sumiu, nunca avisa, e a pessoa abre quando quiser.
    const auto voltou = nomesDaPlaca.isEmpty()
                            ? std::any_of (sumidos.begin(), sumidos.end(), presente)
                            : std::all_of (nomesDaPlaca.begin(), nomesDaPlaca.end(), presente);

    if (voltou)
    {
        const auto nome = procurando;
        procurando.clear();
        avisos.placaVoltou (nome);
    }
}

void Placa::audioDeviceIOCallbackWithContext (const float* const* entradas, int numEntradas,
                                              float* const* saidas, int numSaidas, int amostras,
                                              const juce::AudioIODeviceCallbackContext& contexto)
{
    const auto agora = juce::Time::getMillisecondCounter();
    ultimaChamada.store (agora, std::memory_order_relaxed);

    // Um aparelho que sumiu pode chamar sem parar: isto percebe antes de encher a gravacao.
    if (agora - marcaDoDisparo >= janelaDoDisparo)
    {
        marcaDoDisparo = agora;
        amostrasDesdeAMarca = 0;
    }

    amostrasDesdeAMarca += amostras;

    if (amostrasDesdeAMarca > limiteDoDisparo)
        disparou.store (true);

    // Depois de um reinicio ou disparo o take ja acabou: nada mais chega ao cliente.
    if (disparou.load (std::memory_order_relaxed) || parouSozinha.load (std::memory_order_relaxed))
    {
        for (int c = 0; c < numSaidas; ++c)
            if (saidas[c] != nullptr)
                juce::FloatVectorOperations::clear (saidas[c], amostras);

        return;
    }

    entregues.fetch_add (amostras, std::memory_order_relaxed);
    cliente->audioDeviceIOCallbackWithContext (entradas, numEntradas, saidas, numSaidas, amostras, contexto);
}

void Placa::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const auto agora = juce::Time::getMillisecondCounter();
    ultimaChamada.store (agora, std::memory_order_relaxed);
    marcaDoDisparo = agora;
    amostrasDesdeAMarca = 0;

    // O driver parou e voltou sozinho (o ASIO faz isso ao mexerem no painel dele): o som
    // pulou um trecho, e isso conta como perda. Logo depois de abrir nao: e o driver
    // reagindo a taxa que pedimos, e ainda nao ha o que perder.
    if (parouSozinha.load())
    {
        if (! parouAcomodando.load())
        {
            recomecou = true;
            return;
        }

        parouSozinha = false;
        recontar = true;
    }

    cliente->audioDeviceAboutToStart (device);
}

void Placa::audioDeviceStopped()
{
    if (parouSozinha.load())
        return; // o cliente ja soube

    if (! paradaPedida.load())
    {
        parouAcomodando = (std::int32_t) (juce::Time::getMillisecondCounter() - abertaEm.load())
                              < prazos.acomodacao;
        parouSozinha = true;
    }

    if (cliente != nullptr)
        cliente->audioDeviceStopped();
}

void Placa::audioDeviceError (const juce::String& mensagem)
{
    // Pode vir de qualquer thread: so marca, quem age e vigiar().
    deuErro = true;

    if (cliente != nullptr)
        cliente->audioDeviceError (mensagem);
}

std::vector<TipoNoCaminho> tiposDoSistema()
{
    std::vector<TipoNoCaminho> tipos;

    const auto por = [&tipos] (Caminho caminho, juce::AudioIODeviceType* tipo)
    {
        if (tipo != nullptr)
            tipos.push_back ({ caminho, std::unique_ptr<juce::AudioIODeviceType> (tipo) });
    };

   #if JUCE_WINDOWS
    por (Caminho::asio, juce::AudioIODeviceType::createAudioIODeviceType_ASIO());
    por (Caminho::exclusivo,
         juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::exclusive));
    por (Caminho::compartilhado,
         juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
   #else
    AparelhoFalso aparelho;
    aparelho.saida = aparelho.entrada = "Placa falsa";

    auto falso = std::make_unique<TipoFalso>();
    falso->acrescentar (aparelho);
    por (Caminho::compartilhado, falso.release());
   #endif

    return tipos;
}

} // namespace homedaw
