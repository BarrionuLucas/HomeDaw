# Etapa 2: gravar a primeira música

**Objetivo:** programar 4 compassos de bateria, gravar uma guitarra por cima, salvar, reabrir e ouvir igual. É a primeira versão de verdade do HomeDaw, com a interface em Compose ligada ao motor.

**Fora:** arranjo, corte de áudio, plugins na interface, efeitos, mixer completo.

**Antes de começar:** leia [contrato](../contrato.md) e [modelo](../modelo.md) inteiros. O dono precisa ter liberado o Maven Central; se não, compile a interface pelo GitHub Actions.

```
app/src/main/kotlin/homedaw/
  modelo/   Projeto, Historico, tempo          puro, sem Compose
  disco/    abrir, salvar, cópias
  motor/    processo, mensagens, religar
  guia/     verificações                       puro
  tela/     Compose
contrato/   um .json por mensagem
motor/motor/  main do motor
motor/grafo/  nós do mixer
```

Versões: Kotlin 2.5.0, Compose Multiplatform 1.13.0, JDK 21, `kotlinx.serialization`, `kotlinx.coroutines`. Confirme na primeira compilação e anote aqui se precisar mudar.

---

## 2.1 Contrato: exemplos e leitura dos dois lados

**Arquivos:** `contrato/*.json`, `app/.../motor/Mensagens.kt`, `motor/conversa/Mensagens.h/.cpp`

- Um arquivo por comando, resposta e evento do [contrato](../contrato.md) usados até `nivel`, mais `medirLatencia`, com o nome da mensagem (`cmd-gravar.json`, `ev-takePronto.json`), mais `projeto-exemplo.json`, copiado do [modelo](../modelo.md). Os nomes dos arquivos e o jeito de achar o tipo da resposta estão no contrato.
- Kotlin: `sealed interface Comando`, `Resposta`, `Evento` com `kotlinx.serialization`, `ignoreUnknownKeys = true`.
- C++: `juce::JSON::parse` para estruturas simples. Escrever sempre em uma linha só.

**Testes, dos dois lados:** ler cada exemplo, escrever de novo e comparar com o original, campo a campo. Um campo a mais não quebra. Um tipo errado dá erro com o nome do campo.

---

## 2.2 Motor sem janela, conversando por linhas [R]

**Arquivos:** `motor/motor/main.cpp`, `motor/conversa/Conversa.h/.cpp`

**Mensagens:** `pronto`, `ping`, `sair`, `listarPlacas`, `abrirPlaca`, `fecharPlaca`, `placaSumiu`, `placaVoltou`, `erro`.

- Antes de tudo, guarde o stdout original para a conversa e mande o resto para o stderr. Plugins que usam `printf` estragariam o protocolo. No Windows, ponha stdin e stdout em modo binário.
- Uma thread lê o stdin linha a linha. `ping` ela mesma responde. O resto vai para a thread principal com `MessageManager::callAsync`.
- Escrita: uma fila e uma thread que escreve. A thread de áudio nunca escreve; ela deixa números em atômicos, e um timer de 30 Hz na principal monta `posicao` e `medidores`.
- Se a fila passar de 1.000 linhas, descarte `medidores` e `posicao` antigos. Nunca descarte respostas.
- stdin fechado: mesmo caminho de `sair`.
- `HomeDaw-motor --placa-falsa [--atraso N]` põe a `PlacaFalsa` da etapa 1 na lista, também em Linux. É assim que os testes de ponta a ponta rodam sem placa. Nunca aparece sem a opção.

**Testes:** um processo de teste envia comandos e confere respostas; JSON quebrado responde erro e a conversa continua; fechar o stdin encerra em até 5 s; 10.000 `ping` seguidos voltam na ordem.

---

## 2.3 Modelo do projeto, histórico e disco

**Arquivos:** `app/.../modelo/*.kt`, `app/.../disco/Pasta.kt`

