// SPDX-License-Identifier: AGPL-3.0-only
// Instrumento de mentira dos testes, com 16 saidas estereo e uma janela.
//
// Cada nota a partir da 36 acende uma unica amostra na saida dela, para o teste saber
// em que amostra e em que saida ela caiu. O estado guarda quantas notas tocou e o que
// o programa disse sobre a posicao da musica no ultimo bloco.

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

class KitFalso final : public juce::AudioProcessor
{
public:
    static constexpr int primeiraNota = 36;
    static constexpr int numSaidas = 16;

    KitFalso() : AudioProcessor (criarSaidas()) {}

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();

        if (auto* cabeca = getPlayHead())
        {
            if (const auto posicao = cabeca->getPosition())
            {
                bpm = posicao->getBpm().orFallback (0.0);
                amostra = posicao->getTimeInSamples().orFallback (-1);
                inicioDoCompasso = posicao->getPpqPositionOfLastBarStart().orFallback (-1.0);
                tocando = posicao->getIsPlaying();
            }
        }

        for (const auto evento : midi)
        {
            const auto mensagem = evento.getMessage();

            if (! mensagem.isNoteOn())
                continue;

            const auto saida = mensagem.getNoteNumber() - primeiraNota;

            if (saida < 0 || saida >= numSaidas)
                continue;

            auto canais = getBusBuffer (audio, false, saida);

            for (int c = 0; c < canais.getNumChannels(); ++c)
                canais.setSample (c, evento.samplePosition, 1.0f);

            ++notas;
        }
    }

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        for (const auto& saida : layout.outputBuses)
            if (! saida.isDisabled() && saida != juce::AudioChannelSet::stereo())
                return false;

        return true;
    }

    const juce::String getName() const override              { return "KitFalso"; }
    void prepareToPlay (double, int) override                {}
    void releaseResources() override                         {}
    double getTailLengthSeconds() const override             { return 0.0; }
    bool acceptsMidi() const override                        { return true; }
    bool producesMidi() const override                       { return false; }
    juce::AudioProcessorEditor* createEditor() override      { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override                          { return true; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destino) override
    {
        juce::MemoryOutputStream saida (destino, false);
        saida.writeInt (notas.load());
        saida.writeDouble (bpm.load());
        saida.writeInt64 (amostra.load());
        saida.writeDouble (inicioDoCompasso.load());
        saida.writeBool (tocando.load());
    }

    void setStateInformation (const void* dados, int tamanho) override
    {
        juce::MemoryInputStream entrada (dados, (size_t) tamanho, false);
        notas = entrada.readInt();
        bpm = entrada.readDouble();
        amostra = entrada.readInt64();
        inicioDoCompasso = entrada.readDouble();
        tocando = entrada.readBool();
    }

private:
    static BusesProperties criarSaidas()
    {
        BusesProperties saidas;

        for (int i = 0; i < numSaidas; ++i)
            saidas = saidas.withOutput ("St " + juce::String (i + 1), juce::AudioChannelSet::stereo(), true);

        return saidas;
    }

    std::atomic<int> notas { 0 };
    std::atomic<double> bpm { 0.0 };
    std::atomic<juce::int64> amostra { -1 };
    std::atomic<double> inicioDoCompasso { -1.0 };
    std::atomic<bool> tocando { false };
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KitFalso();
}
