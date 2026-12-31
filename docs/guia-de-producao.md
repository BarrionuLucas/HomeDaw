# Guia de produção

Como o HomeDaw orienta quem produz, do esboço à entrega. Pensado para bateria programada, com guitarra, baixo e voz gravados por cima, duas entradas por vez.

## Panorama

A restrição que dita a ordem é o **custo de voltar atrás**. Áudio gravado não acompanha uma mudança de BPM ou de tom. Volume e efeito mudam em segundos. Por isso o caminho vai do mais caro ao mais barato de refazer:

**esboço → bateria guia → gravação → montagem → mixagem → entrega**

A bateria programada dá uma folga: timbre e força das batidas podem mudar até o fim. O que trava cedo é a posição do bumbo, porque o baixo é tocado em cima dele.

## As seis fases

| Fase | O que ela decide | O que o produtor faz | O que o HomeDaw confere | Pode seguir quando |
|---|---|---|---|---|
| 1. Esboço | Tom, BPM e estrutura | Escolhe uma música de referência; toca o trecho mais difícil com click | Tom, BPM e partes preenchidos | A música inteira sai com click, sem ajustes |
| 2. Bateria guia | Posição do bumbo e tamanho das partes | Programa tudo, ainda simples; grava uma voz guia | Partes sem bateria | Toca do início ao fim sem buracos |
| 3. Gravação | A execução | Afina; ajusta o ganho no trecho mais forte; grava baixo, base, voz e detalhes | Pico, som cortado, nível baixo, ruído, latência, nome da pista | Cada parte tem um take bom e limpo |
| 4. Montagem | Qual take vale e o tempo das notas | Junta os melhores trechos; corrige só o que incomoda | Emenda sem fade; distância entre baixo e bumbo | De olhos fechados, nenhuma emenda aparece |
| 5. Mixagem | Quem lidera e onde cada um fica | Volume e lados primeiro; depois equalização, compressão e ambiência | Som cortado na saída; lados que se anulam em mono | Voz e bumbo seguem claros em mono e baixinho |
| 6. Entrega | O arquivo final | Exporta, ouve em vários aparelhos e copia o projeto | Volume percebido, pico real, cópia | O arquivo exportado foi ouvido inteiro |

## Regras

**[consenso]**: dois ou mais autores. **[opinião]**: um autor, ou escolha deste projeto.

1. **Feche tom, BPM e estrutura antes de gravar.** Refazer a base obriga a regravar o que foi tocado em cima. [consenso]
2. **Deixe folga: picos entre −12 e −6 dBFS, sendo 0 o teto.** Som cortado não tem conserto. Som baixo, em 24 bits, se levanta depois. [consenso; os números são opinião]
3. **Ouça-se com menos de 10 ms de atraso, ou pelo monitor direto da placa.** Quem se ouve atrasado perde o tempo. [consenso]
4. **Grave vários takes e monte o melhor.** Um erro se troca sem regravar tudo. [consenso]
5. **Emende onde a próxima nota cubra, com fade.** O ouvido segue a batida, não a troca. [consenso]
6. **Dê nome à pista antes de gravar.** Ninguém reconhece "Áudio 14" meses depois. [consenso]
7. **Acerte volume e lados antes dos efeitos.** Efeito escolhido com a pista sozinha costuma falhar no conjunto. [consenso]
8. **Equalize para corrigir antes de comprimir.** Um ronco grave faria o compressor abaixar a voz inteira. [opinião]
9. **Escolha quem fica com o grave mais fundo: bumbo ou baixo.** Somados, eles gastam a folga da saída. [consenso]
10. **Ouça em mono e baixinho.** Mostra o que some na caixinha do celular. [consenso]
11. **Tenha cópias em mais de um lugar.** Disco falha sem avisar, e take bom não se repete. [consenso]

## Volume na entrega

LUFS mede o volume que se percebe. dBTP é o pico real, inclusive entre as amostras.

| Quem | O que publica |
|---|---|
| Spotify | Toca a −14 LUFS. Pede pico até −1 dBTP, ou −2 se a música passar de −14 LUFS |
| Apple Music | Pede ao menos 1 dB de folga. Não publica número de LUFS |
| YouTube | Não achamos número em página oficial |
| EBU R 128 | −23 LUFS e até −1 dBTP, para rádio e TV |

