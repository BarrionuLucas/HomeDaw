#include <juce_audio_processors/juce_audio_processors.h>

/**
    Instrumento de mentira com 16 saidas estereo.

    Cada nota a partir da 36 (o bumbo no mapa General MIDI) acende uma unica
    amostra em uma saida propria. Assim o motor consegue medir em que amostra
    e em que saida cada nota caiu, o que um som de bateria de verdade esconderia.
*/
class KitFalso final : public juce::AudioProcessor
{
public:
    static constexpr int primeiraNota = 36;
    static constexpr int numSaidas = 16;

    KitFalso() : AudioProcessor (criarSaidas()) {}

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();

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
    juce::AudioProcessorEditor* createEditor() override      { return nullptr; }
    bool hasEditor() const override                          { return false; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override   {}
    void setStateInformation (const void*, int) override     {}

private:
    static BusesProperties criarSaidas()
    {
        BusesProperties saidas;

        for (int i = 0; i < numSaidas; ++i)
            saidas = saidas.withOutput ("St " + juce::String (i + 1), juce::AudioChannelSet::stereo(), true);

        return saidas;
    }
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KitFalso();
}
