# Notas técnicas

O que a pesquisa achou e quem for programar precisa saber. O desenho geral está no [plano](../PLANO.md). Conferido no JUCE 9.0.7 em 31/12/2026.

Marcas: **[código]** lido no JUCE, **[oficial]** página do fabricante ou autor, **[relato]** usuário, **[inferência]** conclusão ainda não testada.

## Placas de som

- O JUCE lista o WASAPI compartilhado primeiro e traz o ASIO desligado (`JUCE_ASIO=0`). A ordem ASIO, exclusivo, compartilhado precisa ser nossa. [código]
- `AudioDeviceManager` pula sozinho para o dispositivo padrão quando a placa some. Abrir `AudioIODeviceType` direto, parar e salvar o take. [código]
- Trocar o tipo de driver pelo `AudioDeviceManager` pausa 1,5 s. [código]
- No exclusivo, entrada e saída com tamanhos de bloco diferentes dão erro. [código]
- No exclusivo, abrir pode falhar com "buffer size mismatch": tentar o bloco seguinte. [código]
- No WASAPI, `getAvailableSampleRates()` não diz tudo o que abre. No compartilhado, lista só a taxa do Windows, mas o JUCE abre em outra com a conversão do Windows (`AUTOCONVERTPCM`). No exclusivo, testa as outras taxas só com o formato da taxa atual, e o `open()` testa todos. [código]
- Os tipos ASIO e WASAPI do JUCE nunca chamam `audioDeviceError`. [código]
- Sem o cabo, o WASAPI pode não parar nada: no exclusivo o callback passa a vir uma vez por segundo, e no compartilhado dispara sem esperar. Por isso a `Placa` olha também a lista do Windows, o ritmo e o silêncio. [código]
- O driver ASIO continua na lista sem o aparelho. O construtor não reclama: o objeto nasce sem taxas, e o erro sai no `open()`. [código]
- O driver ASIO reinicia sozinho (fecha, abre e começa de novo) quando o painel dele muda o bloco ou a taxa. [código]
- Ele também pode pedir isso logo depois de abrir, ao trocar de 44.100 para 48.000: o JUCE agenda o reinício para 500 ms depois e não cancela no fim do `open()`. [código]
- Nomes repetidos ganham " (2)" no JUCE [código]; em outra porta USB, o Windows põe "2- " na frente do nome do aparelho [inferência]. Comparar sem esses números.
- `scanForDevices()` do WASAPI relê a lista do Windows. `abrir`, `fechar` e `vigiar` só na thread de mensagens do JUCE. [código]
- `juce::String (const char*)` só aceita ASCII: texto com acento usa `juce::String::fromUTF8`, e o MSVC precisa de `/utf-8`. [código]
- Se a entrada atrasa, o JUCE completa com silêncio e não conta como falha. O detector de falhas é nosso. [código]
- Com ASIO4ALL instalado, o JUCE tende a escolhê-lo. Abrir pelo nome salvo no perfil. [código]
- Oferecer entrada 1, entrada 2 ou 1+2. Entrada mono vai para os dois lados do canal.
- Perfil por placa, modo, taxa e bloco, com a latência medida.
- O driver antigo da Fast Track (2013) não deve ser instalado: desde abril de 2026 o Windows não confia, por padrão, em drivers do programa antigo de assinatura. [oficial]

**Latência:** o número informado pelo driver não inclui conversores nem USB. Ligar a saída na entrada com um cabo, tocar pulsos, gravar e medir o deslocamento. Repetir 5 vezes, reabrindo a placa, e guardar a mediana. O exemplo `AudioLatencyDemo.h`, do JUCE, serve de ponto de partida.

## Áudio em tempo real

- `BufferingAudioReader` usa trava na leitura. Serviu na prova; no motor, trocar por fila sem trava. [código]
- `prepareToPlay` do VST3 segura a mesma trava do `processBlock`. Nunca preparar um plugin em uso. [código]
- `motor/nucleo/TrocaSemTrava.h` passa dados da thread principal para a de áudio. Já testada com ThreadSanitizer: use essa, não crie outra.
- `AudioProcessorGraph` compensa atrasos e troca versões sem espera, em uma única thread. [código]
- `ThreadedWriter::setFlushInterval` regrava o cabeçalho e mantém o WAV legível durante a gravação. [código]

## Hospedar o Kontakt

O instrumento roda no Kontakt 8 Player, gratuito, em VST3 de 64 bits. [oficial]

1. Usar `VST3PluginFormat` completo. O `Headless` da prova não abre janela. [código]
2. Criar plugins e janelas sempre na thread principal do motor.
3. Ordem: criar, `enableAllBuses()` conferindo o retorno, `prepareToPlay()`, `setStateInformation()`. [código]
4. O JUCE conta as saídas só na criação. Se o número mudar, salvar o estado e recriar a instância. [código]
5. Fechar a janela destrói o editor; reabrir cria outro. [código]
6. Procurar plugins em outro processo, um por vez e com tempo limite.
7. Preencher o `AudioPlayHead` inteiro: amostras, BPM, posição musical, compasso e tocando. O JUCE só repassa o que recebe. [código]
8. Exportar offline: `releaseResources()`, `setNonRealtime(true)`, `prepareToPlay()`. Sem o primeiro, `prepareToPlay` retorna cedo e o plugin não sabe que mudou de modo. Limitar a cauda, que pode vir infinita. [código]
9. O JUCE não implementa o `IProgress` do VST3, que avisa o fim do carregamento. Por isso existe também a exportação em tempo real. [código]
10. O estado de um VST3 hospedado chega como XML do JUCE, com o estado do plugin em base64 dentro. Guardar o bloco inteiro e devolvê-lo sem mexer. [código]
11. Um plugin pode rodar a fila de mensagens enquanto abre (uma janela de aviso, por exemplo), e um comando chegar no meio. O `Hospedeiro` recusa com `plugin_ocupado`; no motor, os comandos que mexem em plugins esperam na fila. [inferência]