- As `data class` do [modelo](../modelo.md), só com `val` e listas imutáveis. Nada de Compose aqui.
- `validar(projeto, tamanhos): List<Problema>`, com uma verificação por regra do modelo.
- `app/recursos/mapas/general-midi.json`, no formato `{peca: nota}`, a partir da tabela das notas técnicas. Quando uma peça tem duas notas, use a mais comum: bumbo 36, caixa 38.
- `Historico` com `fazer`, `desfazer`, `refazer`.
- `Pasta`: criar, abrir, salvar com troca segura, cópias, nomes que não repetem.
- `tiquesParaAmostras` e a volta, iguais às do motor.

**Testes**

- Abrir e salvar `projeto-exemplo.json` devolve o mesmo conteúdo.
- 200 edições aleatórias, desfeitas uma a uma, voltam ao projeto inicial.
- Interromper o salvamento entre cada passo (simulado) sempre deixa um `projeto.json` que abre.
- Cada regra de validade tem um projeto que a quebra.

---

## 2.4 Ponte com o motor na interface

**Arquivos:** `app/.../motor/Motor.kt`

- `Motor` inicia o processo com `ProcessBuilder`, lê stdout e stderr em corrotinas separadas e expõe `estado: StateFlow` (Parado, Iniciando, Pronto, Caiu) e `eventos: SharedFlow`.
- `suspend fun pedir(comando): Resposta`, casando `re` com `id`. Se o processo morrer, todo pedido pendente termina com erro. Nenhum fica esperando para sempre.
- Caminho do executável: variável `HOMEDAW_MOTOR` no desenvolvimento; `System.getProperty("compose.application.resources.dir")` no programa instalado.
- `aplicarProjeto` agrupado: enquanto um está em andamento, só o mais novo espera na fila.

**Testes**, com um motor falso em Kotlin: resposta fora de ordem casa certo; processo que morre libera os pedidos; 50 edições rápidas geram poucos `aplicarProjeto` e o último sempre chega.

---

## 2.5 Tocar: grafo, sequenciador, clipes e click [R]

**Arquivos:** `motor/nucleo/Partitura.h/.cpp`, `motor/grafo/*.h/.cpp`, `motor/motor/Motor.h/.cpp`, `motor/nucleo/Transporte.h/.cpp`, `motor/nucleo/LeitorDeClipes.h/.cpp`

**Mensagens:** `aplicarProjeto`, `tocar`, `parar`, `posicionar`, `repetir`, `nivel`, `posicao`, `medidores`, `falhas`.

**Dentro de cada bloco, nesta ordem:** `ScopedNoDenormals`; comandos do transporte; copiar a entrada para o gravador; grafo; click; copiar para a saída; detector.

**Grafo**, com `juce::AudioProcessorGraph`:

```
[Sequenciador] → [Kit simples ou plugin] ─┐
                                          ├→ [Canal] → saída
[Clipes do canal] ────────────────────────┘
```

- Cada nó é um `AudioProcessor`. O canal aplica volume, pan de potência constante, mudo e solo, com suavização de 10 ms, e mede o pico.
- O click soma depois do grafo. Assim nunca entra em gravação nem em exportação.
- O grafo atrasa tudo em `g = getLatencySamples()` quando há plugin lento. O click precisa do mesmo atraso, ou sairia adiantado em relação à bateria.

**`Partitura`** é uma função pura: recebe projeto e mapas e devolve, por canal, a lista de `Nota` em amostras, já ordenada. Arranjo, repetições, padrão, passo, `desvio`, mapa e BPM se resolvem todos ali.

**`aplicarProjeto` compara com a versão anterior** e só cria, remove ou religa o que mudou:

1. Mesmo canal com o mesmo plugin: o nó fica. Recriar o Kontakt a cada edição levaria segundos.
2. Notas e clipes novos entram por `TrocaSemTrava`, sem refazer o grafo.
3. Volume, pan, mudo e solo só atualizam o alvo da suavização.
4. Se a estrutura mudou, faça todas as alterações com `UpdateKind::none` e um `rebuild()` no fim.

**`LeitorDeClipes`:** a thread de disco monta o som do canal (clipes, fades, volume do clipe) em um anel de 2 s; a de áudio só copia. Cada canal tem dois anéis. Quando os clipes mudam ou a posição pula, o disco enche o anel reserva a partir de 100 ms à frente e marca em que amostra a troca acontece. A thread de áudio troca exatamente ali. Se o anel esvaziar, toque silêncio e conte uma falha.

