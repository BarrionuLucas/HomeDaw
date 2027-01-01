# Etapa 1: provar placa e Kontakt

**Objetivo:** um programa pequeno para Windows, a **sonda**, que responda se a placa e o Kontakt funcionam com o nosso código. Ela já nasce com as peças que o motor vai usar depois.

**Fora:** Compose, projeto, mixer, edição, conversa por linhas.

**Antes de começar:** leia [notas técnicas](../notas-tecnicas.md) inteiro e olhe `provas/viabilidade`, que já hospeda um VST3 falso e serve de ponto de partida. Não copie o `BufferingAudioReader` de lá: ele usa trava.

```
motor/
  CMakeLists.txt
  nucleo/    sem janela, testável em Linux
  placa/     abrir placa, escada, placa falsa (também usada pelo motor nos testes)
  plugins/   procurar e hospedar
  sonda/     janela e main
  testes/    testes e plugins falsos
```

Espaço de nomes `homedaw`. C++20. Nomes em português, sem acento no código.

---

## 1.1 Esqueleto do motor, testes e compilação automática

**Arquivos:** `motor/CMakeLists.txt`, `motor/testes/main.cpp`, `.github/workflows/motor.yml`

**Faça**

- JUCE 9.0.7 por `FetchContent`, como em `provas/viabilidade/CMakeLists.txt`.
- Um alvo de console `testes`, com `juce_add_console_app`, que roda todos os `juce::UnitTest` com `juce::UnitTestRunner` e devolve código diferente de 0 se algum falhar. Registre no CTest.
- As fontes de `nucleo/`, `placa/` e `plugins/` ficam em listas do CMake e são compiladas dentro de cada alvo.
- Workflow com um trabalho em `ubuntu-latest`: instala os pacotes do `CLAUDE.md`, compila em Release e roda `ctest --output-on-failure`. Dispara em push nos branches `etapa-*` e cancela a execução anterior do mesmo branch. O botão de disparo manual (`workflow_dispatch`) só aparece quando o arquivo já está na `main`.

**Cuidado:** não crie biblioteca estática com módulos do JUCE ligados como `PUBLIC`. Eles são compilados de novo em cada alvo que os recebe e o resultado são símbolos duplicados. Por isso as listas de fontes.

**Pronto quando:** um teste de exemplo passa no Linux daqui e no GitHub Actions.

---

## 1.2 Sequenciador e kit simples [R]

**Arquivos:** `nucleo/Nota.h`, `nucleo/Sequenciador.h/.cpp`, `nucleo/KitSimples.h/.cpp`, `nucleo/LeitorDeMidi.h/.cpp`

**Faça**

```cpp
struct Nota { int64_t inicio; int32_t duracao; uint8_t numero; uint8_t forca; }; // em amostras

class Sequenciador {
public:
    void trocarNotas (std::unique_ptr<std::vector<Nota>>, int64_t ciclo = 0); // thread principal; ciclo > 0 repete
    void bloco (int64_t inicio, int amostras, juce::MidiBuffer& saida) noexcept; // thread de áudio
    void parar (juce::MidiBuffer& saida) noexcept; // thread de áudio: note-off do que está soando
};
```

- A troca de notas usa `nucleo/TrocaSemTrava.h`, que já está pronta e testada. Não reescreva.
- `bloco` emite cada nota no deslocamento exato dentro do bloco. A nota que termina em outro bloco recebe o note-off lá. Ao parar ou pular de posição, emite note-off de tudo que ficou soando.
- `juce::MidiBuffer::addEvent` pode alocar. Chame `Sequenciador::reservar` (8.192 bytes) em todo buffer de MIDI antes de o áudio começar, e limite a 512 eventos por bloco. Cada evento ocupa 9 bytes no buffer, então 4.096 não bastariam. O corte só descarta note-on, nunca note-off.
- `LeitorDeMidi` lê `.mid` com `juce::MidiFile`, junta as trilhas e devolve `Musica`: as notas a 48 kHz e a duração para repetir, em compassos inteiros. Conta o compasso em que a última nota começa e o silêncio até o fim da trilha.
- Um groove embutido de 4 compassos a 96 BPM: bumbo nos tempos 1 e 3, caixa no 2 e no 4, chimbal em colcheias, crash no primeiro tempo. Cada nota dura uma semicolcheia (7.500 amostras).
- `KitSimples`: som gerado, sem samples. 16 vozes criadas de antemão. Mapa General MIDI: bumbo (seno que cai de 110 para 48 Hz), caixa (ruído com um seno de 190 Hz), chimbal (ruído agudo curto; aberto dura mais e é cortado pelo fechado), tons, pratos.