**Saídas separadas:** em Outputs, no Kontakt, criar pares estéreo, salvar como padrão e recarregar a instância. O teto em VST3 é 64 canais mono. Depois, cada canal do Modern Drummer escolhe seu OUTPUT. [oficial]

**Grooves:** o Compose aceita arquivos soltos por outros programas. Copiar o `.mid` na hora, porque pode ser temporário. [inferência]

**Ativação:** o Native Access 1 será desligado em 01/02/2027. O Modern Drummer não está na lista de produtos afetados; o Kontakt 5 está. [oficial]

## Mapa de notas

O padrão ao abrir **não** é General MIDI. Trocar em Options, MIDI Mapping. A coluna do Sparkle Kit foi montada a partir de manuais e precisa ser conferida no instrumento.

| Nota | General MIDI | Padrão do Sparkle Kit |
|---|---|---|
| 35 | Bumbo acústico | Baqueta |
| 36 | Bumbo | Bumbo |
| 37 | Aro | Aro |
| 38 | Caixa | Caixa |
| 39 | Palmas | Rimshot |
| 40 | Caixa elétrica | Caixa, fora do centro |
| 41 | Surdo grave | Tom |
| 42 | Chimbal fechado | Chimbal fechado |
| 43 | Surdo agudo | Tom |
| 44 | Chimbal pedal | Pedal |
| 45 | Tom grave | Tom |
| 46 | Chimbal aberto | Aberto |
| 47 | Tom médio-grave | Tom |
| 48 | Tom médio-agudo | Crash 1, ponta |
| 49 | Crash 1 | Crash 1, borda |
| 50 | Tom agudo | Crash 1, cúpula |
| 51 | Ride 1 | Ride, ponta |
| 52 | China | Ride, borda |
| 53 | Ride, cúpula | Ride, cúpula |
| 54 | Pandeirola | Crash 2, ponta |
| 55 | Splash | Crash 2, borda |
| 56 | Cowbell | Crash 2, cúpula |
| 57 | Crash 2 | China, borda |
| 58 | Vibraslap | China, ponta |
| 59 | Ride 2 | Splash, borda |

## Conversa entre os processos

- Alguns plugins escrevem no stdout. Guardar o canal original para a conversa e desviar o resto para o log.
- Se o stdin fechar, o motor salva o take, solta a placa e encerra. Sem isso, um motor órfão prenderia a placa.
- Iniciar o motor de novo depois de uma queda reaplica a última versão do projeto.

## Cravar o baixo

- Procurar notas com janela de uns 43 ms. Um Mi grave completa um ciclo em 24 ms, e janelas menores confundem a própria onda com notas novas.
- Refinar pelo ponto em que o som passa do maior valor do ciclo anterior.
- O som do bumbo pode começar alguns milissegundos depois da nota. Medir isso uma vez por kit, no canal do bumbo.

## Licenças

- Projeto em AGPLv3. JUCE sob AGPLv3, ASIO sob GPLv3, VST3 sob MIT.
- `SPDX-License-Identifier: AGPL-3.0-only` em cada arquivo de código.
- O código-fonte de cada versão entregue inclui o JUCE e os scripts de compilação.
- O instalador leva os avisos de terceiros e a pasta `legal` do Java embutido.
- VST e ASIO são marcas da Steinberg.
- Fora do repositório: samples, bibliotecas, instaladores e drivers de terceiros.

## Fontes

- [Kontakt 8 Player](https://www.native-instruments.com/products/kontakt-player) e [Abbey Road Modern Drummer](https://www.native-instruments.com/products/abbey-road-modern-drummer)
- [Saídas múltiplas no Kontakt](https://support.native-instruments.com/hc/en-us/articles/360017516457-I-Do-Not-See-Multiple-Outputs-in-Kontakt-When-Using-It-in-My-DAW)
- [Produtos que perdem a ativação em 01/02/2027](https://inmusicsupport.freshdesk.com/en/support/solutions/articles/69000886271)
- [Relato do Kontakt 8 derrubando um host](https://community.native-instruments.com/discussion/52269/kontakt-8-gui-crashing-the-vst-hosting-app)
- [Compatibilidade da M-Audio com o Windows 11](https://support.m-audio.com/en/support/solutions/articles/69000810071-m-audio-windows-11-compatibility)
- [Política de drivers do Windows](https://support.microsoft.com/topic/ecd2a78c-750c-415d-93f2-e37302ce0443)
- [Driver da SSL 2](https://support.solidstatelogic.com/hc/en-gb/articles/21971727060509-SSL-2-2-MKII-Audio-Drivers)
- [Teyun Q-26](http://www.teyun-cn.com/en/Q-26-PG10135732)
- [Licença do JUCE](https://juce.com/get-juce/) e [FAQ da GPL](https://www.gnu.org/licenses/gpl-faq.en.html)
- [Arrastar e soltar no Compose](https://www.jetbrains.com/help/kotlin-multiplatform-dev/compose-drag-drop.html)
