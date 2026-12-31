// SPDX-License-Identifier: AGPL-3.0-only
// O executavel de testes chama a si mesmo para os casos que precisam de outro processo.
#pragma once

#include <juce_core/juce_core.h>

namespace homedaw::testes
{

/** Grava em tempo real ate o processo ser morto. */
int gravarAteMorrer (const juce::File& arquivo);

} // namespace homedaw::testes