**Testes**

- Notas em posições que caem no meio, no começo e na última amostra de um bloco saem na amostra exata, com blocos de 64, 256, 441 e 512.
- Trocar as notas enquanto toca não perde nem duplica note-off.
- O kit é silencioso sem notas e nunca passa de 0 dBFS com 16 golpes juntos.

**Cuidado:** acumular `inicio += passo` arredondado desloca o fim da música. Calcule cada posição a partir do tique absoluto.

---

## 1.3 Gravador que sobrevive a uma queda [R]

**Arquivos:** `nucleo/Gravador.h/.cpp`

**Faça**

- WAV de 24 bits a 48 kHz, mono ou estéreo, com `AudioFormatWriter::ThreadedWriter` em uma `TimeSliceThread` própria e memória para 4 s.
- `setFlushInterval (48000)`: o cabeçalho é regravado a cada segundo, e o arquivo fica legível mesmo se o programa morrer.
- `comecar (arquivo, canais)`, `escrever (dados, amostras) noexcept` na thread de áudio, `terminar()` devolve duração, pico e `tetoEm`: a primeira amostra em que o som bateu no teto (3 seguidas em 0 dBFS), ou nada.
- Se `write` devolver falso, a memória encheu: conte como falha e siga, sem parar a gravação.
- Nunca sobrescrever: se o arquivo existe, erro.

**Testes**

- Grava 10 s de seno e lê de volta com diferença menor que 1 passo de 24 bits.
- O executável de testes chama a si mesmo com `--gravar-ate-morrer`, mata o filho depois de 3 s e confere que o WAV abre e tem pelo menos 2 s.

---

## 1.4 Detector de falhas e medidor de latência

**Arquivos:** `nucleo/DetectorDeFalhas.h/.cpp`, `nucleo/MedidorDeLatencia.h/.cpp`

**Detector.** Chamado no começo e no fim de cada bloco. Conta uma falha quando:

- o intervalo entre dois começos passa de 1,5 vez a duração do bloco, depois dos primeiros 2 s; ou
- o processamento demorou mais que o bloco; ou
- `AudioIODevice::getXRunCount()` aumentou (ignore se devolver negativo).

Guarda também média, 99% e máximo do tempo de processamento, em uma tabela fixa, sem alocar.

**Medidor.** Toca 5 pulsos com 500 ms de distância, cada um uma varredura de 200 a 8.000 Hz em 10 ms, a -12 dBFS. Grava a entrada e acha cada pulso por correlação. Devolve a mediana e a variação (maior menos menor), em amostras. Vale o pulso com correlação normalizada de 0,6 ou mais; com menos de 4 pulsos válidos, erro `sinal_nao_achado`.

**Testes**

- Relógio falso com um bloco atrasado e um lento: conta exatamente 2.
- Entrada falsa com atraso de 1.234 amostras, 20 dB mais baixa e com chiado a -50 dBFS: devolve 1.234, com erro de no máximo 1.
- Entrada muda: `sinal_nao_achado`.

---

## 1.5 Placa de som, com a escada de caminhos [R]

**Arquivos:** `placa/Placa.h/.cpp`, `placa/Escada.h/.cpp`, `placa/PlacaFalsa.h/.cpp`

**Faça**

