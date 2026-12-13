"""
analise.py - Análise teórica e gráficos do trabalho de Rate Monotonic

1) Teoria: teste de utilização (Liu & Layland) e análise de tempo de
   resposta (RTA) para cada experimento.
2) Escala teórica: simula o escalonamento por prioridade fixa no primeiro
   hiperperíodo (200 ms) e desenha o diagrama de Gantt.
3) Prática: lê os CSV gerados por rt_tasks e compara com a teoria.

Uso: python3 analise.py   (depois de rodar os experimentos)
"""

import csv
import math
import os
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

PASTA_DADOS = "resultados"
PASTA_FIG = "figuras"

# Conjuntos de tarefas: (nome, P, C, prioridade) - iguais aos do rt_tasks.c
EXPERIMENTOS = {
    "rm": [("T1_sensor", 20, 5, 30), ("T2_controle", 40, 10, 20), ("T3_registro", 100, 30, 10)],
    "invertido": [("T1_sensor", 20, 5, 10), ("T2_controle", 40, 10, 20), ("T3_registro", 100, 30, 30)],
    "sobrecarga": [("T1_sensor", 20, 5, 30), ("T2_controle", 40, 20, 20), ("T3_registro", 100, 30, 10)],
}
CORES = {"T1_sensor": "#2a78c8", "T2_controle": "#e08a1e", "T3_registro": "#3a9a5b"}


# ---------------------------------------------------------------- teoria

def teste_utilizacao(tarefas):
    """Liu & Layland: U <= n(2^(1/n) - 1) garante escalonabilidade com RM."""
    n = len(tarefas)
    U = sum(C / P for _, P, C, _ in tarefas)
    limite = n * (2 ** (1 / n) - 1)
    return U, limite


def tempo_resposta(tarefas):
    """RTA: R = C_i + soma_{j mais prioritária} ceil(R / P_j) * C_j (iterativo)."""
    resultado = {}
    for nome, P, C, prio in tarefas:
        mais_prio = [(Pj, Cj) for _, Pj, Cj, pj in tarefas if pj > prio]
        R = C + sum(Cj for _, Cj in mais_prio)
        while True:
            novo = C + sum(math.ceil(R / Pj) * Cj for Pj, Cj in mais_prio)
            if novo == R or novo > 10 * P:  # convergiu ou divergiu (passa muito do deadline)
                R = novo
                break
            R = novo
        resultado[nome] = R
    return resultado


def escala_teorica(tarefas, horizonte):
    """Simula prioridade fixa preemptiva em passos de 1 ms. Retorna (tarefa, ini, fim)."""
    restante = {nome: 0 for nome, *_ in tarefas}
    blocos = []
    for t in range(horizonte):
        for nome, P, C, _ in tarefas:
            if t % P == 0:
                restante[nome] += C
        prontas = [(prio, nome) for nome, _, _, prio in tarefas if restante[nome] > 0]
        if not prontas:
            continue
        _, escolhida = max(prontas)
        restante[escolhida] -= 1
        if blocos and blocos[-1][0] == escolhida and blocos[-1][2] == t:
            blocos[-1] = (escolhida, blocos[-1][1], t + 1)
        else:
            blocos.append((escolhida, t, t + 1))
    return blocos


def desenha_gantt(modo, tarefas, horizonte=200):
    blocos = escala_teorica(tarefas, horizonte)
    nomes = [n for n, *_ in tarefas]
    fig, ax = plt.subplots(figsize=(12, 3.2))
    for i, (nome, P, C, prio) in enumerate(tarefas):
        y = len(nomes) - 1 - i
        for tarefa, ini, fim in blocos:
            if tarefa == nome:
                ax.broken_barh([(ini, fim - ini)], (y - 0.35, 0.7), color=CORES[nome])
        for lib in range(0, horizonte + 1, P):  # setas de liberação/deadline
            ax.plot([lib, lib], [y - 0.45, y + 0.45], color="#555", lw=0.8)
    ax.set_yticks(range(len(nomes)))
    ax.set_yticklabels([f"{n} (P={P}, C={C}, prio={pr})" for n, P, C, pr in reversed(tarefas)])
    ax.set_xlim(0, horizonte)
    ax.set_xlabel("tempo (ms)  -  traços verticais = liberação de um job / deadline do anterior")
    ax.set_title(f"Escala teórica - modo '{modo}' (primeiro hiperperíodo, {horizonte} ms)")
    ax.grid(axis="x", alpha=0.3)
    fig.tight_layout()
    caminho = os.path.join(PASTA_FIG, f"gantt_{modo}.png")
    fig.savefig(caminho, dpi=130)
    plt.close(fig)
    return caminho


# ---------------------------------------------------------------- prática

