// SPDX-License-Identifier: AGPL-3.0-only
// Instrumento que derruba o processo ao ser criado, como um plugin com defeito.

#include <juce_audio_processors/juce_audio_processors.h>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    // Acesso invalido, o jeito comum de um plugin cair.
    volatile int* volatile nada = nullptr;
    *nada = 0;
    return nullptr;
}
