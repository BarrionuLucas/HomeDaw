# SPDX-License-Identifier: AGPL-3.0-only
"""Viabilidade: cravar no bumbo um baixo gravado fora do tempo.

O bumbo vem da grade de bateria, entao a posicao dele e exata. So as notas do
baixo precisam ser achadas no audio. O baixo daqui e sintetico, para que a
posicao verdadeira de cada nota seja conhecida e o erro possa ser medido.

Uso:
    python prova_baixo.py                  mede o erro antes e depois
    python prova_baixo.py --demo saida.wav grava uma demonstracao para ouvir
"""
import sys

import numpy as np
from scipy.io import wavfile
from scipy.ndimage import maximum_filter1d, uniform_filter1d
from scipy.signal import butter, sosfiltfilt, stft

TAXA = 48000
ALTURAS = [41.20, 43.65, 49.00, 55.00, 61.74, 65.41, 73.42, 82.41]  # Mi1 a Mi2, em Hz
PASSOS_DO_BUMBO = [0, 6, 8, 14]  # semicolcheias de um compasso de 16
PASSOS_SEM_BUMBO = [3, 10, 12]


# ---------------------------------------------------------------- baixo sintetico
def tocar_baixo(acaso, estilo, bpm=96, compassos=24, desvio_ms=14, atraso_ms=8):
    """Toca um baixo com erro humano. Devolve o audio, as notas e os bumbos."""
    passo = 60 / bpm / 4
    notas, bumbos = [], []

    for compasso in range(compassos):
        for p in sorted(PASSOS_DO_BUMBO + PASSOS_SEM_BUMBO):
            no_tempo = 0.5 + (compasso * 16 + p) * passo
            com_bumbo = p in PASSOS_DO_BUMBO
            if com_bumbo:
                bumbos.append(no_tempo)
            erro = np.clip(acaso.normal(atraso_ms, desvio_ms), -45, 45) / 1000
            notas.append({
                "tempo": no_tempo + erro,
                "altura": acaso.choice(ALTURAS),
                "com_bumbo": com_bumbo,
                # ligada (hammer-on) nao tem ataque; fantasma e tocada bem fraca
                "ligada": estilo != "palheta" and not com_bumbo and acaso.random() < 0.15,
                "fantasma": estilo == "dedo+fantasmas" and not com_bumbo and acaso.random() < 0.4,
            })

    audio = np.zeros(int((notas[-1]["tempo"] + 1.5) * TAXA))

    for i, nota in enumerate(notas):
        fim = notas[i + 1]["tempo"] if i + 1 < len(notas) else nota["tempo"] + 1.0
        duracao = (fim - nota["tempo"]) * acaso.uniform(0.8 if estilo == "palheta" else 0.92, 1.0)
        som = sintetizar(acaso, nota, duracao, estilo)
        inicio = int(nota["tempo"] * TAXA)
        audio[inicio:inicio + len(som)] += som[:len(audio) - inicio]

    audio *= 0.35 / np.max(np.abs(audio))
    t = np.arange(len(audio)) / TAXA
    chiado = acaso.normal(0, 10 ** (-66 / 20), len(audio))
    zumbido = 10 ** (-58 / 20) * np.sin(2 * np.pi * 60 * t)
    return audio + chiado + zumbido, notas, np.array(bumbos)


def sintetizar(acaso, nota, duracao, estilo):
    t = np.arange(int(duracao * TAXA)) / TAXA
    corda = sum(
        np.sin(2 * np.pi * nota["altura"] * h * t + acaso.uniform(0, 2 * np.pi))
        * np.exp(-t * (1.2 + 0.7 * h)) / h ** 1.2
        for h in range(1, 13))

    subida = 0.0015 if estilo == "palheta" else acaso.uniform(0.006, 0.014)
    if nota["ligada"]:
        subida = 0.004
    envelope = np.minimum(1, t / subida) * np.minimum(1, (duracao - t) / 0.012)

    ataque = np.zeros(len(t))
    if not nota["ligada"]:
        forca = 0.5 if estilo == "palheta" else 0.12
        ataque = forca * acaso.normal(0, 1, len(t)) * np.exp(-t / 0.004) * np.minimum(1, t / 0.0005)

    volume = acaso.uniform(0.75, 1.0)
    volume *= 0.2 if nota["fantasma"] else 1.0
    volume *= 0.7 if nota["ligada"] else 1.0
    return volume * (corda * envelope + ataque)