- Use `AudioIODeviceType` direto, nunca `AudioDeviceManager`: ele pula sozinho para outro dispositivo quando a placa some.
- Tipos no Windows, com `JUCE_ASIO=1`: `createAudioIODeviceType_ASIO()`, `createAudioIODeviceType_WASAPI (WASAPIDeviceMode::exclusive)` e `(WASAPIDeviceMode::shared)`. Em Linux, só a placa falsa.
- `listar()`: para cada tipo, `scanForDevices()` e os nomes. No ASIO, um nome é entrada e saída. No WASAPI, entrada e saída têm nomes diferentes, como "Microfone (Fast Track)" e "Alto-falantes (Fast Track)": case os dois pelo texto do último parêntese, sem contar o número que o Windows ou o JUCE põem no nome ("2- Fast Track", " (2)"). Sem par, liste separados e deixe a pessoa escolher.
- `abrir (pedido)`: tenta ASIO, exclusivo e compartilhado, nessa ordem, ou só o caminho pedido. Guarda o motivo de cada recusa, porque vai para o relatório. Se a pessoa pediu uma entrada, só vale um caminho que a tenha. Um driver ASIO que não inicia recusa com o erro dele, não por causa da taxa. No exclusivo, se um bloco der erro, tente os dois seguintes.
- Taxa: 48.000. No ASIO, precisa estar em `getAvailableSampleRates()`. No WASAPI a lista é incompleta (ver notas técnicas): tente abrir assim mesmo, e só depois recuse, com a lista do que a placa oferece. No compartilhado o Windows converte a taxa, então uma recusa ali não é por causa dela.
- Bloco: o menor de `getAvailableBufferSizes()` que seja maior ou igual ao pedido; se não houver, o maior.
- Placa que some: o Windows nem sempre avisa (ver [notas técnicas](../notas-tecnicas.md)), então há vários sinais:
  - `audioDeviceError`;
  - `audioDeviceStopped`, ou reinício, sem termos pedido (o driver ASIO reinicia quando mexem no painel dele, e o take acaba ali). Nos primeiros 2 s depois de abrir o reinício é aceito, porque o driver reage à taxa pedida: `acomodada()` diz quando já dá para gravar;
  - taxa diferente de 48.000;
  - o nome fora da lista do Windows em duas olhadas seguidas, uma por segundo (nunca a lista do ASIO, que mostra o driver sem o aparelho);
  - 2 s sem chamada de áudio;
  - menos da metade do som esperado em 2 s, ou mais de 1,5 s de som em meio segundo.
- Perdida a placa: termine a gravação em andamento, feche, avise o motivo e procure a cada 2 s até o Windows voltar a vê-la. Reabrir é decisão da pessoa, e uma tentativa que falha não cancela a procura.
- Criar, abrir e fechar dispositivos só na thread principal. No ASIO, destrua o dispositivo anterior antes de criar outro.

**`PlacaFalsa`** implementa `AudioIODeviceType` e `AudioIODevice`, chama o callback em uma thread própria e devolve a saída na entrada com um atraso escolhido. Fica em `placa/`, e não em `testes/`, porque o motor da etapa 2 também a usa.

**Testes:**

- ASIO recusa e exclusivo abre: escolhe o exclusivo e guarda o motivo do ASIO.
- Placa só de 44.100: erro com as taxas.
- Some no meio da gravação: o WAV fica completo até ali, e o aviso sai uma vez só.
- Pedido de 256 em placa que oferece 160, 480 e 960: abre com 480.

---

## 1.6 Hospedar plugins [R]

**Arquivos:** `plugins/Procura.h/.cpp`, `plugins/Hospedeiro.h/.cpp`, `testes/plugins/KitFalso.cpp`, `testes/plugins/KitQueCai.cpp`

**Procura.** O próprio executável, chamado com `--procurar <arquivo.vst3> <resposta.xml>`, abre um plugin, escreve a descrição no arquivo de resposta e termina. A resposta não vai pelo stdout porque os plugins escrevem nele, e a leitura ficaria presa junto com um plugin travado. O processo principal chama um por vez, com limite de 60 s. O que cair ou travar vai para uma lista de problemas e não é tentado de novo, a menos que a pessoa peça. Guarde o resultado em `%APPDATA%/HomeDaw/plugins.xml`. Pasta padrão: `C:/Program Files/Common Files/VST3`.

