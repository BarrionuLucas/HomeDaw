# Plano do HomeDaw

Proposta de 31/12/2026, aguardando aprovação.

## Em resumo

O HomeDaw grava instrumentos, usa plugins, programa bateria e mixa em até 32 canais estéreo, no Windows 10 e 11. É para uso próprio e de alguns amigos, sem fins comerciais.

**A restrição que dita o desenho:** a placa de som pede um bloco de áudio novo a cada 5 milésimos de segundo. Se ele atrasa, ouve-se um estalo. Por isso o programa se divide em dois. A **interface**, em Kotlin e Compose, é dona do projeto. O **motor**, em C++ e JUCE, é dono do som.

**A decisão em aberto:** o motor vira um programa separado, no lugar da ligação por JNI. No teste, um plugin que caiu levou o app inteiro junto com JNI. Com o motor separado, a interface continuou aberta e o religou.

**O caminho, do mais arriscado ao mais conhecido:**

1. Provar a placa e o Kontakt no Windows.
2. Gravar a primeira música, com bateria na grade, click e BPM.
3. Programar uma música inteira.
4. Gravar e editar várias pistas: copiar, cortar, colar.
5. Chegar a 32 canais, com efeitos e exportação.
6. Cravar o baixo no bumbo e guiar a produção.
7. Entregar aos amigos.

**Ainda não testado:** Windows, Kontakt e placas de verdade. É o que a etapa 1 resolve.

## 1. Panorama

Quem entrega som a cada 5 ms não pode esperar a tela, o disco nem a limpeza de memória da JVM. Daí as duas peças.

Em termos de Android, a interface é a Activity, e o motor é um Service em outro processo. Se o Service cai, a Activity continua. Entre os dois passam linhas de texto com comandos e medidores, nunca o som.

| Peça | É dona de | Nunca faz |
|---|---|---|
| Interface (Kotlin) | projeto, desfazer, telas | tocar som |
| Motor (C++) | placa, plugins, gravação, mixagem | decidir o que está no projeto |

O projeto mora na interface porque é ela que sobrevive a uma queda. Ele é uma `data class` imutável: cada edição cria uma versão nova, e desfazer é voltar à anterior. A interface envia a versão inteira, e o motor toca a última que recebeu. Assim, abrir, editar, desfazer e se recuperar de uma queda são a mesma operação.

Duas coisas nascem no motor. O **take** (cada gravação) só entra no projeto depois de gravado. O **estado dos plugins** fica em arquivo, e o desfazer não alcança o que foi mexido na janela do Kontakt.

## 2. Decisões

### Motor separado (a aprovar)

Medido no Linux, com um plugin falso que cai de propósito:

- **JNI:** caiu tudo, sem chance de salvar.
- **Separado:** a interface religou o motor e recarregou o plugin em 18 ms. Um comando vai e volta em 0,02 ms.

Com o Kontakt e a biblioteca, a recarga vai demorar bem mais.

Recomendo separar porque o motor carrega código de terceiros, e há relatos do Kontakt 8 derrubando outros programas. Também dá para encerrar um motor travado e testá-lo sozinho. O preço é manter uma conversa entre os dois e ver a janela do plugin como outro programa.