**`Transporte`:** posição e estado pertencem à thread de áudio. Tocar, parar e pular chegam por uma fila fixa (`AbstractFifo`), lida no começo do bloco. Ele também é o `AudioPlayHead` dos plugins.

**Testes, sem placa, chamando o bloco à mão**

- `Partitura` do projeto de exemplo confere com uma lista escrita à mão.
- O projeto de exemplo tocado inteiro bate com uma mixagem de referência feita sem pressa, com diferença abaixo de -90 dB.
- Editar durante o som (mover um clipe, trocar um golpe) não causa salto nem falha, e a mudança vale em até 200 ms.
- Um plugin falso continua sendo a mesma instância depois de 100 edições que não mexem nele.
- Um plugin falso que atrasa 512 amostras não tira o outro canal do tempo.
- O click cai na mesma amostra do bumbo em 97 BPM, no compasso 1 e no 200, com e sem um plugin que atrasa 512 amostras.

---

## 2.6 Gravar com contagem e latência compensada [R]

**Arquivos:** `motor/motor/Gravacao.h/.cpp`

**Mensagens:** `gravar`, `takePronto`, `medirLatencia`.

- `gravar` com `contagem: 1` começa um compasso antes, em posição negativa: só o click toca. A gravação já corre desde ali.
- Conta da posição, por bloco: o som que sai agora foi pedido na posição `p`, mas o grafo o atrasou em `g` amostras, e a placa leva `l` para sair e voltar. Então o que entra agora corresponde à posição `p - g - l`.
- `corte` de `takePronto` é a amostra do arquivo que corresponde à posição pedida: contagem + `g` + `l`.
- `l` é a `latenciaMedida` que veio em `abrirPlaca`; sem ela, `getInputLatencyInSamples() + getOutputLatencyInSamples()`.
- `medirLatencia` entra nesta tarefa e faz o mesmo que a sonda: o motor abre a placa 5 vezes, com 5 pulsos em cada, e responde com a mediana e a variação. Ao terminar, ele já passa a usar esse valor. A interface guarda no perfil e manda como `latenciaMedida` nas próximas aberturas. Sem isso, a primeira gravação na Fast Track sairia deslocada.
- Ao receber `takePronto`, a interface cria o clipe com `inicio` na posição pedida, `corte` recebido e `duracao` igual ao resto do arquivo.

**Testes, com placa falsa que devolve a saída com atraso conhecido**

- O click gravado cai na amostra exata do original, com atrasos de 0, 480 e 3.000, e com um plugin que atrasa 512.
- Parar durante a contagem não cria clipe, e o arquivo é apagado.
- Parar, `sair`, stdin fechado e placa que some: os quatro produzem `takePronto` e um WAV que abre.

---

## 2.7 Telas: transporte, grade, pista e placa

**Arquivos:** `app/.../tela/*.kt`

Uma janela só:

```
┌ ▶ ■ ●   96,0 BPM [tap]  4/4   click 🔊  contagem 1   00:00 ┐
├ Bateria   │ bumbo   ■ · · · · · · · ■ · · · · · · ·        │
│           │ caixa   · · · · ■ · · · · · · · ■ · · ·        │
│           │ chimbal ■ · ■ · ■ · ■ · ■ · ■ · ■ · ■ ·        │
├ Guitarra  │ [clipe───────────────────────]  nível ▮▮▮▯     │
└ Fast Track · exclusivo · 48 kHz · 0 falhas ────────────────┘
```