# ---------------------------------------------------------------- achar as notas
def achar_notas(audio):
    """Acha as notas em dois passos: grosso pelo espectro, fino pela subida do ataque.

    Uma nota grave completa um ciclo a cada 24 ms. Uma janela menor que isso
    confunde o balanco da propria onda com notas novas, por isso o passo grosso
    usa 43 ms. Ele acha a nota, mas com pouca precisao; o passo fino corrige.
    """
    salto = 240
    _, _, espectro = stft(audio, TAXA, nperseg=2048, noverlap=2048 - salto, boundary=None, padded=False)
    energia = np.log10(1 + 3000 * np.abs(espectro[2:340]))
    anterior = maximum_filter1d(energia, 3, axis=0)

    novidade = np.zeros(energia.shape[1])
    novidade[6:] = np.maximum(0, energia[:, 6:] - anterior[:, :-6]).sum(0)
    novidade /= np.percentile(novidade, 98)
    limite = uniform_filter1d(novidade, 120) + 0.10
    candidatas = np.flatnonzero((novidade == maximum_filter1d(novidade, 15)) & (novidade > limite))

    agudos = sosfiltfilt(butter(2, 300, "high", fs=TAXA, output="sos"), audio)
    envelope = uniform_filter1d(np.abs(agudos), 48)

    achadas = []
    for c in candidatas:
        centro = c * salto + 1024
        inicio, fim = max(1500, centro - 2600), min(len(audio) - 1, centro + 1400)
        # O ataque comeca quando o som passa do maior valor do ciclo anterior.
        ciclo_anterior = np.array([envelope[j - 1440:j - 60].max() for j in range(inicio, fim, 24)])
        trecho = envelope[inicio:fim:24]
        subindo = trecho > 1.35 * ciclo_anterior + 1e-4

        if subindo.any():
            j = int(np.argmax(trecho / (ciclo_anterior + 1e-4)))
            while j > 0 and subindo[j - 1]:
                j -= 1
            achadas.append((inicio + 24 * j) / TAXA)
        else:
            achadas.append(centro / TAXA)  # nota ligada, sem ataque

    achadas = np.sort(achadas)
    achadas = achadas[achadas > 0.05]
    return achadas[np.r_[True, np.diff(achadas) > 0.06]]


# ---------------------------------------------------------------- cravar no bumbo
def cravar(audio, notas, bumbos, forca=1.0, janela=0.070):
    """Move cada nota para o bumbo mais proximo, cortando e emendando o audio.

    forca  0 nao mexe, 1 crava exatamente.
    janela distancia maxima, em segundos, para uma nota pertencer a um bumbo.
    """
    destino = calcular_destinos(notas, bumbos, forca, janela)
    antes_do_ataque = int(0.004 * TAXA)
    emenda = int(0.005 * TAXA)

    origem = (notas * TAXA).astype(int) - antes_do_ataque
    chegada = (destino * TAXA).astype(int) - antes_do_ataque
    saida = np.zeros(len(audio) + TAXA)
    saida[:origem[0] + emenda] = audio[:origem[0] + emenda]
    sobe = np.linspace(0, 1, emenda)

    for i in range(len(notas)):
        ultima = i + 1 == len(notas)
        fim_origem = len(audio) if ultima else origem[i + 1]
        fim_chegada = chegada[i] + fim_origem - origem[i] if ultima else chegada[i + 1]

        pedaco = audio[origem[i]:fim_origem]
        tamanho = max(fim_chegada - chegada[i] + emenda, 2 * emenda)
        pedaco = pedaco[:tamanho] if len(pedaco) >= tamanho else esticar_fim(pedaco, tamanho)

        a = chegada[i]
        saida[a:a + emenda] = saida[a:a + emenda] * (1 - sobe) + pedaco[:emenda] * sobe
        saida[a + emenda:a + len(pedaco)] = pedaco[emenda:]

    return saida[:len(audio)], destino


def calcular_destinos(notas, bumbos, forca, janela):
    destino = notas.copy()
    casadas = set()

    for bumbo in bumbos:
        i = int(np.argmin(np.abs(notas - bumbo)))
        if abs(notas[i] - bumbo) <= janela:
            destino[i] = notas[i] + forca * (bumbo - notas[i])
            casadas.add(i)

    # As notas entre dois bumbos acompanham em proporcao, para nao quebrar a frase.
    fixas = sorted(casadas)
    if fixas:
        deslocamento = (destino - notas)[fixas]
        for i in range(len(notas)):
            if i not in casadas:
                destino[i] = notas[i] + np.interp(notas[i], notas[fixas], deslocamento)

    return np.maximum.accumulate(destino)