Isolar cada plugin em um processo próprio seria mais seguro ainda, mas o som teria de atravessar processos em todo bloco. O [Ardour](https://ardour.org/plugins-in-process.html) fez essa conta e não adotou.

**Se a escolha for JNI**, as mensagens ficam iguais e a etapa 1 roda dentro da JVM. Uma queda do Kontakt fecha o HomeDaw, então o app salva sozinho antes de abrir qualquer plugin.

### Threads do motor

- **Áudio**, chamada pela placa: mixa e roda os plugins. Nunca espera disco, trava, memória nova ou interface.
- **Principal:** cria plugins, abre janelas e monta a próxima versão do projeto, como a main thread do Android.
- **Disco:** lê adiantado e grava.
- **Conversa:** troca linhas com a interface.

A versão nova entra de uma vez, no começo de um bloco. Editar não interrompe o som.

### Mixer e os 32 canais

"32 canais estéreo" são canais do mixer. Entradas simultâneas são as da placa: duas, nas três placas previstas. Dá para gravar quantas vezes for preciso, de duas em duas entradas.

O mixer usa o `AudioProcessorGraph`, do JUCE, que já troca versões sem parar o som e atrasa os canais rápidos até o plugin mais lento chegar. O limite é usar um núcleo do processador. Na prova, 32 pistas gastaram em média 1,1% do prazo, sem plugins reais.

### Placas de som

O usuário escolhe a placa, e o motor usa o melhor caminho que abrir:

1. **ASIO**, o driver do fabricante.
2. **WASAPI exclusivo**, o áudio do Windows com a placa só para o HomeDaw.
3. **WASAPI compartilhado**, último recurso.

| Placa | Caminho esperado |
|---|---|
| SSL 2 | ASIO, driver oficial 5.58.07 ou mais novo |
| M-Audio Fast Track | WASAPI exclusivo, sem instalar o driver antigo |
| Teyun Q-26 | WASAPI exclusivo |

Não há código por marca: o motor pergunta à placa o que ela oferece. Outras placas devem funcionar, sem garantia.

Projetos usam 48 kHz, o teto da Fast Track, para ninguém converter o que recebe. Na Q-26, falta confirmar.

Para se ouvir sem atraso, use o monitor direto da placa. Pelo programa, a Fast Track atrasaria de 20 a 30 ms (estimativa). Cada take é recuado pela latência medida da placa e cai no tempo em que foi tocado.

### Click e BPM

O **click** é gerado pelo motor, na mesma contagem de amostras da bateria, então os dois nunca se afastam. Ele não entra no take nem no WAV exportado. Tem volume próprio, acento no primeiro tempo e contagem de um ou dois compassos antes de gravar.

O **BPM** pode ser digitado, ajustado com + e − ou batido no teclado (tap). Antes de gravar áudio, mudar o BPM não custa nada, porque bateria é nota, não som. Depois, a bateria acompanha e o áudio não. O app avisa antes e mostra quais pistas vão desencontrar.

Esticar o áudio junto fica para depois: altera o som, e o melhor é fechar o BPM antes de gravar. O arquivo do projeto já guarda uma lista de andamentos, mesmo com um item só, para que mudanças no meio da música possam entrar sem quebrar projetos antigos.

### Edição da gravação

O WAV nunca é alterado. Um clipe é uma janela para um trecho dele: arquivo, início, duração, posição, volume e fades. Copiar duplica esses números, não o áudio. Por isso colar é instantâneo e desfazer é de graça.

- Copiar, cortar, colar no cursor, duplicar e apagar, em uma ou mais pistas.
- Dividir no cursor, aparar as bordas e mover, inclusive para outra pista.
- Fades, com emenda automática de 5 ms em todo corte, para não estalar.
- Ímã na grade, que pode ser desligado.

Cortar deixa o espaço vazio. Se o resto da música andasse, sairia do lugar em relação às outras pistas. Os mesmos comandos valem para a bateria: copiar o compasso 1 e colar no 5.

### Bateria

A grade guarda a peça ("caixa", "aro"), e um mapa a converte em nota. São dois mapas, porque a nota 48 é prato no Modern Drummer e tom no General MIDI.

Um kit simples, com sons gerados pelo motor, atende quem não tem Kontakt e serve aos testes.

### Cravar o baixo no bumbo

**Viável.** O bumbo é programado, então a posição dele é exata. Só as notas do baixo precisam ser achadas no áudio.

1. O motor acha o começo de cada nota do baixo.
2. Cada nota a menos de 70 ms de um bumbo é atraída para ele. As que ficam entre dois bumbos acompanham em proporção, para não quebrar a frase.
3. O app mostra o antes e o depois, e o produtor escolhe a força e as notas que não quer mexer.
4. Aplicar cria cortes e emendas, com as mesmas peças da edição. O original fica intacto.

Medido com baixo sintético, em que a posição verdadeira é conhecida ([código da prova](provas/baixo-no-bumbo)):

| Jeito de tocar | Distância média até o bumbo | Notas a mais de 10 ms |
|---|---|---|
| Palheta | de 12,7 para 1,3 ms | de 51% para 0% |
| Dedo | de 12,7 para 2,8 ms | de 51% para 11% |

Baixo de verdade tem trastejo, arrasto e notas emendadas, e vai errar mais. Por isso existe a prévia. Condições: baixo em pista própria, uma nota por vez, de preferência gravado em linha.

Cortar e mover preserva o ataque da nota. Esticar o áudio pode borrar justamente o ataque, que é a parte que precisa coincidir com o bumbo.

### Guia de produção

A ordem de uma produção segue o custo de voltar atrás: áudio gravado não acompanha uma mudança de BPM, e volume muda em segundos. Daí seis fases: **esboço, bateria guia, gravação, montagem, mixagem e entrega**.

O app mostra a fase, o que falta e o que ele mesmo consegue medir: pico, som cortado, ruído, latência, pista sem nome, volume final. O que depende do ouvido, como equalização e escolha do take, fica como conselho.

A regra é não atrapalhar: medição aparece sozinha, conselho espera ser chamado, e nada bloqueia. Um aviso é um sinal na pista, com número, nunca uma janela na frente. Dá para desligar tudo.

As fases, as regras com o porquê e as fontes estão no [guia de produção](docs/guia-de-producao.md).

### Projeto em disco

```
MinhaMusica/
  projeto.json
  audio/    takes, nunca alterados
  plugins/  estado de cada plugin
  copias/   versões anteriores
```

JSON dá para ler e consertar. WAV abre em qualquer programa. Durante a gravação, o arquivo fica legível a cada segundo, e uma queda perde só o último trecho.

Se um plugin faltar em outro PC, o canal fica mudo, o app diz qual falta e nada se perde. A biblioteca do Kontakt nunca vai junto: cada pessoa usa a própria licença.

### Conversa entre interface e motor

Cada linha é um JSON, fácil de ler e de testar.

- **Comandos:** `abrirPlaca`, `aplicarProjeto`, `tocar`, `parar`, `gravar`, `volume`, `abrirJanela`, `salvarEstado`, `exportar`.
- **Eventos:** `placaAberta`, `placaSumiu`, `projetoAplicado`, `posicao`, `medidores`, `takePronto`, `pluginFaltando`, `falhas`, `erro`.

Se a placa sumir ou a interface fechar, o motor salva o take antes de parar.

### Licença e entrega

O projeto é AGPLv3, a licença gratuita do JUCE. Cada versão entregue tem uma tag, com o instalador e o código-fonte completo no mesmo lugar. A tela Sobre traz versão, licenças e link do código. Plugins são instalados à parte.

## 3. Etapas

Os testes automáticos rodam em Linux, no GitHub Actions e no ambiente do Claude, com placa e plugins de mentira. "Falha" é bloco atrasado ou perdido.

### Etapa 1: provar placa e Kontakt

- **Entra:** a sonda, um programa pequeno e sem Compose, que será o começo do motor. Abre a placa, conta falhas, mostra o Kontakt, toca um `.mid`, grava, mede a latência com um cabo e gera um relatório em texto.
- **Fora:** edição, mixer, projeto.
- **Passa se, na Fast Track:** o Kontakt toca 10 minutos sem falha; a janela dele abre e fecha 10 vezes; bumbo e caixa saem separados; o kit volta ao reabrir; 5 medições de latência variam menos de 1 ms; a guitarra gravada soa junto.
- **Amigos:** rodam um roteiro curto na Q-26 e na SSL 2 e devolvem o relatório. Isso não trava a etapa 2.
- **Se falhar:** com o kit simples também, o problema é a placa, e tentamos blocos de 512 ou outro caminho. Só com o Kontakt, comparamos com o programa de exemplo do JUCE.

### Etapa 2: gravar a primeira música

- **Entra:** Compose ligado ao motor, grade de 16 passos, click, contagem de entrada, BPM, uma pista de guitarra, salvar, desfazer. O guia estreia em versão mínima: pico, som cortado, nome da pista, cópia e aviso de BPM.
- **Fora:** arranjo, corte de áudio, efeitos.
- **Passa se:** dá para programar 4 compassos, gravar por cima, reabrir e ouvir igual; o click não aparece no take; com o motor encerrado pelo Gerenciador de Tarefas, o app avisa, religa e mantém o projeto.
- **Se falhar:** corrigir a conversa entre os dois antes de criar novas telas.

### Etapa 3: programar uma música inteira

- **Entra:** padrões, arranjo, intensidade, dois mapas, arrastar grooves do Kontakt.
- **Fora:** notas melódicas.
- **Passa se:** dá para montar intro, verso e refrão, e um groove arrastado toca as peças certas.
- **Se falhar:** importar o `.mid` pelo menu.

### Etapa 4: gravar e editar várias pistas

- **Entra:** vários takes, forma de onda, copiar, cortar, colar, dividir, aparar, mover, fades.
- **Fora:** esticar áudio.
- **Passa se:** com o cabo, o take cai a menos de 1 ms do original; copiar um refrão inteiro para outro lugar soa igual e sem estalo; 50 ações desfeitas voltam ao começo; tirar o USB no meio preserva a gravação.
- **Se falhar:** ajuste manual de latência por placa.

### Etapa 5: chegar a 32 canais

- **Entra:** saídas separadas do Kontakt, efeitos, busca de plugins, exportar, congelar canal (virar WAV). No guia, volume final e pico real.
- **Fora:** automação.
- **Passa se:** 32 canais tocam 10 minutos sem falha, um efeito que atrasa não tira a bateria do tempo, e o WAV exportado soa igual.
- **Se falhar:** exportar em tempo real e congelar canais.

### Etapa 6: cravar o baixo e guiar a produção

- **Entra:** a ferramenta do baixo com prévia e a versão completa do guia, com o porquê de cada item, escuta em mono e música de referência no mesmo volume.
- **Fora:** alinhar outros instrumentos.
- **Passa se:** em um baixo de verdade gravado em linha, as notas aprovadas na prévia ficam a menos de 10 ms do bumbo, sem emenda audível; e dá para levar uma música do esboço à entrega seguindo o guia, sem precisar desligá-lo.
- **Se falhar:** marcar as notas à mão e usar só o movimento.

### Etapa 7: entregar aos amigos

- **Entra:** instalador, tela Sobre, README.
- **Fora:** atualização automática.
- **Passa se:** um amigo sem Kontakt instala, grava, abre um projeto recebido, salva e devolve, e o Kontakt do dono volta igual.
- **Se falhar:** um zip que roda sem instalar.

## 4. Repositório

```
app/        Kotlin: modelo e telas
motor/      C++: núcleo, sonda e testes
contrato/   exemplos de mensagens entre os dois
licencas/   avisos de terceiros
empacotar/  instalador
provas/     testes de viabilidade
docs/       notas técnicas
```

A `main` fica estável. Cada etapa vive em um branch e entra com uma tag quando o teste dela é aprovado.

## 5. Fora da primeira versão

- **Mac e Linux:** outros drivers e instaladores.
- **Duas placas ao mesmo tempo:** os relógios se afastam uns 24 ms em 4 minutos (estimativa).
- **Esticar áudio, mudar o andamento no meio da música, automação e teclado MIDI:** não travam o uso principal.

## 6. Riscos

- **O Kontakt derruba o motor.** Sinal: a sonda fecha sozinha. Plano B: Kontakt 7, ou congelar a bateria e gravar com ele fechado.
- **O caminho ASIO só pode ser testado com a SSL 2.** Sinal: falhas no relatório dela. Plano B: WASAPI exclusivo.
- **A Q-26 abafa a guitarra ligada direto.** Sinal: faltam agudos. Plano B: uma pedaleira antes da placa.
- **O baixo de verdade confunde a ferramenta.** Sinal: muitas notas duvidosas na prévia. Plano B: marcar à mão.
- **O Windows barra programa sem assinatura.** O SmartScreen avisa, e o README ensina a seguir. O Smart App Control, do Windows 11, bloqueia sem essa opção, e [não dá para liberar um programa só](https://support.microsoft.com/en-us/windows/security/threat-malware-protection/smart-app-control-frequently-asked-questions). Plano B: assinar, o que custa [de US$ 150 a 300 por ano](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options) e ainda exige ganhar reputação. Não compensa agora.

## 7. O que depende do dono do projeto

**Antes da etapa 1**

1. Aprovar o motor separado ou manter o JNI.
2. Dizer se o Windows é 10 ou 11. No 11, ver em Segurança do Windows se o Smart App Control está ligado.
3. Testar o Kontakt com o Modern Drummer e a Fast Track fora do HomeDaw.
4. Confirmar o nome exato da Fast Track.
5. Ter um cabo que ligue a saída da placa à entrada dela, para medir a latência.

**Depois**

- Pedir aos donos da Q-26 e da SSL 2 que rodem a sonda.
- Antes da etapa 2, liberar o Maven Central (`repo.maven.apache.org`) nas configurações de rede do Claude, para compilar a interface lá também.
