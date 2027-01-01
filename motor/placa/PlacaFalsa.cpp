// SPDX-License-Identifier: AGPL-3.0-only

#include "placa/PlacaFalsa.h"

#include <cmath>

namespace homedaw
{

TipoFalso::TipoFalso (const juce::String& nome, bool s)
    : juce::AudioIODeviceType (nome), separados (s)
{
}

void TipoFalso::acrescentar (AparelhoFalso aparelho)
{
    auto estado = std::make_shared<EstadoFalso>();
    estado->aparelho = std::move (aparelho);
    aparelhos.push_back (std::move (estado));
}

std::shared_ptr<EstadoFalso> TipoFalso::achar (const juce::String& nome) const
{
    for (const auto& a : aparelhos)
        if (a->aparelho.saida == nome || a->aparelho.entrada == nome)
            return a;

    return nullptr;
}

void TipoFalso::sumir (const juce::String& nome, bool comErro)
{
    if (auto a = achar (nome))
    {
        a->comErro = comErro;
        a->presente = false;
    }
}

void TipoFalso::voltar (const juce::String& nome)
{
    if (auto a = achar (nome))
    {
        a->presente = true;
        a->naLista = true;
    }
}

void TipoFalso::esconder (const juce::String& nome)
{
    if (auto a = achar (nome))
        a->naLista = false;
}

void TipoFalso::mudarRitmo (const juce::String& nome, int intervalo)
{
    if (auto a = achar (nome))
        a->intervalo = intervalo;
}

void TipoFalso::reiniciar (const juce::String& nome, double taxa)
{
    if (auto a = achar (nome))
        a->reiniciarEm = taxa;
}

void TipoFalso::scanForDevices()
{
    nomesDeSaida.clear();
    nomesDeEntrada.clear();

    for (const auto& a : aparelhos)
    {
        if (! a->naLista.load() || (! a->presente.load() && ! a->aparelho.ficaNaLista))
            continue;

        if (a->aparelho.saida.isNotEmpty())
            nomesDeSaida.add (a->aparelho.saida);

        if (a->aparelho.entrada.isNotEmpty())
            nomesDeEntrada.add (a->aparelho.entrada);
    }
}

juce::StringArray TipoFalso::getDeviceNames (bool entradas) const
{
    return entradas && separados ? nomesDeEntrada : nomesDeSaida;
}

int TipoFalso::getIndexOfDevice (juce::AudioIODevice* device, bool entradas) const
{
    return device != nullptr ? getDeviceNames (entradas).indexOf (device->getName()) : -1;
}

juce::AudioIODevice* TipoFalso::createDevice (const juce::String& saida, const juce::String& entrada)
{
    const auto nome = saida.isNotEmpty() ? saida : entrada;
    auto estado = achar (nome);

    // O ASIO cria o objeto mesmo sem o aparelho; so o open() reclama.
    if (estado == nullptr || (! estado->presente.load() && estado->aparelho.naoInicia.isEmpty()))
        return nullptr;

    return new PlacaFalsa (nome, getTypeName(), std::move (estado));
}

PlacaFalsa::PlacaFalsa (const juce::String& nome, const juce::String& tipo, std::shared_ptr<EstadoFalso> e)
    : juce::AudioIODevice (nome, tipo), juce::Thread ("HomeDaw placa falsa"), estado (std::move (e))
{
}

PlacaFalsa::~PlacaFalsa()
{
    close();
}

juce::String PlacaFalsa::open (const juce::BigInteger& entradas, const juce::BigInteger& saidas,
                               double novaTaxa, int novoBloco)
{
    close();

    if (estado->aparelho.naoInicia.isNotEmpty())
        return estado->aparelho.naoInicia;

    if (estado->aparelho.erroAoAbrir.isNotEmpty())
        return estado->aparelho.erroAoAbrir;

    if (estado->aparelho.blocosRecusados.contains (novoBloco))
        return "bloco recusado";

    if (! estado->aparelho.taxas.contains (novaTaxa) && ! estado->aparelho.taxasSemListar.contains (novaTaxa))
        return "taxa recusada";

    canaisDeEntrada = entradas;
    canaisDeSaida = saidas;
    taxa = novaTaxa;
    bloco = novoBloco;
    atraso = juce::jmax (estado->aparelho.atraso, novoBloco);
    aberta = true;
    return {};
}

void PlacaFalsa::close()
{
    stop();
    aberta = false;
}

void PlacaFalsa::start (juce::AudioIODeviceCallback* novo)
{
    if (! aberta || novo == nullptr)
        return;

    stop();
    callback = novo;
    callback->audioDeviceAboutToStart (this);
    startThread (juce::Thread::Priority::high);
}

void PlacaFalsa::stop()
{
    if (callback == nullptr)
        return;

    stopThread (2000);
    auto* antigo = callback;
    callback = nullptr;
    antigo->audioDeviceStopped();
}

void PlacaFalsa::run()
{
    const auto numEntradas = canaisDeEntrada.countNumberOfSetBits();
    const auto numSaidas = canaisDeSaida.countNumberOfSetBits();

    juce::AudioBuffer<float> entrada (juce::jmax (1, numEntradas), bloco);
    juce::AudioBuffer<float> saida (juce::jmax (1, numSaidas), bloco);
    juce::AudioBuffer<float> historico (saida.getNumChannels(), atraso + bloco);
    historico.clear();

    const auto duracao = 1000.0 * bloco / taxa.load();
    auto comeco = juce::Time::getMillisecondCounterHiRes();
    std::int64_t posicao = 0;
    bool avisou = false;

    for (std::int64_t n = 0; ! threadShouldExit(); ++n)
    {
        if (const auto intervalo = estado->intervalo.load(); intervalo > 0)
        {
            wait (intervalo);
        }
        else if (intervalo < 0)
        {
            auto falta = comeco + (double) n * duracao - juce::Time::getMillisecondCounterHiRes();

            // Uma placa de verdade perde o que atrasou, em vez de correr atras.
            if (falta < -200.0)
            {
                comeco -= falta;
                falta = 0.0;
            }

            if (falta > 0.0)
                wait ((int) std::ceil (falta));
        }

        if (! estado->presente.load())
        {
            if (estado->comErro.load() && ! avisou)
            {
                callback->audioDeviceError ("o aparelho foi removido");
                avisou = true;
            }

            continue;
        }

        if (const auto nova = estado->reiniciarEm.exchange (0.0); nova > 0.0)
        {
            callback->audioDeviceStopped();
            taxa = nova;
            callback->audioDeviceAboutToStart (this);
        }

        // Entrada: a saida de `atraso` amostras atras.
        for (int c = 0; c < entrada.getNumChannels(); ++c)
        {
            const auto canal = juce::jmin (c, historico.getNumChannels() - 1);

            for (int i = 0; i < bloco; ++i)
            {
                const auto de = posicao + i - atraso;
                entrada.setSample (c, i, de >= 0 ? historico.getSample (canal, (int) (de % historico.getNumSamples()))
                                                 : 0.0f);
            }
        }

        saida.clear();
        callback->audioDeviceIOCallbackWithContext (entrada.getArrayOfReadPointers(), numEntradas,
                                                    saida.getArrayOfWritePointers(), numSaidas, bloco, {});

        for (int c = 0; c < historico.getNumChannels(); ++c)
            for (int i = 0; i < bloco; ++i)
                historico.setSample (c, (int) ((posicao + i) % historico.getNumSamples()), saida.getSample (c, i));

        posicao += bloco;
    }
}

} // namespace homedaw