def le_csv(modo):
    caminho = os.path.join(PASTA_DADOS, f"{modo}.csv")
    if not os.path.exists(caminho):
        return None
    dados = defaultdict(list)
    with open(caminho) as f:
        for linha in csv.DictReader(f):
            dados[linha["tarefa"]].append(linha)
    return dados


def grafico_respostas(modo, tarefas, dados, rta):
    fig, axs = plt.subplots(len(tarefas), 1, figsize=(11, 7), sharex=True)
    for ax, (nome, P, C, prio) in zip(axs, tarefas):
        jobs = dados[nome]
        x = [float(j["liberacao_ms"]) / 1000 for j in jobs]
        y = [float(j["resposta_ms"]) for j in jobs]
        perdas = [(xi, yi) for xi, yi, j in zip(x, y, jobs) if j["perdeu_deadline"] == "1"]
        ax.plot(x, y, ".", ms=3, color=CORES[nome], label="tempo de resposta medido")
        if perdas:
            ax.plot(*zip(*perdas), "x", color="red", ms=5, label=f"perdeu deadline ({len(perdas)})")
        ax.axhline(P, color="red", ls="--", lw=1, label=f"deadline = {P} ms")
        if rta[nome] <= 10 * P:
            ax.axhline(rta[nome], color="black", ls=":", lw=1, label=f"RTA teórico = {rta[nome]} ms")
        ax.set_ylabel("ms")
        ax.set_title(f"{nome}  (P={P}, C={C}, prioridade={prio})", fontsize=10)
        ax.legend(fontsize=8, loc="upper right")
        ax.grid(alpha=0.3)
        topo = max(max(y) if y else P, P) * 1.15
        ax.set_ylim(0, min(topo, 4 * P) if modo != "sobrecarga" or nome != "T3_registro" else topo)
    axs[-1].set_xlabel("instante de liberação do job (s)")
    fig.suptitle(f"Tempos de resposta medidos - modo '{modo}'")
    fig.tight_layout()
    caminho = os.path.join(PASTA_FIG, f"respostas_{modo}.png")
    fig.savefig(caminho, dpi=130)
    plt.close(fig)
    return caminho


def main():
    os.makedirs(PASTA_FIG, exist_ok=True)
    resumo = []
    for modo, tarefas in EXPERIMENTOS.items():
        U, limite = teste_utilizacao(tarefas)
        rta = tempo_resposta(tarefas)
        print("=" * 72)
        print(f"MODO: {modo}")
        print(f"  Utilização total U = {U:.3f}  |  limite Liu & Layland (n=3) = {limite:.3f}")
        if U <= limite:
            print("  -> Teste de utilização: ESCALONÁVEL (garantido)")
        elif U <= 1:
            print("  -> Teste de utilização: INCONCLUSIVO (U acima do limite) -> usar RTA")
        else:
            print("  -> U > 1: impossível cumprir todos os deadlines")
        print("  Análise de tempo de resposta (pior caso teórico):")
        for nome, P, C, prio in tarefas:
            R = rta[nome]
            ok = "OK" if R <= P else "PERDE DEADLINE"
            texto_R = f"{R} ms" if R <= 10 * P else "diverge"
            print(f"    {nome:12s} prio={prio:2d}  R = {texto_R:>8s}  deadline = {P:3d} ms  -> {ok}")

        print(f"  Gantt teórico: {desenha_gantt(modo, tarefas)}")

        dados = le_csv(modo)
        if dados is None:
            print(f"  (sem {PASTA_DADOS}/{modo}.csv - rode os experimentos primeiro)")
            continue
        print("  Resultado medido:")
        for nome, P, C, prio in tarefas:
            jobs = dados[nome]
            resp = [float(j["resposta_ms"]) for j in jobs]
            perdas = sum(j["perdeu_deadline"] == "1" for j in jobs)
            print(f"    {nome:12s} jobs={len(jobs):4d}  perdas={perdas:4d} ({100*perdas/len(jobs):5.1f}%)"
                  f"  resp.média={sum(resp)/len(resp):8.2f} ms  resp.máx={max(resp):8.2f} ms")
            resumo.append((modo, nome, prio, len(jobs), perdas, max(resp), rta[nome]))
        print(f"  Gráfico: {grafico_respostas(modo, tarefas, dados, rta)}")

    if resumo:
        caminho = os.path.join(PASTA_FIG, "resumo.csv")
        with open(caminho, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["modo", "tarefa", "prioridade", "jobs", "perdas", "resposta_max_ms", "rta_teorico_ms"])
            w.writerows(resumo)
        print("=" * 72)
        print(f"Resumo salvo em {caminho}")


if __name__ == "__main__":
    main()
