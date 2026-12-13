# Trabalho Prático: Rate Monotonic com pthreads no Linux

**Disciplina:** DAS410111 - Concorrência e Tempo Real (UFSC) - prof. Carlos Montez
**Aluno:** Pedro Santana Steiner
**Entrega:** Moodle, até segunda 14/12/2026, 08:00 (arquivos, até 5 anexos de 50 MB)

## O que o trabalho faz

Um sistema simulado de aquisição e controle com três tarefas periódicas. Cada tarefa
roda em uma thread POSIX com prioridade fixa (`SCHED_FIFO`). Todas ficam presas no
mesmo núcleo do processador, para que disputem a CPU.

| Tarefa | Simula | Período (P) | Execução (C) | U = C/P |
|---|---|---|---|---|
| T1_sensor | leitura de sensor | 20 ms | 5 ms | 0,25 |
| T2_controle | cálculo da ação de controle | 40 ms | 10 ms | 0,25 |
| T3_registro | gravação dos dados (logger) | 100 ms | 30 ms | 0,30 |

Utilização total: **U = 0,80**. Isso fica acima do limite de Liu & Layland para 3 tarefas
(0,780), então o teste de utilização é **inconclusivo**. A análise de tempo de resposta
(RTA) prova que o conjunto **é escalonável** com RM: R1 = 5, R2 = 15 e R3 = 70 ms,
todos dentro dos deadlines.

### Experimentos

| Modo | Prioridades | O que mostra |
|---|---|---|
| `rm` | T1 > T2 > T3 (Rate Monotonic) | Nenhuma perda de deadline, como a RTA previu |
| `invertido` | T3 > T2 > T1 | A política importa: o sensor perde ~50% dos deadlines (RTA prevê R1 = 55 ms > 20 ms) |
| `sobrecarga` | RM, com C2 = 20 ms (U = 1,05) | Com sobrecarga, o RM sacrifica a tarefa **menos** prioritária (T3 perde 100%) |

## Passo a passo no Ubuntu

1. Instale as ferramentas (uma vez só):
   ```bash
   sudo apt update
   sudo apt install -y build-essential python3-matplotlib
   ```
2. Descompacte o trabalho e entre na pasta:
   ```bash
   cd ~/Downloads
   unzip trabalho_rm.zip
   cd trabalho_rm
   ```
3. Compile:
   ```bash
   make
   ```
4. Rode os três experimentos (10 s cada; pede a senha do sudo):
   ```bash
   make experimentos
   ```
   Para outra duração: `make experimentos DUR=20`.
   Para um modo só: `sudo ./rt_tasks rm 10 resultados/rm.csv`.
5. Gere a análise teórica e os gráficos:
   ```bash
   make analise
   ```
   As figuras ficam em `figuras/`:
   - `gantt_*.png`: escala teórica no primeiro hiperperíodo (200 ms)
   - `respostas_*.png`: tempos de resposta medidos × deadline × RTA teórico

**Dica:** feche o navegador e outros programas pesados antes de rodar, para ter menos ruído
nas medições.

## Como o código funciona (`rt_tasks.c`)

- **`sched_setaffinity`** prende o processo no núcleo 0. Com vários núcleos as threads
  rodariam em paralelo e o escalonamento não apareceria.
- **`mlockall`** trava a memória na RAM, evitando atrasos por falta de página.
- **`pthread_attr_setschedpolicy(SCHED_FIFO)`** e **`setschedparam`** dão a cada thread
  uma prioridade fixa de tempo real. Maior número = mais prioritária.
- **`clock_nanosleep(..., TIMER_ABSTIME, ...)`** faz a tarefa dormir até o instante
  **absoluto** da próxima liberação. Tempo absoluto evita que os atrasos se acumulem
  (deriva).
- **`trabalho_cpu()`** gasta exatamente C ms de CPU **da própria thread**
  (`CLOCK_THREAD_CPUTIME_ID`). Se a thread for interrompida, esse relógio para, igual ao
  modelo teórico.
- Todas as tarefas são liberadas juntas no instante t0 (**instante crítico**), que é o
  pior caso analisado pela RTA.
- Para cada job, o programa grava a liberação, o início, o fim, o tempo de resposta e se
  perdeu o deadline. Tudo vai para um CSV.

## Observações para o vídeo

- **Pequenas diferenças entre o medido e o teórico** (ex.: 72 ms em vez de 70 ms) vêm de
  overheads reais: troca de contexto, interrupções do sistema e o próprio Linux não ser um
  SO de tempo real "duro".
- **Perdas de T1 e T2 no modo `sobrecarga`:** o Linux limita as tarefas de tempo real a 95%
  da CPU (`/proc/sys/kernel/sched_rt_runtime_us = 950000`), para o sistema não travar.
  Com U > 0,95 esse limite entra em ação e pausa **todas** as threads de tempo real por
  ~50 ms a cada segundo. Isso é um ótimo ponto para discutir no vídeo. Para ver o RM
  "puro" (só T3 perdendo), dá para desligar o limite **temporariamente** (volta ao normal
  ao reiniciar):
  ```bash
  echo -1 | sudo tee /proc/sys/kernel/sched_rt_runtime_us
  sudo ./rt_tasks sobrecarga 10 resultados/sobrecarga_sem_limite.csv
  echo 950000 | sudo tee /proc/sys/kernel/sched_rt_runtime_us
  ```
  É seguro aqui porque as threads ficam presas só no núcleo 0. Os outros núcleos
  continuam livres para o sistema.
- **T2 no modo `invertido`:** a RTA dá exatamente R2 = 40 ms = deadline, ou seja, no
  limite. Qualquer overhead real faz o job passar alguns microssegundos do prazo, e por
  isso aparecem perdas na medição.
