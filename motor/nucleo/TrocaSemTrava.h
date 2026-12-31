// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <atomic>
#include <memory>

namespace homedaw
{

/** Passa dados da thread principal para a de audio sem trava e sem alocar no audio.

    A principal publica uma versao nova. A de audio pega a mais nova no comeco do
    bloco e devolve a anterior. Quem apaga e sempre a principal, porque liberar
    memoria na thread de audio pode demorar mais que um bloco.

    Uma thread publica, uma thread pega. Chame recolher() em um timer da principal:
    enquanto a versao antiga nao e recolhida, a de audio segue com a que tem.

    Testada com ThreadSanitizer e AddressSanitizer, 200 mil publicacoes.
*/
template <typename T>
class TrocaSemTrava
{
public:
    TrocaSemTrava() = default;
    TrocaSemTrava (const TrocaSemTrava&) = delete;
    TrocaSemTrava& operator= (const TrocaSemTrava&) = delete;

    /** So destrua depois que a thread de audio parou de usar. */
    ~TrocaSemTrava()
    {
        delete nova.load();
        delete antiga.load();
        delete emUso;
    }

    /** Thread principal. Se a versao anterior ainda nao foi pega, ela e descartada. */
    void publicar (std::unique_ptr<T> dados)
    {
        recolher();
        delete nova.exchange (dados.release(), std::memory_order_acq_rel);
    }

    /** Thread principal. Apaga a versao que a thread de audio devolveu. */
    void recolher()
    {
        delete antiga.exchange (nullptr, std::memory_order_acq_rel);
    }

    /** Thread de audio, uma vez por bloco. O ponteiro vale ate a proxima chamada. */
    const T* pegar() noexcept
    {
        // So troca se houver lugar para devolver a versao atual.
        if (antiga.load (std::memory_order_acquire) == nullptr)
        {
            if (auto* chegou = nova.exchange (nullptr, std::memory_order_acq_rel))
            {
                antiga.store (emUso, std::memory_order_release);
                emUso = chegou;
            }
        }

        return emUso;
    }

private:
    std::atomic<T*> nova { nullptr };
    std::atomic<T*> antiga { nullptr };
    T* emUso = nullptr;
};

} // namespace homedaw
