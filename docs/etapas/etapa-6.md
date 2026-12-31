# Etapa 6: cravar o baixo e guiar a produção

**Objetivo:** alinhar com o bumbo um baixo gravado fora do tempo, com prévia, e completar o guia.

**Antes de começar:** leia e rode `provas/baixo-no-bumbo/prova_baixo.py`. O algoritmo já existe e foi medido lá. Esta etapa o traz para dentro do app.

**Quem faz o quê:** o motor acha as notas e gera o áudio, porque é trabalho de som. A interface decide o que mover, porque é regra, e regra em Kotlin puro é fácil de testar.

---

## 6.1 Achar as notas do baixo [R]

**Arquivo:** `motor/nucleo/AchadorDeNotas.h/.cpp`, comando `analisarNotas`

- Porte de `achar_notas`: passo grosso com espectro de 2.048 amostras a cada 240; passo fino pela subida do som acima de 300 Hz, comparando com o maior valor do ciclo anterior.
- `confianca`: 1 para ataque claro; 0,5 quando só o passo grosso achou, como em nota ligada.
- Roda em segundo plano, com `progresso`, e nunca na thread de áudio.

**Testes:** gere os áudios com a prova em Python (`--demo` ou uma variação) e guarde só a semente e as posições esperadas. O porte deve achar as mesmas notas, com diferença de até 1 ms.

## 6.2 Casar notas e bumbos

**Arquivo:** `app/.../modelo/Alinhamento.kt`, funções puras

- Bumbos vêm do arranjo, já em amostras. Se a bateria for áudio, use `analisarNotas` nela.
- Porte de `calcular_destinos`: cada bumbo atrai a nota mais próxima em até 70 ms; as notas entre dois bumbos acompanham em proporção; a ordem nunca se inverte.
- `forca` de 0 a 100%. Começa em 80%.
- Uma nota pode ser travada (não mexe) ou solta da ligação com o bumbo.
- Some o atraso do som do bumbo: meça uma vez por kit, pedindo ao motor a posição do primeiro ataque em relação à nota.

**Testes:** os mesmos casos da prova, e nenhum resultado troca a ordem das notas.

## 6.3 Gerar o áudio alinhado [R]

**Arquivo:** `motor/nucleo/Alinhador.h/.cpp`, comando `gerarAlinhado`

- Porte de `cravar` e `esticar_fim`: corta 4 ms antes de cada ataque, emenda com 5 ms de cruzamento, e alonga o fim da nota repetindo ciclos inteiros quando sobra espaço.
- Gera um WAV novo em `audio/`. A interface troca o clipe pelo novo. O original continua no disco e nos `takes`, e desfazer volta a ele.

**Testes:** refaça a medição da prova no áudio gerado, com força de 100%. Palheta: média abaixo de 2 ms e nenhuma nota a mais de 10 ms. Dedo: média abaixo de 4 ms. Nenhum salto maior que 1,5 vez o do original.

## 6.4 Tela de prévia

- Baixo e bumbo um sobre o outro. Cada nota com uma seta de onde está para onde vai; as de confiança baixa em outra cor.
- Ouvir antes e depois, alternando durante a repetição do trecho, sem aplicar.
- Força, janela, travar nota, aplicar, cancelar.
- Avisar se a latência da placa não foi medida: um atraso da placa pareceria erro do músico.

## 6.5 Guia de produção completo

- "Por quê?" em cada item, com o texto do [guia](../guia-de-producao.md).
- Escuta em mono e em volume baixo, por botões no mestre.
- Música de referência: um arquivo fora do projeto, no mesmo volume da mixagem, que nunca entra na exportação.
- Distância média entre baixo e bumbo, como informação.
- Itens novos: emenda sem fade, lados que se anulam em mono (correlação abaixo de 0 por mais de 3 s), pico real acima de −1 dBTP, partes sem bateria.

---

## Aceite do dono

1. Gravar um baixo de verdade, em linha, por cima da bateria. Abrir a ferramenta. **Passa:** acha quase todas as notas, e as duvidosas estão marcadas.
2. Aplicar e ouvir. **Passa:** soa junto com o bumbo, sem emenda audível.
3. Desfazer. **Passa:** volta o original.
4. Levar uma música do esboço à entrega seguindo o guia. **Passa:** nenhuma vontade de desligá-lo.

Se o baixo de verdade for pior que o da prova, guarde o trecho (com autorização do dono, fora do repositório), anote o que confundiu o algoritmo e chame o agente `motor`.
