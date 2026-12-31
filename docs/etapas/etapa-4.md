# Etapa 4: gravar e editar várias pistas

**Objetivo:** gravar várias passadas, montar a melhor e editar: copiar, cortar, colar, dividir, aparar, mover.

**Fora:** esticar áudio, alinhar baixo.

**A ideia que simplifica tudo:** um clipe é uma janela para um trecho do WAV. Toda edição muda números em uma `data class`. O arquivo nunca é tocado, e colar é instantâneo.

---

## 4.1 Várias pistas e takes

- Armar até duas pistas para gravar, uma por entrada, ou uma estéreo com 1+2.
- Todo take fica guardado no canal, em `takes`. O novo entra por cima do trecho gravado; o antigo continua na lista.
- Gravar com repetição: cada volta vira um take.
- **Montar o melhor:** selecionar um trecho, escolher um take, "usar aqui". A função `usarTake(canal, take, de, ate)` abre espaço no trecho e põe um clipe do take, na posição em que ele foi tocado.

## 4.2 Forma de onda

- Em Kotlin, em segundo plano: ler o WAV e guardar o mínimo e o máximo de cada 256 amostras em `cache/`. Para ver de longe, juntar de 16 em 16.
- A onda aparece aos poucos durante a leitura. O cache pode ser apagado a qualquer momento.
- Leia WAV de 16, 24 e 32 bits, e tolere um cabeçalho com tamanho errado: acontece em arquivo de gravação interrompida.

**Testes:** seno conhecido dá os picos certos; WAV cortado no meio é lido até onde dá.

## 4.3 Operações de edição

**Arquivo:** `app/.../modelo/Edicao.kt`. Funções puras: recebem o projeto e devolvem outro.

`Selecao(canais, de, ate)` em amostras. `Copiado` guarda clipes com posição relativa ao começo da seleção e a ordem relativa das pistas.

| Função | O que faz |
|---|---|
| `dividir(p, canais, em)` | Clipe que passa por `em` vira dois. O segundo tem `corte` maior. O fade antigo fica nas pontas de fora, e a divisão não cria fade: os dois pedaços continuam um no outro. |
| `apagar(p, sel)` | Remove só o que está dentro. Clipe que atravessa é aparado, ou dividido se a seleção estiver no meio. O espaço fica vazio. |
| `copiar(p, sel): Copiado` | Não muda o projeto. Clipe que atravessa a seleção entra aparado. |
| `cortar(p, sel)` | `copiar` e depois `apagar`, em uma versão só do histórico. |
| `colar(p, copiado, canal, em)` | Abre espaço com `apagar` no destino e insere. Várias pistas mantêm a ordem a partir do canal escolhido. Pista de tipo diferente recusa, com aviso. |
| `duplicar(p, sel)` | Cola logo depois do fim da seleção. |
| `mover(p, ids, delta, canal)` | Move clipes. O que estiver no destino é aparado, como em `colar`. |
| `aparar(p, id, borda, em)` | Muda o começo ou o fim. Nunca passa do que existe no arquivo. |
| `fade(p, id, borda, tamanho)` | A soma dos dois fades nunca passa da duração. |

Regras: posição nunca negativa; clipe com menos de 64 amostras é descartado; `id` novo para todo clipe criado.

**Testes**

- Um por linha da tabela, com seleção antes, depois, cobrindo, dentro e atravessando o clipe.
- `cortar` seguido de `colar` no mesmo lugar toca igual ao original. Compare as amostras que cada clipe produz, não a lista de clipes.
- 500 operações aleatórias: o projeto continua válido em todas, e desfazer tudo volta ao começo.

## 4.4 Seleção, gestos e atalhos

- Arrastar no fundo seleciona um trecho, em uma ou mais pistas. Clicar em um clipe o seleciona inteiro. Arrastar as bordas apara. Arrastar os cantos de cima faz fade.
- Ímã: compasso, tempo, semicolcheia ou desligado. Segurar Alt desliga na hora.
- Ctrl+C, Ctrl+X, Ctrl+V (cola no cursor), Ctrl+D duplica, S divide no cursor, Delete apaga, setas movem pela grade.
- Os mesmos comandos valem para blocos de bateria no arranjo.
- Zoom com Ctrl e roda do mouse, centrado no cursor.

## 4.5 Fades e emendas no motor [R]

A emenda automática é do motor. Não fica no projeto, e a pessoa não precisa pensar nela. Para cada borda de clipe:

1. **Continuação:** o vizinho é do mesmo arquivo e começa exatamente onde este termina, na linha do tempo e no arquivo. Não faça nada. É o caso de um clipe só dividido, e o som tem de sair idêntico ao original.
2. **Vizinho diferente encostado:** cruze os dois por 240 amostras, com potência constante. O que termina continua tocando 240 amostras além do fim, se o arquivo tiver, enquanto o outro sobe. Sem essa sobreposição haveria um buraco de volume na emenda.
3. **Borda solta, ou arquivo sem sobra:** fade de 240 amostras para dentro do clipe.

`fadeEntrada` e `fadeSaida`, pedidos pela pessoa, somam a isso e são de potência constante.

**Testes:** seno dividido em 20 pontos sai idêntico, amostra por amostra; colar um trecho sobre outro não tem salto maior que 1,5 vez o do original; em dois trechos do mesmo ruído encostados, o volume na emenda não cai mais que 1 dB.

## 4.6 Perfil de latência por placa

- A medição e o perfil já existem desde a etapa 2. Aqui, se mudar placa, caminho, taxa ou bloco, o app avisa que falta medir e usa a latência informada até lá.
- Tela com os perfis salvos, a data de cada medição e um botão para medir de novo.
- Ajuste manual em milissegundos, para quem não tem o cabo.

## 4.7 Placa que some durante a gravação [R]

- `placaSumiu` durante a gravação: `takePronto` chega antes, com o que foi gravado. A interface cria o clipe e mostra uma faixa.
- `placaVoltou`: oferecer reabrir. Não reabrir sozinho, porque a pessoa pode ter trocado de placa.

---

## Aceite do dono

1. Gravar três takes do mesmo trecho e montar um com pedaços dos três. **Passa:** nenhuma emenda audível.
2. Copiar o refrão inteiro, com guitarra e bateria, e colar mais adiante. **Passa:** soa igual, sem estalo.
3. Cortar, dividir, aparar, mover e desfazer 50 vezes. **Passa:** volta exatamente ao começo.
4. Com o cabo, gravar o próprio click. **Passa:** cai a menos de 1 ms do original.
5. Tirar o USB no meio de uma gravação. **Passa:** o que foi tocado até ali está salvo.