**Hospedeiro**

- `VST3PluginFormat` completo, do módulo `juce_audio_processors`.
- Ordem: criar, `enableAllBuses()` conferindo o retorno, `prepareToPlay()`, `setStateInformation()` se houver estado salvo.
- Janela: `createEditorAndMakeActive()` dentro de uma `DocumentWindow` própria. Fechar destrói o editor; abrir de novo cria outro. Não chame `hasEditor()` antes, porque ele cria um editor temporário.
- Informe o `AudioPlayHead` inteiro: amostra, BPM, posição musical, início do compasso, fórmula de compasso, tocando.
- Ao sair: pare o áudio, destrua a janela, destrua o plugin.

**Testes**

- Acha e abre o `KitFalso` (copie de `provas/viabilidade/plugin`), com 16 saídas estéreo, e cada nota sai na saída certa.
- O estado salvo volta igual em uma instância nova. O `KitFalso` da prova não guarda nada: acrescente um número que ele devolva em `getStateInformation`.
- `KitQueCai` derruba só o processo da procura, entra na lista de problemas, e a procura segue para o próximo.
- Um plugin que dorme para sempre é encerrado no limite de tempo.

**Cuidado:** o Kontakt demora e pode mostrar as próprias janelas durante a procura. O limite é por arquivo.

---

## 1.7 Janela da sonda

**Arquivos:** `sonda/main.cpp`, `sonda/Janela.h/.cpp`

Uma janela só, de 900 por 680, em cinco blocos de cima para baixo:

1. **Placa:** lista de placas, caminho (automático, asio, exclusivo ou compartilhado), bloco, botão Abrir, e depois de aberta: caminho, taxa, bloco, latência informada. Medidor das duas entradas e da saída. Se a placa sumir, termina a gravação, mostra o motivo e avisa quando ela voltar, sem reabrir sozinha. Gravar, medir e testar só depois de `acomodada()`, inclusive em cada uma das 5 aberturas da medição de latência.
2. **Falhas:** contador grande, botão Zerar, tempo decorrido.
3. **Bateria:** escolha entre kit simples e plugin; Procurar plugins; Abrir janela; Tocar groove; Carregar `.mid`; um medidor para cada saída estéreo do plugin, até 8.
4. **Gravação:** entrada 1, 2 ou 1+2; Gravar por cima; Ouvir junto.
5. **Testes:** Medir latência, Teste de 10 minutos, Salvar relatório.

- Botão que não pode ser usado fica apagado, com uma frase curta dizendo o que falta.
- A sonda não manda a entrada para a saída. Para se ouvir, use o monitor direto da placa. Isso evita microfonia.
- **Medir latência** abre a placa 5 vezes. Cada abertura toca os 5 pulsos da 1.4 e dá uma mediana. O valor final é a mediana das 5, e a variação é a maior menos a menor delas.
- Ao fechar, guarda placa, plugin e estado do plugin em `%APPDATA%/HomeDaw/sonda.xml`. Ao abrir, restaura.
- "Ouvir junto" recua a gravação pela latência medida. Sem medição, usa a informada e avisa.
- Chamada com `--procurar`, a sonda só chama `descreverPlugin` e sai, sem abrir janela. Procurar plugins roda fora da thread principal e pula o que já deu problema, a não ser que a pessoa peça de novo.
- Ao fechar com gravação em andamento, termina o arquivo antes.

**Teste:** abrir a janela em Linux com `xvfb-run`, com a placa falsa, tocar o groove por 5 s e sair com código 0.

---

## 1.8 Relatório em texto

**Arquivos:** `nucleo/Relatorio.h/.cpp`

Salva em `Documentos/HomeDaw/relatorio-AAAA-MM-DD-HHMM.txt`:

