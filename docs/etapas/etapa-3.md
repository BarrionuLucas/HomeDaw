# Etapa 3: programar uma música inteira

**Objetivo:** montar intro, verso e refrão com vários padrões, com intensidade nos golpes, e tocar tudo com o Kontakt.

**Fora:** notas melódicas, mudança de andamento, teclado MIDI.

---

## 3.1 Vários padrões

- Criar, duplicar, renomear e apagar. Apagar um padrão usado no arranjo pergunta antes e diz quantas vezes ele aparece.
- Tamanho de 1 a 4 compassos. 16 passos por compasso em 4/4, 12 em 3/4 ou em tercinas.
- Aumentar o tamanho mantém os golpes; diminuir esconde os de fora e só apaga ao salvar, para que desfazer funcione.

**Testes:** funções puras em `modelo/Padroes.kt`, uma por operação, com desfazer.

## 3.2 Intensidade dos golpes

- Arrastar para cima ou para baixo em um golpe muda a `forca`. A altura da barra mostra o valor.
- Três atalhos: normal (100), forte (120), fantasma (40).
- "Humanizar" soma uma variação pequena de força e de `desvio`, com limite escolhido. Gera uma versão no histórico, então dá para desfazer. Use uma semente guardada, para o mesmo pedido dar o mesmo resultado nos testes.

## 3.3 Arranjo

- Linha do tempo por compassos. Pôr, mover, repetir, apagar, copiar, cortar e colar blocos de padrão.
- Dois blocos no mesmo canal não se sobrepõem: o que chega empurra o corte do que estava.
- Nomes de parte (intro, verso, refrão) em uma faixa no alto. Servem para navegar e para o guia.
- Repetir um trecho enquanto toca: arrastar na régua marca começo e fim.

**Testes:** cada operação em função pura; no motor, a `Partitura` de um arranjo de exemplo confere com um arquivo esperado.

## 3.4 Mapas de notas

- `general-midi.json` e `modern-drummer.json` em `app/recursos/mapas/`, a partir da tabela das [notas técnicas](../notas-tecnicas.md).
- Tela com peça e nota, um botão que toca cada peça, e edição da nota. Mapa mudado pelo usuário é salvo como novo, em `%APPDATA%/HomeDaw/mapas/`.
- Trocar de mapa não muda a grade, porque ela guarda a peça.

**Cuidado:** a coluna do Modern Drummer veio de manuais e não foi conferida no instrumento. No aceite, o dono toca as peças uma a uma e corrige.

## 3.5 Kontakt no canal de bateria [R]

**Mensagens:** `procurarPlugins`, `abrirJanela`, `fecharJanela`, `salvarEstado`, `pluginMudou`, `progresso`.

- No canal, escolher entre kit simples e um plugin da lista. `procurarPlugins`, `abrirJanela` e `salvarEstado` já estão no [contrato](../contrato.md).
- Salvar o estado do plugin ao fechar a janela, ao salvar o projeto e ao trocar de plugin. Se `mudou` for falso, não crie arquivo novo.
- Plugin faltando: o canal mostra o nome dele e "não está neste computador". Oferecer o kit simples só para ouvir, sem apagar os dados do plugin.
- Mais de 3 quedas em 1 minuto: dizer qual foi o último plugin aberto e oferecer abrir o projeto sem ele, mantendo os dados.
- Ao lado do botão de abrir o Kontakt, explicar em uma linha como escolher o mapa e como criar saídas separadas, com link para o texto completo.

**Testes, com plugin falso:** estado salvo e reaberto; projeto com `uid` desconhecido abre, toca em silêncio, salva e mantém os dados iguais.

## 3.6 Arrastar grooves

- Soltar um `.mid` sobre o canal de bateria cria um padrão no compasso onde foi solto. Também pelo menu, para quando arrastar não funcionar.
- Compose: `Modifier.dragAndDropTarget`; os arquivos chegam por `DataFlavor.javaFileListFlavor`. Copie o arquivo na hora, antes de qualquer outra coisa: o do Kontakt pode ser temporário.
- Ler com `javax.sound.midi.MidiSystem`, que vem no JDK.
- Cada nota vai para o passo mais próximo, e a diferença fica em `desvio`. Assim o balanço original se mantém.
- Nota para peça pelo mapa do canal. Sem correspondência, vira `nota-NN`.

**Testes:** um `.mid` com balanço conhecido volta com as mesmas posições, com diferença de no máximo 1 tique; tercinas não caem em passos errados; arquivo inválido dá uma mensagem clara.

---

## Aceite do dono

1. Montar intro, verso e refrão com três padrões. **Passa:** toca na ordem, sem buraco.
2. Escolher o Kontakt com o Modern Drummer, salvar, fechar e abrir. **Passa:** o kit volta igual.
3. Conferir o mapa, tocando peça por peça. **Passa:** cada peça toca o que diz. Corrigir as que não.
4. Arrastar um groove do Modern Drummer. **Passa:** soa como no Kontakt.
5. Copiar o verso e colar depois do refrão. **Passa:** igual ao original.
