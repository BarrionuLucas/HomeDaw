# Contrato entre interface e motor

Versão 1 do protocolo. A interface inicia o motor como processo filho e conversa por stdin e stdout.

## Regras gerais

- Um JSON por linha, em UTF-8, terminado em `\n`, sem quebra de linha dentro dele.
- **Comando** (interface para motor): tem `id`, número que só cresce, e `cmd`.
- **Resposta** (motor para interface): tem `re`, com o `id` do comando, e `ok`. Todo comando recebe exatamente uma.
- **Evento** (motor para interface): tem `ev` e não tem `id`.
- Erro: `{"re":7,"ok":false,"erro":{"codigo":"placa_ocupada","texto":"..."}}`. O `texto` vai para o log. A frase que a pessoa lê é da interface, escolhida pelo `codigo`.
- Campo desconhecido é ignorado. Comando desconhecido responde `comando_desconhecido`.
- Posições e durações em amostras, na taxa do projeto (48.000 por segundo), como inteiro. Níveis em dB. Arquivos por caminho absoluto, com `/`.
- O stderr do motor é log. A interface grava em `logs/motor.log`.

## Vida do motor

1. Ao iniciar, o motor envia `pronto`. Se `protocolo` for diferente do esperado, a interface encerra e avisa.
2. A cada 2 s a interface manda `ping`. Quem responde é a thread de conversa, mesmo com a principal ocupada carregando uma biblioteca.
3. `sair`: o motor salva o take em andamento, solta a placa, responde e termina com código 0.
4. stdin fechado vale como `sair`. Sem isso, um motor órfão prenderia a placa.
5. Processo que termina sem `sair` é queda: a interface religa, abre a mesma placa e reenvia o projeto.

## Comandos

| `cmd` | Campos | Resposta | Erros próprios |
|---|---|---|---|
| `ping` | | `ocupadaMs`: há quanto tempo a thread principal está presa | |
| `sair` | | | |
| `listarPlacas` | | `placas`: lista de `{nome, caminho, entradas, saidas, taxas, blocos}` | |
| `abrirPlaca` | `nome`, `entrada` (se tiver nome diferente), `caminho` (opcional), `taxa`, `bloco` | `caminho`, `taxa`, `bloco`, `bits`, `latencia` | `placa_nao_achada`, `placa_ocupada`, `taxa_indisponivel` |
| `fecharPlaca` | | | |
| `aplicarProjeto` | `versao`, `pasta`, `projeto` | `versao`, `pluginsFaltando`: ids dos canais | `projeto_invalido` |
| `tocar` | `de` (opcional) | | `sem_placa` |
| `parar` | | | |
| `posicionar` | `amostra` | | |
| `repetir` | `ligado`, `de`, `ate` | | |
| `gravar` | `de`, `contagem` (compassos), `pistas`: lista de `{canal, entrada, arquivo}` | | `sem_placa`, `disco_cheio`, `arquivo_existe` |
| `nivel` | `canal`, e um ou mais de `db`, `pan`, `mudo`, `solo` | | `canal_desconhecido` |
| `procurarPlugins` | `pastas` (opcional) | `plugins`: lista de `{uid, nome, fabricante, instrumento, saidas}`, `problemas` | |
| `abrirJanela` | `canal`, `posicao` (0 é o instrumento) | | `sem_janela`, `plugin_faltando` |
| `fecharJanela` | `canal`, `posicao` | | |
| `salvarEstado` | `canal`, `posicao`, `arquivo` | `mudou`: falso se for igual ao último salvo | `plugin_faltando` |
| `medirLatencia` | `entrada` | `amostras`, `variacao` | `sinal_nao_achado` |
| `exportar` | `arquivo`, `de`, `ate`, `bits`, `tempoReal` | `lufs`, `picoReal` | `disco_cheio`, `cancelado` |
| `cancelar` | `alvo`: `id` do comando a cancelar | | |
| `analisarNotas` | `arquivo`, `de`, `ate` | `notas`: lista de `{inicio, confianca}` | |
| `gerarAlinhado` | `arquivo`, `de`, `ate`, `pares`: lista de `{de, para}`, `saida` | `duracao` | `disco_cheio` |

`entrada` é `"1"`, `"2"` ou `"1+2"`. `caminho` é `"asio"`, `"exclusivo"` ou `"compartilhado"`.

`nivel` serve para arrastar um controle sem criar uma versão por milímetro. Ao soltar, a interface grava o valor no projeto e manda `aplicarProjeto`.

Os comandos entram conforme as etapas: até `nivel` na 2, plugins na 3, `medirLatencia` na 4, `exportar` na 5, os dois do baixo na 6.

## Eventos

| `ev` | Campos | Quando |
|---|---|---|
| `pronto` | `protocolo`, `versao` | uma vez, ao iniciar |
| `posicao` | `amostra`, `tocando`, `gravando` | 30 vezes por segundo, só tocando ou gravando |
| `medidores` | `canais`: `{id: [esq, dir]}`, `entradas`, `mestre` | 30 vezes por segundo, pico em dB desde o último |
| `takePronto` | `canal`, `arquivo`, `corte`, `duracao`, `pico`, `cortou` | a gravação terminou, por qualquer motivo |
| `falhas` | `total`, `novas` | quando houver falha nova, no máximo 1 por segundo |
| `placaSumiu` | `nome` | a placa parou de responder |
| `placaVoltou` | `nome` | ela reapareceu; a interface pergunta se reabre |
| `pluginMudou` | `canal`, `posicao` | alguém mexeu na janela do plugin |
| `progresso` | `alvo`, `parte` (0 a 1) | exportar, procurar, analisar |
| `erro` | `codigo`, `texto` | problema sem comando associado |

Em `takePronto`, `corte` é a amostra do arquivo que corresponde à posição pedida em `gravar`, já com a latência compensada. O que vem antes é a contagem de entrada, guardada para não perder uma nota adiantada. `cortou` diz se o som bateu no teto.

## Exemplos

```json
{"id":1,"cmd":"abrirPlaca","nome":"Fast Track","taxa":48000,"bloco":256}
{"re":1,"ok":true,"caminho":"exclusivo","taxa":48000,"bloco":256,"bits":24,"latencia":1180}
{"id":2,"cmd":"gravar","de":0,"contagem":1,"pistas":[{"canal":"c2","entrada":"2","arquivo":"C:/Musicas/Teste/audio/guitarra-001.wav"}]}
{"re":2,"ok":true}
{"ev":"posicao","amostra":-60000,"tocando":true,"gravando":true}
{"ev":"takePronto","canal":"c2","arquivo":"C:/Musicas/Teste/audio/guitarra-001.wav","corte":121180,"duracao":601180,"pico":-9.4,"cortou":false}
{"id":3,"cmd":"abrirPlaca","nome":"Fast Track","taxa":96000,"bloco":256}
{"re":3,"ok":false,"erro":{"codigo":"taxa_indisponivel","texto":"oferece 44100 e 48000"}}
```

Durante a contagem, `amostra` é negativa. O exemplo está em 96 BPM: um compasso de 4/4 tem 120.000 amostras, e 1.180 é a latência da placa.