- versão da sonda, do Windows e do JUCE, processador e memória;
- placa: nome, cada caminho tentado e o motivo da recusa, taxas e blocos oferecidos;
- latência informada, as 5 medidas, mediana e variação;
- plugin: nome, versão, número de saídas, quantas vezes a janela abriu;
- cada teste: duração, falhas, tempos de processamento;
- uma linha final, com o motivo:
  - **PASSOU:** ASIO ou exclusivo, 48 kHz, teste de 10 minutos sem falhas e variação de latência menor que 48 amostras.
  - **PASSOU COM RESSALVA:** sem falhas, mas pelo caminho compartilhado, sem medir a latência ou com variação de 48 amostras ou mais.
  - **NÃO PASSOU:** qualquer falha no teste de 10 minutos, ou a placa não abriu.

Sem nome de usuário nem caminho de pasta pessoal: o arquivo será mandado por mensagem.

**Teste:** relatório gerado com dados falsos confere com um arquivo de exemplo.

---

## 1.9 Pacote para Windows

**Arquivos:** `.github/workflows/motor.yml`, `empacotar/sonda/LEIA-ME.txt`, `licencas/AVISOS.txt`

- Trabalho em `windows-latest`: compila `sonda` e `testes` em Release x64, roda os testes e publica `HomeDaw-sonda.zip` como artefato.
- `CMAKE_MSVC_RUNTIME_LIBRARY` com a biblioteca estática (`MultiThreaded$<$<CONFIG:Debug>:Debug>`). Sem isso, o programa pede um instalador da Microsoft no computador de quem testa.
- O zip leva `HomeDaw-sonda.exe`, `LICENSE`, os avisos de terceiros e o `LEIA-ME.txt` com o roteiro abaixo.
- `licencas/AVISOS.txt`: nome, licença e endereço do JUCE (AGPLv3), do SDK do VST3 (MIT), do SDK do ASIO (GPLv3) e dos componentes de `JUCE.spdx.json` que entram nos módulos usados. A etapa 7 completa.
- Para mandar a um amigo, o dono pede uma versão no GitHub: tag `sonda-0.1`, com o zip do programa e outro do código-fonte, com o JUCE dentro.

---

## Aceite do dono

No computador dele, com a Fast Track. Entregue este roteiro:

1. Baixe o zip, extraia e abra o programa. Se o Windows avisar, clique em "Mais informações" e "Executar assim mesmo". Se o Smart App Control bloquear, pare e avise.
2. Ligue a placa direto no PC, sem hub. Abra a placa na sonda. **Passa:** aparece "exclusivo", 48.000.
3. Kit simples, Tocar groove, Teste de 10 minutos. **Passa:** zero falhas.
4. Procurar plugins, escolher o Kontakt, abrir a janela, carregar o Modern Drummer. Tocar o groove por 10 minutos. **Passa:** zero falhas.
5. Abrir e fechar a janela do Kontakt 10 vezes. **Passa:** nada trava.
6. No Kontakt, mandar bumbo e caixa para saídas diferentes. **Passa:** os medidores mostram os dois separados.
7. Fechar e abrir a sonda. **Passa:** o kit volta sozinho.
8. Ligar a saída na entrada com um cabo e medir a latência. **Passa:** variação menor que 48 amostras (1 ms).
9. Gravar guitarra por cima do groove e usar Ouvir junto. **Passa:** soa junto.
10. Salvar o relatório e mandar. **Passa:** a última linha diz PASSOU, sem ressalva.
11. Por último, começar uma gravação e tirar o cabo USB da placa. **Passa:** em até 5 s a sonda avisa que a placa sumiu, e o arquivo gravado toca até ali. Ligando de volta, ela avisa que a placa voltou. Fazer com o caminho "exclusivo" e com o "compartilhado".

Donos da Q-26 e da SSL 2 fazem os passos 1, 2, 3, 8, 10 e 11. Na SSL 2, deixe antes a placa em 44.100 no Windows, para ver que ela abre em "asio" e continua aberta, e tire o cabo também com "asio". Na SSL 2, o esperado é "asio". Isso não trava a etapa 2.

**Se falhar com o kit simples também,** o problema é a placa: tente blocos de 512 e o caminho compartilhado, e anote. **Se falhar só com o Kontakt,** compare com o `AudioPluginHost`, programa de exemplo do JUCE: se ele também falhar, o problema não é nosso código.
