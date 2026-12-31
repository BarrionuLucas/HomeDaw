// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstdint>

namespace homedaw
{

/** Uma nota de bateria, com tempo em amostras (48 kHz). */
struct Nota
{
    std::int64_t inicio = 0;
    std::int32_t duracao = 0;
    std::uint8_t numero = 0;
    std::uint8_t forca = 0;
};

} // namespace homedaw
