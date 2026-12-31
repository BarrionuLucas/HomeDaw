// SPDX-License-Identifier: AGPL-3.0-only

#include "sonda/Ajustes.h"

namespace homedaw
{
namespace
{
constexpr const char* raiz = "HOMEDAW-SONDA";
} // namespace

Ajustes Ajustes::ler (const juce::File& arquivo)
{
    Ajustes a;

    if (const auto xml = juce::parseXMLIfTagMatches (arquivo, raiz))
    {
        a.placa = xml->getStringAttribute ("placa");
        a.caminho = xml->getStringAttribute ("caminho");
        a.bloco = xml->getIntAttribute ("bloco", a.bloco);
        a.entrada = juce::jlimit (1, 3, xml->getIntAttribute ("entrada", a.entrada));
        a.plugin = xml->getStringAttribute ("plugin");

        if (const auto* estado = xml->getChildByName ("ESTADO"))
            a.estado.fromBase64Encoding (estado->getAllSubText().trim());
    }

    return a;
}

juce::Result Ajustes::salvar (const juce::File& arquivo) const
{
    juce::XmlElement xml (raiz);
    xml.setAttribute ("placa", placa);
    xml.setAttribute ("caminho", caminho);
    xml.setAttribute ("bloco", bloco);
    xml.setAttribute ("entrada", entrada);
    xml.setAttribute ("plugin", plugin);

    if (! estado.isEmpty())
        xml.createNewChildElement ("ESTADO")->addTextElement (estado.toBase64Encoding());

    if (auto pasta = arquivo.getParentDirectory().createDirectory(); pasta.failed())
        return pasta;

    return arquivo.replaceWithText (xml.toString()) ? juce::Result::ok()
                                                    : juce::Result::fail ("nao_foi_possivel_salvar");
}

} // namespace homedaw