O HomeDaw só avisa se o pico passar de −1 dBTP. O volume aparece como informação, porque os próprios especialistas discordam de tratar −14 como meta.

## Como aparece na tela

**Princípio: medição aparece sozinha, conselho espera ser chamado, nada bloqueia.** O que irrita é dica fora de hora.

- Um painel que se recolhe, com as seis fases e até quatro itens em cada uma. O que o programa mede se marca sozinho.
- Um aviso é um sinal na pista, com número: "Guitarra 1 bateu no teto em 1:12". Sem janela na frente. Durante a gravação, só a luz do medidor acende.
- O aviso mais valioso é o de custo: "Mudar o BPM agora: 4 pistas de áudio não acompanham".
- Dá para desligar o guia inteiro ou calar um aviso.

O programa mede só o que dá para medir com confiança. Referência, melhor take, equalização, compressão e ambiência são conselho: quem decide é o ouvido.

## O que entra em cada etapa do plano

| Etapa | Verificação | Confiança |
|---|---|---|
| 1 | Latência com cabo; ruído em silêncio | Alta |
| 2 | Painel mínimo; pico, som cortado, nome da pista, cópia; aviso de BPM com áudio gravado | Alta |
| 2 | Nível baixo e ruído durante a contagem de entrada | Média: falta definir o limite em cada placa |
| 3 | Partes sem bateria; notas fora da grade | Alta no fato, não na intenção |
| 4 | Emenda sem fade | Alta |
| 5 | Volume percebido, pico real, som cortado na saída | Alta |
| 5 | Lados que se anulam em mono | Média: pede escuta |
| 6 | Distância entre baixo e bumbo; versão completa do painel | Média: não mede groove |

A latência vem primeiro. Se ela estiver errada, a ferramenta do baixo culparia o músico por um atraso da placa.

## Onde as fontes discordam

- **Nível de gravação:** uma fala em média de −20 dBFS com picos raros até −6; outra, em trecho mais forte entre −12 e −10.
- **Volume final:** o Spotify sugere −14 LUFS; o engenheiro Ian Shepherd rejeita o número como meta.
- **Bumbo abaixando o baixo (sidechain):** comum com baixo sintetizado; com baixo elétrico, só quando houver motivo.

O consenso vem quase todo de autores diferentes da mesma revista, a Sound On Sound.

## Fontes

- Spotify: [normalização de volume](https://support.spotify.com/us/artists/article/loudness-normalization/)
- Apple: [Apple Digital Masters](https://www.apple.com/apple-music/apple-digital-masters/docs/apple-digital-masters.pdf)
- EBU: [R 128](https://tech.ebu.ch/publications/r128)
- AES: [recomendação TD1008](https://aes2.org/wp-content/uploads/2024/01/20210924_TD1008_v3.13.pdf)
- Ian Shepherd: [por que não mirar um número](https://productionadvice.co.uk/no-lufs-targets/)
- Recording Academy: [organização de projetos](http://www2.grammy.com/pdfs/recording_academy/producers_and_engineers/dawguidelines-full_v1.pdf)
- NN/g: [ajuda na hora certa](https://www.nngroup.com/articles/onboarding-tutorials/)
- Sound On Sound: [pré-produção](https://www.soundonsound.com/people/truth-about-demos-part-2), [base e estrutura](https://www.soundonsound.com/techniques/making-modern-metal-part-1), [níveis](https://www.soundonsound.com/sound-advice/q-how-do-set-my-daw-levels-match-my-hardware), [gravação caseira](https://www.soundonsound.com/sound-advice/q-whats-most-useful-upgrade-can-make-improve-my-home-recordings), [latência](https://www.soundonsound.com/techniques/living-latency), [edição](https://www.soundonsound.com/techniques/creative-editing), [montagem de takes](https://www.soundonsound.com/techniques/comp-together-0), [antes da mixagem](https://www.soundonsound.com/techniques/pre-mix), [mixagem](https://www.soundonsound.com/techniques/mixing-essentials), [baixo](https://www.soundonsound.com/techniques/mixing-bass), [baixo elétrico](https://www.soundonsound.com/techniques/mixing-di-bass-guitar)
