# Prova de viabilidade

Código descartável que testa a base do HomeDaw antes de construí-lo: JVM na interface, motor em C++ com JUCE e ligação por JNI.

## O que ela responde

| Pergunta | Resultado |
|---|---|
| A JVM carrega o JUCE por JNI? | Sim, com um laço de mensagens próprio, separado do AWT |
| Um VST3 com 16 saídas estéreo toca cada nota na amostra exata? | Sim, 16 de 16 notas, cada uma na sua saída |
| 32 pistas estéreo (24 bits, 48 kHz) cabem no prazo de cada bloco? | Média de 61 µs por bloco, 1,1% do prazo de 5.333 µs |
| As pausas de memória da JVM estragam o áudio? | Não: 763 coletas (2,6 s de pausa somada) e nenhum bloco com áudio errado |

"Áudio errado" quer dizer que a mixagem feita em tempo real ficou diferente da mesma mixagem feita sem pressa.

Medido em 31/12/2026, em compilação Release, em um servidor Linux compartilhado de 2 núcleos, com blocos de 256 amostras.

Alguns blocos terminaram depois do prazo: 6 de 3.750 com a JVM tranquila e 1 de 3.750 sob pressão. Aqui a thread de áudio tem prioridade normal e divide o processador com outros programas. No HomeDaw, quem chama o motor é o driver da placa, com prioridade alta. Isso ainda precisa ser medido no computador de verdade.

## O que ela não prova

- **Kontakt e Abbey Road Modern Drummer:** o plugin usado aqui é de mentira.
- **Fast Track e Teyun Q-26:** nenhuma placa de som foi aberta.
- **Windows:** só foi compilada e executada no Linux.

## Como rodar

Precisa de CMake 3.22 ou mais novo, um compilador C++20 e JDK 17 ou mais novo (testado com o 21). No Linux, também dos pacotes de desenvolvimento do X11, FreeType e Fontconfig.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target rodar
```

Na primeira vez, o CMake baixa e compila o JUCE, o que leva alguns minutos. As pistas de teste ocupam cerca de 180 MB em `build/pistas`.

## Onde está cada coisa

- `plugin/KitFalso.cpp`: instrumento VST3 com 16 saídas, no papel do plugin de bateria.
- `motor/Motor.cpp`: hospeda o plugin, lê e mixa as 32 pistas.
- `java/Prova.java`: carrega o motor pela JVM e força as pausas de memória.
