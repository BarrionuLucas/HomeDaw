# Modelo do projeto

O projeto é uma `data class` imutável em Kotlin, salva em `projeto.json` e enviada inteira ao motor. Os nomes abaixo valem nos dois lados.

## Exemplo completo

```json
{
  "formato": 1,
  "nome": "Primeira música",
  "tom": "Mi menor",
  "taxa": 48000,
  "andamentos": [{ "tique": 0, "bpm": 96.0, "compasso": [4, 4] }],
  "click": { "ligado": true, "db": -12.0, "contagem": 1 },
  "canais": [
    {
      "id": "c1", "nome": "Bateria", "cor": "#C05A3C", "tipo": "instrumento",
      "db": 0.0, "pan": 0.0, "mudo": false, "solo": false,
      "instrumento": { "tipo": "simples", "mapa": "general-midi" },
      "efeitos": []
    },
    {
      "id": "c2", "nome": "Guitarra base", "cor": "#3C7FC0", "tipo": "audio",
      "db": -3.0, "pan": -0.3, "mudo": false, "solo": false,
      "entrada": "2",
      "efeitos": [],
      "takes": [{ "id": "t1", "arquivo": "audio/guitarra-001.wav", "inicio": 0, "corte": 121180, "duracao": 480000, "pico": -9.4, "tetoEm": null }]
    }
  ],
  "padroes": [
    {
      "id": "p1", "nome": "Verso", "compassos": 1, "passosPorCompasso": 16,
      "golpes": [
        { "peca": "bumbo", "passo": 0, "forca": 100, "desvio": 0 },
        { "peca": "caixa", "passo": 4, "forca": 100, "desvio": 0 }
      ]
    }
  ],
  "arranjo": [{ "id": "a1", "canal": "c1", "padrao": "p1", "compasso": 0, "repeticoes": 4 }],
  "clipes": [
    { "id": "k1", "canal": "c2", "arquivo": "audio/guitarra-001.wav", "inicio": 0, "corte": 121180, "duracao": 480000, "db": 0.0, "fadeEntrada": 0, "fadeSaida": 0 }
  ],
  "guia": { "fase": "gravacao", "feitos": ["tom", "bpm"], "desligado": false }
}
```

`tom` é texto livre e pode ser vazio. Só serve ao guia. `pico` e `tetoEm` do take vêm de `takePronto` e ficam salvos, para os avisos do guia continuarem depois de reabrir.

`fadeEntrada` e `fadeSaida` são os fades que a pessoa pediu. A emenda automática contra estalos é do motor e não aparece aqui (etapa 4).

Um canal com plugin troca o `instrumento` por:

```json
{ "tipo": "vst3", "uid": "...", "nome": "Kontakt 8", "fabricante": "Native Instruments", "estado": "plugins/c1-0-0003.bin", "mapa": "modern-drummer", "saidas": [0] }
```

Cada item de `efeitos` tem `uid`, `nome`, `fabricante`, `estado` e `ligado`. Um canal de `tipo` `"saida"` recebe uma saída extra de um plugin: `"origem": { "canal": "c1", "saida": 2 }`.

## Tempo

- Música em **tiques**: 960 por semínima. Uma semicolcheia tem 240.
- Áudio em **amostras**, a 48.000 por segundo.
- Conversão: `amostra = arredondar(tique * 60 / bpm / 960 * 48000)`. Em 96 BPM, uma semicolcheia dá 7.500 amostras.
- Calcule sempre a partir do tique absoluto. Somar passos arredondados acumula erro: em 100 BPM, 7.200 é exato, mas em 97 BPM não.
- Na primeira versão, `andamentos` tem um item só. O código trata como lista desde já.
- Bateria anda com o BPM. Clipe de áudio fica onde está, em amostras.

## Regras de validade

O projeto que não cumprir isto é recusado ao abrir, com a regra quebrada na mensagem. O arquivo não é alterado.

1. No máximo 32 canais. `id` único no projeto inteiro.
2. Todo `canal`, `padrao` e `origem` citado existe.
3. `corte >= 0`, `duracao > 0`, e `corte + duracao` cabe no arquivo.
4. `fadeEntrada + fadeSaida <= duracao`.
5. `bpm` de 30 a 300. `forca` de 1 a 127. `desvio` de -120 a 120 tiques. `pan` de -1 a 1.
6. `passo` menor que `compassos * passosPorCompasso`.

A regra 3 precisa do tamanho dos arquivos, então a função é `validar(projeto, tamanhos: Map<String, Long>)`, e quem lê o disco é a `Pasta`. Arquivo ausente do mapa pula a regra.

Arquivo de áudio ou plugin que não existe **não** invalida o projeto: o canal toca em silêncio, a interface mostra o que falta, e salvar mantém os dados como estavam.

`formato` maior que o conhecido: recusar e dizer que é preciso atualizar o HomeDaw. Nunca salvar por cima.

## Histórico

- `Historico(passado, atual, futuro)`, com no máximo 200 versões. Também é imutável.
- `fazer(novo)` empilha o atual e limpa o futuro. Se `novo == atual`, não faz nada.
- Arrastar um controle gera uma versão só, ao soltar.
- Nível, cor e nome entram no histórico. Posição de tocar, zoom e seleção não entram: são da tela.

## Disco

```
MinhaMusica/
  projeto.json
  audio/      guitarra-001.wav, guitarra-002.wav, ...
  plugins/    c1-0-0001.bin, ...  (canal, posição, número)
  copias/     projeto-2026-12-31-153000.json, ...
  cache/      picos das formas de onda; pode ser apagada
```

- Nomes de arquivo novo nunca repetem um existente. Take descartado continua no disco.
- Salvar: escrever `projeto.json.novo`, forçar a gravação no disco, copiar o atual para `copias/` e renomear por cima. Assim uma queda no meio nunca deixa um arquivo pela metade.
- Manter as 20 cópias mais novas.
- Salvar sozinho a cada 2 minutos se houver mudança, depois de cada take e antes de abrir plugin.
- Estado de plugin novo vira arquivo novo. Os antigos ficam, porque uma cópia ou um desfazer pode apontar para eles.

## Bateria

A grade guarda a **peça**, e o mapa converte em nota. Peças: `bumbo`, `caixa`, `aro`, `rimshot`, `chimbal-fechado`, `chimbal-aberto`, `chimbal-pedal`, `tom-1`, `tom-2`, `tom-3`, `crash-1`, `crash-2`, `ride`, `ride-cupula`, `china`, `splash`. Uma nota sem peça no mapa vira `nota-NN` e continua tocando.

Cada golpe dura um passo. Golpe que cairia antes do começo da música, por causa do `desvio`, vai para a amostra 0.

Mapas em `app/recursos/mapas/`. Notas de cada um em [notas técnicas](notas-tecnicas.md).