- **Estado em um lugar só:** um `Estudio` com `StateFlow` do projeto, da tela e do motor. As telas chamam funções dele. Nenhuma tela fala com o motor direto.
- **BPM:** digitar, rolar o mouse, + e −, tap (média das 4 últimas batidas, descartando intervalos acima de 2 s). Se houver áudio gravado, pergunte antes: "A bateria acompanha o novo BPM. Estas pistas de áudio não: Guitarra."
- **Grade:** clicar liga e desliga; arrastar pinta. A coluna que está tocando acende.
- **Atalhos:** espaço toca e para, R grava, Ctrl+S salva, Ctrl+Z e Ctrl+Shift+Z desfazem e refazem.
- **Ao abrir o app:** Novo (nome e pasta) ou Abrir, com os últimos projetos. Menu com Novo, Abrir e Salvar.
- **Projeto novo:** 96 BPM, um canal Bateria (kit simples, um padrão vazio de 1 compasso repetido 4 vezes) e um canal Guitarra (entrada 2).
- **Linhas da grade:** bumbo, caixa e chimbal fechado sempre; as outras peças usadas no padrão; e um botão para acrescentar peça.
- **Placa:** na primeira abertura, uma tela de escolha, com Medir latência (passo a passo do cabo, e aviso para abaixar o volume antes). O perfil fica em `%APPDATA%/HomeDaw/placas.json`, por nome, caminho, taxa e bloco, com a latência medida. Depois, o último perfil abre sozinho.
- **Desempenho:** medidores e linha de posição mudam 30 vezes por segundo. Leia esses estados só dentro do desenho (`Canvas` ou `drawBehind`), para não recompor a tela toda.
- Todo botão tem texto ou descrição, e tudo funciona pelo teclado.

**Testes:** `Estudio` testado sem tela, com motor falso: programar, gravar, desfazer, mudar BPM com e sem áudio. Um teste de Compose que clica na grade e confere o projeto.

---

## 2.8 Guia de produção mínimo

**Arquivos:** `app/.../guia/*.kt`, painel em `tela/`

Função pura `verificar(projeto, medidas): List<Item>`, em que `Medidas` tem `salvo` e a data da última cópia. `pico` e `tetoEm` já estão em cada take do projeto. Itens desta etapa: BPM definido, pista com nome próprio, take que bateu no teto (com o tempo na música, calculado de `tetoEm`), take baixo demais (pico abaixo de -30 dBFS), projeto salvo e com cópia.

Painel que se recolhe, com as seis fases do [guia](../guia-de-producao.md). Aviso é um sinal na pista. Nada abre janela, nada bloqueia, e há um botão para desligar.

**Testes:** um por item, com o caso que acende e o que não acende.

---

## 2.9 Queda do motor

- Processo que termina sozinho: faixa no alto da janela, "O motor de som caiu e está sendo religado. Seu projeto está a salvo." Religar, abrir a mesma placa, reenviar o projeto.
- Mais de 3 quedas em 1 minuto: parar de tentar e mostrar um botão Tentar de novo.
- `ocupadaMs` acima de 60 s: perguntar se quer esperar ou reiniciar o motor. Nunca matar sozinho, porque uma biblioteca grande demora a carregar.

**Testes:** motor de verdade, com `--placa-falsa`, encerrado à força enquanto toca e enquanto grava. O projeto fica igual, o WAV abre, e o som volta.

---

## 2.10 Pacote para Windows

- `compose.desktop` com `nativeDistributions`; `HomeDaw-motor.exe` entra por `appResourcesRootDir`, na pasta `windows-x64`.
- Nesta etapa basta o programa em pasta, sem instalador (`createDistributable`), em um zip como artefato.
- O GitHub Actions compila o motor, copia para os recursos e compila a interface, no mesmo trabalho.

---

## Aceite do dono

1. Abrir o HomeDaw, criar um projeto, escolher a Fast Track, medir a latência com o cabo e programar 4 compassos em 96 BPM. **Passa:** toca sem falhas.
2. Gravar guitarra com um compasso de contagem. **Passa:** soa junto com a bateria, e o click não aparece na gravação.
3. Mudar o BPM. **Passa:** o app avisa que a guitarra não acompanha. Desfazer.
4. Salvar, fechar, abrir. **Passa:** tudo igual.
5. Com a música tocando, encerrar `HomeDaw-motor.exe` no Gerenciador de Tarefas. **Passa:** o app avisa, religa e volta a tocar.
6. Desfazer até o começo e refazer até o fim. **Passa:** nada se perde.
