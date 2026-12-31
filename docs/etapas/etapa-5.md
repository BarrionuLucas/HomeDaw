# Etapa 5: chegar a 32 canais

**Objetivo:** mixar de verdade, com bateria separada em canais, efeitos e exportação para WAV.

**Fora:** automação, efeitos próprios, mais de um projeto aberto.

---

## 5.1 Tela do mixer

- 32 canais e o mestre, com volume, pan, mudo, solo, medidor, nome e cor. Rolagem lateral; o mestre fica fixo.
- Arrastar manda `nivel`; soltar grava uma versão. Dois cliques voltam ao padrão.
- Solo de um canal de bateria não pode calar as saídas do mesmo plugin.
- Só os medidores redesenham a cada quadro.

## 5.2 Saídas separadas do plugin [R]

- Um canal de `tipo` `"saida"` recebe um par de saídas de outro canal. No grafo, é outra conexão a partir do mesmo nó.
- Ao abrir um plugin com mais de uma saída, oferecer "criar canais para as saídas". No Kontakt, avisar que as saídas são criadas dentro dele e pedem recarregar.
- O JUCE conta as saídas só na criação. Se o número mudar, salvar o estado, recriar a instância e religar.
- Apagar o canal do instrumento apaga também os canais de saída, depois de perguntar.

**Testes:** `KitFalso` com 8 saídas em 8 canais; mudar o volume de um não afeta os outros; recriar com 16 saídas mantém os canais existentes.

## 5.3 Efeitos em cada canal [R]

- Até 8 plugins em série por canal. Pôr, tirar, ligar, desligar, reordenar, abrir janela.
- Desligar mantém o atraso do plugin, para o canal não mudar de lugar no tempo.
- Preparar um plugin novo fora do grafo e só depois ligá-lo. `prepareToPlay` segura a mesma trava do áudio e daria falha.

**Testes:** efeito falso que atrasa 1.024 amostras em um canal não desloca os outros; reordenar durante o som não dá falha.

## 5.4 Procurar plugins pelo app

- Lista com busca, separada em instrumentos e efeitos. Mostra os que deram problema e permite tentar de novo.
- Pastas extras escolhidas pela pessoa. Só VST3 de 64 bits; explicar isso quando a pasta só tiver VST2.

## 5.5 Medir volume e pico real

**Arquivo:** `motor/nucleo/MedidorDeVolume.h/.cpp`

Volume pela norma ITU-R BS.1770, a 48 kHz. Dois filtros em série por canal:

| | b0 | b1 | b2 | a1 | a2 |
|---|---|---|---|---|---|
| 1 | 1,53512485958697 | −2,69169618940638 | 1,19839281085285 | −1,69065929318241 | 0,73248077421585 |
| 2 | 1 | −2 | 1 | −1,99004745483398 | 0,99007225036621 |

Energia média em janelas de 400 ms a cada 100 ms, somando os dois lados. `volume = −0,691 + 10·log10(energia)`. Descarte janelas abaixo de −70. Calcule a média do que sobrou, descarte o que estiver 10 abaixo dela e calcule de novo.

Pico real: 4 vezes a taxa, com `juce::dsp::Oversampling`, e o maior valor absoluto.

**Testes, com valores já conferidos:** seno estéreo de 1 kHz a −23 dBFS dá −23,0 LUFS; a −14, dá −14,0; só em um lado a −20, dá −23,0; 20 s de som seguidos de 20 s de silêncio não mudam o resultado em mais de 0,1. Aceite diferença de 0,1. Use sempre 20 s: em sinais curtos, as janelas da borda pesam demais.

## 5.6 Exportar [R]

**Mensagens:** `exportar`, `cancelar`, `progresso`.

- WAV de 16 ou 24 bits, do começo ao fim ou só a seleção. Com 16 bits, some dither.
- Fora do tempo real, com a placa parada: `releaseResources()`, `setNonRealtime (true)`, `prepareToPlay()` em cada plugin; processar; voltar ao normal na ordem inversa.
- Terminar quando a música acabar e o som cair abaixo de −90 dBFS por 1 s, com limite de 30 s: alguns plugins dizem ter cauda infinita.
- "Exportar em tempo real" como alternativa, para plugin que perde som no modo rápido.
- O click nunca entra. `cancelar` apaga o arquivo pela metade.
- No fim, mostrar volume e pico real. Avisar só se o pico passar de −1 dBTP.

**Testes:** exportação rápida e em tempo real do projeto de exemplo são iguais; exportar não muda o projeto nem o estado dos plugins.

## 5.7 Congelar canal

- Exporta o canal com os efeitos para `audio/`, troca os clipes por esse arquivo e desliga os plugins. Descongelar volta ao que era.
- Serve para aliviar o processador e para gravar com o Kontakt fechado.

## 5.8 Prova de carga com 32 canais

- Projeto gerado por teste: 32 canais estéreo, 10 minutos, um efeito falso em cada, 200 clipes.
- No Linux do GitHub Actions, medir a média e o 99% do tempo por bloco e guardar no log. A máquina é compartilhada, então avise se piorar, mas não reprove.
- Na sonda, o mesmo projeto vira um botão "Teste de 32 canais", porque o número que vale é o do computador do dono.

---

## Aceite do dono

1. Bumbo, caixa e pratos do Modern Drummer em canais separados. **Passa:** cada um no seu.
2. Teste de 32 canais por 10 minutos. **Passa:** zero falhas.
3. Pôr um efeito lento em um canal só. **Passa:** a bateria não sai do tempo.
4. Exportar e ouvir em outro programa. **Passa:** soa igual ao HomeDaw.
