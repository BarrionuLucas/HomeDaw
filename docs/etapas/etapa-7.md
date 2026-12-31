# Etapa 7: entregar aos amigos

**Objetivo:** um instalador que um amigo consiga usar sozinho, dentro da licença.

**Fora:** atualização automática, assinatura digital.

---

## 7.1 Tela Sobre e avisos de licença

- Versão, AGPLv3, link do código daquela versão, licenças de terceiros, e o aviso de que VST e ASIO são marcas da Steinberg.
- `licencas/`: texto da AGPLv3 e um arquivo por componente (JUCE e o que ele traz, a partir de `JUCE.spdx.json`; Kotlin, Compose, Skia, kotlinx, JDK).
- Um teste falha se uma dependência do Gradle não tiver aviso correspondente.

## 7.2 Instalador

- `.msi` pelo `nativeDistributions`, com o motor e as licenças dentro. Manter a pasta `legal` do Java embutido.
- Instalar por usuário, sem pedir administrador. Atalho no menu Iniciar. Identificador de atualização fixo, para a versão nova substituir a antiga.
- Também um zip que roda sem instalar.
- Desinstalar nunca apaga projetos.

## 7.3 Publicação de versões com o código-fonte

- Tag `v0.7.0` dispara o GitHub Actions, que publica o `.msi`, o zip e o código-fonte completo, com o JUCE e os scripts de compilação dentro.
- A AGPL pede que o código daquela versão esteja disponível para quem recebeu o programa. O código automático do GitHub não traz o JUCE, por isso o nosso zip.

## 7.4 README para quem vai usar

- O que é, como instalar, o que fazer com o aviso do Windows, como escolher a placa em cada caso (Fast Track, Q-26, SSL 2), como instalar o Kontakt Player, onde ficam os projetos.
- O aviso azul do SmartScreen: "Mais informações", "Executar assim mesmo".
- Se o Smart App Control bloquear: não há como liberar um programa só. **Nunca sugira desligar a proteção.** Diga que aquele computador ainda não é atendido.
- Escrito para quem não programa, com imagens.

## 7.5 Projeto que viaja entre computadores

- "Juntar projeto em um zip": `projeto.json`, `audio/` usado, `plugins/`. Sem cache, sem takes não usados, a menos que a pessoa peça.
- Ao abrir, listar o que falta: plugins com nome e fabricante. Caminhos dentro do projeto são sempre relativos.
- Nunca incluir samples de biblioteca.

**Testes:** projeto feito em Windows abre em Linux nos testes; abrir sem o plugin, editar outra pista, salvar e reabrir com o plugin devolve o som original.

---

## Aceite com um amigo

1. Um amigo sem Kontakt instala pelo `.msi`, sem ajuda. **Passa:** abre e toca o kit simples.
2. Ele abre um projeto seu com o Modern Drummer. **Passa:** o app diz o que falta, e o resto toca.
3. Ele grava uma pista, salva e devolve. **Passa:** no seu computador, o Kontakt volta igual e a pista nova está lá.
4. Ele acha, na tela Sobre, o link do código daquela versão. **Passa:** o link abre.
