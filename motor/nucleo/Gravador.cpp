// SPDX-License-Identifier: AGPL-3.0-only

#include "nucleo/Gravador.h"

#include <cmath>

namespace homedaw
{
namespace
{
/** O maior valor positivo de 16 bits e 0,99997: daqui para cima conta como teto. */
constexpr float teto = 0.9999f;
} // namespace

bool consertarWav (const juce::File& arquivo)
{
    const auto tamanhoDoArquivo = arquivo.getSize();
    juce::int64 comecoDosDados = 0, disponivel = 0;
    int bytesPorQuadro = 0;

    {
        juce::FileInputStream entrada (arquivo);
        const auto marca = [] (const char* nome) { return (int) juce::ByteOrder::littleEndianInt (nome); };

        // RF64 (acima de 4 GB) fica como esta.
        if (! entrada.openedOk() || entrada.readInt() != marca ("RIFF"))
            return false;

        entrada.skipNextBytes (4);

        if (entrada.readInt() != marca ("WAVE"))
            return false;

        while (comecoDosDados == 0 && entrada.getPosition() + 8 <= tamanhoDoArquivo)
        {
            const auto tipo = entrada.readInt();
            const auto tamanho = (juce::int64) (juce::uint32) entrada.readInt();
            const auto comeco = entrada.getPosition();

            if (tipo == marca ("data"))
            {
                if (tamanho <= tamanhoDoArquivo - comeco)
                    return false;

                comecoDosDados = comeco;
                disponivel = tamanhoDoArquivo - comeco;
                break;
            }

            if (tipo == marca ("fmt "))
            {
                entrada.skipNextBytes (12);
                bytesPorQuadro = entrada.readShort();
            }

            entrada.setPosition (comeco + tamanho + (tamanho & 1));
        }
    }

    if (comecoDosDados == 0 || bytesPorQuadro <= 0)
        return false;

    // Sobrescrever o cabecalho nao pede espaco novo no disco.
    const auto dados = disponivel - disponivel % bytesPorQuadro;
    juce::FileOutputStream saida (arquivo);

    return saida.openedOk()
           && saida.setPosition (comecoDosDados - 4) && saida.writeInt ((int) dados)
           && saida.setPosition (4) && saida.writeInt ((int) (comecoDosDados + dados - 8));
}

Gravador::Gravador (int m) : memoria (m)
{
    disco.startThread();
}

Gravador::~Gravador()
{
    terminar();
    disco.stopThread (2000);
}

juce::Result Gravador::comecar (const juce::File& arquivo, int quantosCanais)
{
    if (gravando())
        return juce::Result::fail ("ja_gravando");

    if (quantosCanais < 1 || quantosCanais > 2)
        return juce::Result::fail ("canais_invalidos");

    if (arquivo.exists())
        return juce::Result::fail ("arquivo_existe");

    if (auto pasta = arquivo.getParentDirectory().createDirectory(); pasta.failed())
        return pasta;

    // Quase sem memoria propria do fluxo: o que ele segurasse se perderia com o disco cheio,
    // e o cabecalho passaria a prometer som que nao esta no arquivo.
    std::unique_ptr<juce::OutputStream> saida = arquivo.createOutputStream (16);

    if (saida == nullptr)
        return juce::Result::fail ("nao_foi_possivel_criar");

    juce::WavAudioFormat wav;
    auto formato = wav.createWriterFor (saida, juce::AudioFormatWriterOptions{}
                                                   .withSampleRate (taxa)
                                                   .withNumChannels (quantosCanais)
                                                   .withBitsPerSample (24));

    if (formato == nullptr)
    {
        saida.reset(); // no Windows, um arquivo aberto nao se apaga
        arquivo.deleteFile();
        return juce::Result::fail ("nao_foi_possivel_criar");
    }

    canais = quantosCanais;
    recebidas = 0;
    silencioDevendo = 0;
    seguidasNoTeto = {};
    resultado = {};
    resultado.arquivo = arquivo;

    escritor = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (formato.release(), disco, memoria);
    escritor->setFlushInterval ((int) taxa);
    ativo.store (escritor.get());

    return juce::Result::ok();
}

void Gravador::escrever (const float* const* dados, int amostras) noexcept
{
    // ocupado antes de ler ativo: terminar() faz o caminho inverso e assim um dos dois
    // sempre ve o outro.
    ocupado.store (true);

    if (auto* destino = ativo.load(); destino != nullptr && amostras > 0)
    {
        medir (dados, amostras);

        // Se antes faltou lugar, o tempo perdido entra como silencio, para o resto nao adiantar.
        // Aos poucos, para um bloco so nao pagar a divida inteira: mais rapido que o tempo real.
        for (auto pode = (std::int64_t) std::max (8 * (int) silencio.size(), 2 * amostras);
             silencioDevendo > 0 && pode > 0;)
        {
            const float* mudo[2] = { silencio.data(), silencio.data() };
            const auto n = (int) std::min<std::int64_t> (silencioDevendo, (std::int64_t) silencio.size());

            if (! destino->write (mudo, n))
                break;

            silencioDevendo -= n;
            pode -= n;
        }

        if (silencioDevendo > 0 || ! destino->write (dados, amostras))
        {
            silencioDevendo += amostras;
            ++resultado.falhas;
        }
    }

    ocupado.store (false);
}

void Gravador::medir (const float* const* dados, int amostras) noexcept
{
    for (int c = 0; c < canais; ++c)
    {
        auto& seguidas = seguidasNoTeto[(size_t) c];

        for (int i = 0; i < amostras; ++i)
        {
            const auto modulo = std::abs (dados[c][i]);
            resultado.pico = std::max (resultado.pico, modulo);
            seguidas = modulo >= teto ? seguidas + 1 : 0;

            if (seguidas == 3)
            {
                const auto onde = recebidas + i - 2;

                if (! resultado.tetoEm.has_value() || onde < *resultado.tetoEm)
                    resultado.tetoEm = onde;
            }
        }
    }

    recebidas += amostras;
}

ResultadoDaGravacao Gravador::terminar()
{
    if (ativo.exchange (nullptr) == nullptr)
        return {};

    while (ocupado.load())
        juce::Thread::sleep (1);

    escritor.reset(); // escreve o que falta na memoria e fecha o cabecalho
    consertarWav (resultado.arquivo);

    juce::WavAudioFormat wav;

    if (auto leitor = std::unique_ptr<juce::AudioFormatReader> (
            wav.createReaderFor (new juce::FileInputStream (resultado.arquivo), true)))
        resultado.amostras = leitor->lengthInSamples;

    resultado.incompleto = resultado.amostras < recebidas;

    // O teto que ficou na parte perdida nao existe no arquivo; o pico continua mostrando.
    if (resultado.tetoEm.has_value() && *resultado.tetoEm >= resultado.amostras)
        resultado.tetoEm.reset();

    return resultado;
}

} // namespace homedaw
