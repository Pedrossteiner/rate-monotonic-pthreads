# Rate Monotonic com pthreads no Linux

Implementação em C de um sistema de tempo real com três tarefas periódicas escalonadas pela política **Rate Monotonic** (prioridade fixa, `SCHED_FIFO`). O projeto compara a análise teórica de escalonabilidade com tempos de resposta medidos num notebook real.

**Resultado principal:** a análise de tempo de resposta (RTA) previu o pior caso de cada tarefa com erro de no máximo **0,6 ms** e acertou, nos três experimentos, quais tarefas cumprem e quais perdem o deadline.

![Teoria × prática](docs/teoria_vs_pratica.png)

> Trabalho prático da disciplina **DAS410111 – Concorrência e Tempo Real** (UFSC, 2026/2), prof. Carlos Montez.
> Autor: **Pedro Santana Steiner**.

---

## O sistema simulado

Um pequeno sistema de aquisição e controle. As três tarefas rodam em threads presas a **um único núcleo**, disputando o processador:

| Tarefa | Simula | Período P | Execução C | U = C/P | Prioridade (RM) |
|---|---|---|---|---|---|
| T1 · Sensor | leitura de sensor | 20 ms | 5 ms | 0,25 | 30 (alta) |
| T2 · Controle | cálculo da ação de controle | 40 ms | 10 ms | 0,25 | 20 |
| T3 · Registro | gravação dos dados | 100 ms | 30 ms | 0,30 | 10 (baixa) |

**Utilização total: 0,80.** Esse valor fica acima do limite de Liu & Layland para 3 tarefas (≈ 0,780), então o teste de utilização é **inconclusivo**. A análise de tempo de resposta (RTA) prova que o conjunto **é escalonável**:

```
R_i = C_i + Σ_{j ∈ hp(i)} ⌈R_i / P_j⌉ · C_j

T3:  45 → 65 → 70 → 70  ✓  (R3 = 70 ms < D3 = 100 ms)
```

### Escala teórica no hiperperíodo (200 ms)

![Gantt Rate Monotonic](figuras/gantt_rm.png)

---

## Experimentos

Execução de 10 s por experimento num Dell Vostro 3520 (i7-1255U) com Ubuntu 26.04:

![Saída do terminal](docs/terminal.png)

| Experimento | O que muda | Resultado |
|---|---|---|
| **1 · RM** | prioridades Rate Monotonic | **0 perdas**. Registro: 70,29 ms medido × 70 ms teórico |
| **2 · Invertido** | registro com a maior prioridade | sensor perde **50%** dos deadlines (55,29 ms medido × 55 ms teórico) |
| **3 · Sobrecarga** | controle com C = 20 ms (U = 1,05) | só o registro perde (**100%**); sensor e controle: 0 perdas |

### Tempos de resposta medidos

Cada ponto é um job. A linha vermelha tracejada é o deadline e a preta pontilhada é o valor da RTA.

**Rate Monotonic:** nenhuma perda.
![Respostas RM](figuras/respostas_rm.png)

**Prioridades invertidas:** mesma carga, o sensor perde metade dos prazos.
![Respostas invertido](figuras/respostas_invertido.png)

**Sobrecarga:** o RM sacrifica a tarefa menos prioritária.
![Respostas sobrecarga](figuras/respostas_sobrecarga.png)

---

## Como rodar

Requisitos: Linux, `gcc`, `make`, Python 3 com `matplotlib`, e `sudo` (para prioridade de tempo real).

```bash
sudo apt install -y build-essential python3-matplotlib
make                       # compila
sudo ./rt_tasks rm 10 saida.csv   # um modo: rm | invertido | sobrecarga
make experimentos          # roda os três modos (10 s cada) -> resultados/
make analise               # cálculos teóricos + gráficos -> figuras/
```

## Como funciona

| Técnica | Por quê |
|---|---|
| `SCHED_FIFO` + `pthread_attr_setschedparam` | prioridade fixa e preemptiva, o modelo da teoria |
| `sched_setaffinity` (núcleo 0) | sem isso as threads rodariam em paralelo e não disputariam a CPU |
| `clock_nanosleep(..., TIMER_ABSTIME)` | liberações em instantes absolutos k·P, sem deriva acumulada |
| `CLOCK_THREAD_CPUTIME_ID` | o "trabalho" consome exatamente C ms de CPU da própria thread, mesmo com preempção |
| `mlockall` | evita atrasos por falta de página |
| liberação simultânea em t0 | reproduz o instante crítico, o pior caso analisado pela RTA |

## Estrutura

```
rt_tasks.c      programa principal (C + pthreads)
analise.py      Liu & Layland, RTA, Gantt teórico e gráficos
Makefile        make | make experimentos | make analise
resultados/     CSV com cada job (liberação, início, fim, resposta, perda)
figuras/        gráficos gerados
docs/           imagens do README
```

## Observações

- A diferença de ~0,3 ms entre medido e teórico é overhead que o modelo ignora (troca de contexto, interrupções). O Linux padrão não é um SO de tempo real rígido; um kernel `PREEMPT_RT` reduziria essas latências.
- O código foi desenvolvido com apoio de um assistente de IA (Claude) e revisado e testado pelo autor.

## Licença

[MIT](LICENSE)