def esticar_fim(nota, tamanho):
    """Alonga o fim da nota repetindo ciclos inteiros da onda, sem mudar a altura."""
    fim = nota[-min(len(nota), 4800):]
    m = len(fim)
    menor, maior = TAXA // 200, min(TAXA // 38, m - 1)

    if maior <= menor:
        return np.r_[nota, np.zeros(tamanho - len(nota))]

    semelhanca = np.fft.irfft(np.abs(np.fft.rfft(fim, 2 * m)) ** 2)[:m]
    ciclo = menor + int(np.argmax(semelhanca[menor:maior]))
    emenda = min(ciclo, 240)
    sobe = np.linspace(0, 1, emenda)

    while len(nota) < tamanho:
        copia = nota[-ciclo - emenda:]
        nota = np.r_[nota[:-emenda], nota[-emenda:] * (1 - sobe) + copia[:emenda] * sobe, copia[emenda:]]

    return nota[:tamanho]


# ---------------------------------------------------------------- medir
def medir(estilo, semente):
    audio, tocadas, bumbos = tocar_baixo(np.random.default_rng(semente), estilo)
    achadas = achar_notas(audio)
    cravado, destino = cravar(audio, achadas, bumbos)

    certas = set()
    antes, depois = [], []
    for nota in tocadas:
        i = int(np.argmin(np.abs(achadas - nota["tempo"])))
        achou = abs(achadas[i] - nota["tempo"]) < 0.030
        if achou:
            certas.add(i)
        if nota["com_bumbo"]:
            bumbo = bumbos[np.argmin(np.abs(bumbos - nota["tempo"]))]
            movida = destino[i] - achadas[i] if achou else 0.0
            antes.append(abs(nota["tempo"] - bumbo) * 1000)
            depois.append(abs(nota["tempo"] + movida - bumbo) * 1000)

    # Estalo: um salto entre amostras vizinhas maior que qualquer um do original.
    estalou = np.abs(np.diff(cravado)).max() > 1.5 * np.abs(np.diff(audio)).max()
    antes, depois = np.array(antes), np.array(depois)
    return [100 * len(certas) / len(tocadas), len(achadas) - len(certas),
            antes.mean(), antes.max(), depois.mean(), depois.max(),
            100 * (antes > 10).mean(), 100 * (depois > 10).mean(), float(estalou)]


def tabela(execucoes=8):
    print(f"{'estilo':16}{'achadas':>9}{'falsas':>8}{'antes':>19}{'depois':>19}{'acima de 10 ms':>20}{'estalos':>9}")
    for estilo in ["palheta", "dedo", "dedo+fantasmas"]:
        linhas = np.array([medir(estilo, s) for s in range(execucoes)])
        m, pior = linhas.mean(0), linhas.max(0)
        print(f"{estilo:16}{m[0]:8.1f}%{m[1]:8.1f}{m[2]:8.1f} (ate {pior[3]:3.0f}){m[4]:8.1f} (ate {pior[5]:3.0f})"
              f"{m[6]:11.0f}% -> {m[7]:3.0f}%{linhas[:, 8].sum():7.0f}")
    print(f"antes e depois: distancia media ate o bumbo, em ms (e a pior); {execucoes} execucoes de 24 compassos")


# ---------------------------------------------------------------- demonstracao
def demonstracao(caminho):
    """Oito compassos como foram tocados, uma pausa e os mesmos oito cravados."""
    baixo, _, bumbos = tocar_baixo(np.random.default_rng(3), "palheta", compassos=8, desvio_ms=22, atraso_ms=12)
    cravado, _ = cravar(baixo, achar_notas(baixo), bumbos)
    bateria = np.zeros(len(baixo))
    acaso = np.random.default_rng(1)

    t = np.arange(int(0.25 * TAXA)) / TAXA
    bumbo = np.sin(2 * np.pi * (48 * t + 6 * (1 - np.exp(-t * 28)))) * np.exp(-t * 14)
    bumbo += 0.4 * acaso.normal(0, 1, len(t)) * np.exp(-t * 700)
    for b in bumbos:
        bateria[int(b * TAXA):][:len(t)] += 0.5 * bumbo

    t = np.arange(int(0.05 * TAXA)) / TAXA
    colcheia = 60 / 96 / 2
    for i in range(8 * 8):
        prato = np.diff(acaso.normal(0, 1, len(t) + 1)) * np.exp(-t * 90)
        bateria[int((0.5 + i * colcheia) * TAXA):][:len(t)] += 0.05 * prato

    pausa = np.zeros(int(0.8 * TAXA))
    som = np.r_[bateria + baixo, pausa, bateria + cravado]
    wavfile.write(caminho, TAXA, np.int16(som / np.max(np.abs(som)) * 0.89 * 32767))
    print(f"gravei {caminho}: {len(som) / TAXA:.0f} s, a troca acontece em {len(baixo) / TAXA + 0.4:.0f} s")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--demo":
        demonstracao(sys.argv[2])
    else:
        tabela()
