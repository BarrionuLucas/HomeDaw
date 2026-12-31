# HomeDaw

DAW pessoal para Windows 10 e 11, sem fins comerciais, em AGPLv3. Interface em Kotlin e Compose, motor em C++ com JUCE. Converse, comente e escreva commits em português do Brasil.

## Onde está cada coisa

| Arquivo | Para quê |
|---|---|
| [TAREFAS.md](TAREFAS.md) | A lista de tarefas, em ordem, com o que já foi feito. Comece por aqui. |
| [docs/etapas/](docs/etapas) | A especificação de cada tarefa |
| [docs/contrato.md](docs/contrato.md) | As mensagens entre interface e motor |
| [docs/modelo.md](docs/modelo.md) | O projeto: `projeto.json` e as `data class` |
| [docs/notas-tecnicas.md](docs/notas-tecnicas.md) | Armadilhas de placa, plugin e tempo real. Leia antes de mexer no motor. |
| [docs/guia-de-producao.md](docs/guia-de-producao.md) | O que o app mede e aconselha em cada fase da música |
| [PLANO.md](PLANO.md) | A arquitetura e o porquê das decisões |

## Arquitetura em cinco linhas

- A interface (`app/`) é dona do projeto, em `data class` imutável. Editar cria uma versão nova; desfazer volta à anterior.
- O motor (`motor/`) é outro processo e é dono do som: placa, plugins, gravação e mixagem.
- Os dois trocam linhas de JSON por stdin e stdout. O áudio nunca passa por ali.
- A interface envia o projeto inteiro, e o motor toca a última versão que recebeu.
- `contrato/` guarda um exemplo de cada mensagem, usado nos testes dos dois lados.

## Regras que não se quebram

1. Na thread de áudio não há alocação, trava, disco, log nem espera. Única exceção aceita: `ThreadedWriter::write`, do JUCE.
2. Plugins são criados, abertos e destruídos só na thread principal do motor.
3. O WAV gravado nunca é alterado. Edição muda o clipe, não o arquivo.
4. Nenhum código especial por marca de placa. O motor pergunta à placa o que ela oferece.
5. O app funciona sem Kontakt, e um projeto abre mesmo com plugin faltando.
6. Mudou uma mensagem: mude `docs/contrato.md`, o exemplo em `contrato/` e os dois lados no mesmo commit.
7. Fora do repositório: samples, bibliotecas, drivers, instaladores e gravações.
8. Todo arquivo de código começa com `SPDX-License-Identifier: AGPL-3.0-only`.
9. A `main` fica estável. Cada etapa vive em um branch (`etapa-1`, `etapa-2`) e só entra depois que o dono do projeto aprova o teste de aceite dela.

## Como trabalhar

O dono do projeto pediu esta divisão: **o Sonnet conduz, e o Opus revisa ou assume o que for arriscado.**

1. Abra `TAREFAS.md` e pegue a primeira tarefa sem marca. Uma por vez, na ordem. O branch da etapa sai da `main`, e a etapa só começa com a anterior já junta nela. Se este plano ainda não estiver na `main`, peça ao dono para juntar antes da 1.1. Enviar (push) os branches `etapa-*` está liberado.
2. Leia a especificação inteira dela e os arquivos citados antes de escrever código.
3. Escreva os testes pedidos junto com o código. Não troque um teste para fazê-lo passar.
4. Rode todos os testes, não só os novos.
5. Tarefa com **[R]**: antes do commit, chame o agente `revisor` com o diff e corrija o que ele apontar.
6. Marque a tarefa em `TAREFAS.md` e faça um commit só com ela.
7. No fim da etapa, pare e entregue ao dono o roteiro de teste de aceite. Juntar na `main`, criar tag ou publicar versão, só quando ele pedir.

**Chame o agente `motor` (Opus)** quando o mesmo teste falhar duas vezes depois de correções diferentes, quando a tarefa só couber quebrando uma regra acima ou quando a especificação contrariar o que o JUCE faz de verdade. Mande a tarefa, o que já tentou e o erro.

**Pergunte ao dono** só quando a decisão for de gosto ou mudar o que ele vai usar. Detalhe de implementação, decida e anote no commit.

Se os agentes de `.claude/agents/` não aparecerem na sessão, crie um agente geral com o modelo indicado no arquivo e mande que ele o leia.

## Compilar e testar

O motor compila e é testado em Linux, com placa e plugins de mentira. O programa para Windows sai do GitHub Actions.

Pacotes para o JUCE no Ubuntu, depois de `apt-get update`:

```
libfreetype-dev libfontconfig1-dev libx11-dev libasound2-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libgl-dev libxi-dev libxtst-dev xvfb
```

A interface precisa do Maven Central (`repo.maven.apache.org`). No ambiente do Claude ele fica bloqueado até o dono liberar o domínio nas configurações de rede. Sem ele, compile a interface pelo GitHub Actions.

Nada foi testado em Windows, com Kontakt ou com placa de verdade até o aceite da etapa 1. Não diga que funciona antes disso.
