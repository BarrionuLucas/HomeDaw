# Cravar o baixo no bumbo

Protótipo que testa se dá para alinhar com o bumbo um baixo gravado fora do tempo. Não é a ferramenta final: ela será reescrita dentro do HomeDaw, na etapa 6 do [plano](../../PLANO.md).

## Resultado

O bumbo vem da grade de bateria, então a posição dele é exata. Só o baixo precisa ser achado no áudio.

| Jeito de tocar | Notas achadas | Distância média até o bumbo | Pior nota | Notas a mais de 10 ms |
|---|---|---|---|---|
| Palheta | 100% | de 12,7 para 1,3 ms | de 45 para 3 ms | de 51% para 0% |
| Dedo | 99,8% | de 12,7 para 2,8 ms | de 45 para 28 ms | de 51% para 11% |
| Dedo, com notas fantasmas | 96,6% | de 12,9 para 2,1 ms | de 45 para 21 ms | de 54% para 8% |

Nenhuma nota falsa e nenhum estalo nas emendas, em 8 execuções de 24 compassos para cada jeito de tocar.

## O que isso não prova

O baixo é sintético, para que a posição verdadeira de cada nota seja conhecida. Um baixo de verdade tem trastejo, arrasto e notas emendadas, e vai errar mais. Falta testar com gravações reais.

## Como rodar

Precisa de Python 3 com NumPy e SciPy.

```
python prova_baixo.py
python prova_baixo.py --demo saida.wav
```

O segundo comando grava uma demonstração: oito compassos como foram tocados e, depois de uma pausa, os mesmos oito cravados.
