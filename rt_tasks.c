/*
 * rt_tasks.c - Escalonamento Rate Monotonic com pthreads no Linux
 *
 * Disciplina: DAS410111 - Concorrência e Tempo Real (UFSC)
 * Aluno: Pedro Santana Steiner
 *
 * Simula um pequeno sistema de aquisição e controle com três tarefas
 * periódicas (sensor, controle e registro), cada uma em uma thread com
 * prioridade fixa (SCHED_FIFO). Para cada execução (job) o programa mede
 * o tempo de resposta e verifica se o deadline (= período) foi cumprido.
 *
 * Modos de experimento:
 *   rm        -> prioridades segundo Rate Monotonic (menor período = maior prioridade)
 *   invertido -> prioridades ao contrário (o registro, de maior período, ganha a maior prioridade)
 *   sobrecarga-> prioridades RM, mas o controle passa a gastar 20 ms (utilização > 100%)
 *
 * Uso:  sudo ./rt_tasks <modo> [duracao_s] [arquivo.csv]
 * Ex.:  sudo ./rt_tasks rm 10 resultados/rm.csv
 */

#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#define NUM_TAREFAS 3
#define MAX_JOBS    5000
#define CPU_USADA   0      /* todas as threads presas no mesmo núcleo */

/* ---------- Estruturas ---------- */

typedef struct {
    int    job;            /* número da execução */
    double liberacao_ms;   /* instante em que o job deveria começar (relativo a t0) */
    double inicio_ms;      /* instante em que realmente começou a rodar */
    double fim_ms;         /* instante em que terminou */
    double resposta_ms;    /* fim - liberação */
    int    perdeu;         /* 1 se resposta > deadline */
} RegistroJob;

typedef struct {
    const char *nome;
    int    periodo_ms;     /* P: de quanto em quanto tempo a tarefa é liberada */
    int    execucao_ms;    /* C: tempo de processador gasto em cada job */
    int    deadline_ms;    /* D: aqui D = P */
    int    prioridade;     /* prioridade SCHED_FIFO (maior número = mais prioritária) */
    RegistroJob *jobs;
    int    num_jobs;
} Tarefa;

/* ---------- Variáveis globais ---------- */

static Tarefa tarefas[NUM_TAREFAS];
static struct timespec t0;      /* instante comum da primeira liberação */
static double duracao_ms;

/* ---------- Funções de tempo ---------- */

static double ts_para_ms(const struct timespec *t)
{
    return t->tv_sec * 1000.0 + t->tv_nsec / 1e6;
}

static double agora_relativo_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return ts_para_ms(&t) - ts_para_ms(&t0);
}

static void soma_ms(struct timespec *t, int ms)
{
    t->tv_nsec += (long)ms * 1000000L;
    while (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        t->tv_sec++;
    }
}

/*
 * Simula o "trabalho" da tarefa: ocupa o processador até a própria thread
 * ter consumido 'ms' milissegundos de CPU. Usamos o relógio de CPU da
 * thread (CLOCK_THREAD_CPUTIME_ID): se a thread for interrompida por outra
 * mais prioritária, esse relógio para, então o tempo de execução C é
 * respeitado mesmo com preempção - exatamente como no modelo teórico.
 */
static void trabalho_cpu(int ms)
{
    struct timespec ini, atual;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ini);
    double alvo = ts_para_ms(&ini) + ms;
    volatile unsigned long contador = 0;
    do {
        for (int i = 0; i < 1000; i++)
            contador++;            /* "cálculo" sem efeito, só para gastar CPU */
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &atual);
    } while (ts_para_ms(&atual) < alvo);
}

/* ---------- Corpo de cada thread ---------- */

static void *corpo_tarefa(void *arg)
{
    Tarefa *t = (Tarefa *)arg;
    struct timespec proxima = t0;   /* todas começam juntas: instante crítico */
    int j = 0;

    while (j < MAX_JOBS) {
        double liberacao = (double)j * t->periodo_ms;   /* k-ésima liberação: k * P */
        if (liberacao >= duracao_ms)
            break;

        /* dorme até o instante absoluto da próxima liberação */
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &proxima, NULL);

        double inicio = agora_relativo_ms();
        trabalho_cpu(t->execucao_ms);
        double fim = agora_relativo_ms();

        RegistroJob *r = &t->jobs[j];
        r->job          = j;
        r->liberacao_ms = liberacao;
        r->inicio_ms    = inicio;
        r->fim_ms       = fim;
        r->resposta_ms  = fim - liberacao;
        r->perdeu       = r->resposta_ms > t->deadline_ms;

        j++;
        soma_ms(&proxima, t->periodo_ms);
    }
    t->num_jobs = j;
    return NULL;
}

/* ---------- Configuração dos experimentos ---------- */

static void configura(const char *modo)
{
    /*            nome        P    C   D   prio */
    Tarefa base[NUM_TAREFAS] = {
        { "T1_sensor",    20,  5,  20, 0, NULL, 0 },
        { "T2_controle",  40, 10,  40, 0, NULL, 0 },
        { "T3_registro", 100, 30, 100, 0, NULL, 0 },
    };

    if (strcmp(modo, "rm") == 0) {
        /* Rate Monotonic: menor período -> maior prioridade */
        base[0].prioridade = 30;
        base[1].prioridade = 20;
        base[2].prioridade = 10;
    } else if (strcmp(modo, "invertido") == 0) {
        /* Contrário do RM: maior período -> maior prioridade */
        base[0].prioridade = 10;
        base[1].prioridade = 20;
        base[2].prioridade = 30;
    } else if (strcmp(modo, "sobrecarga") == 0) {
        /* RM, mas o controle fica mais pesado: U = 0,25 + 0,50 + 0,30 = 1,05 */
        base[0].prioridade = 30;
        base[1].prioridade = 20;
        base[2].prioridade = 10;
        base[1].execucao_ms = 20;
    } else {
        fprintf(stderr, "Modo desconhecido: %s (use rm, invertido ou sobrecarga)\n", modo);
        exit(1);
    }

    for (int i = 0; i < NUM_TAREFAS; i++) {
        tarefas[i] = base[i];
        tarefas[i].jobs = calloc(MAX_JOBS, sizeof(RegistroJob));
        if (!tarefas[i].jobs) {
            perror("calloc");
            exit(1);
        }
    }
}

/* ---------- Programa principal ---------- */

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Uso: sudo %s <rm|invertido|sobrecarga> [duracao_s] [saida.csv]\n", argv[0]);
        return 1;
    }
    const char *modo = argv[1];
    double duracao_s = argc > 2 ? atof(argv[2]) : 10.0;
    const char *saida = argc > 3 ? argv[3] : "resultado.csv";
    duracao_ms = duracao_s * 1000.0;

    configura(modo);

    /* 1) Prende o processo inteiro em um único núcleo. Sem isso, cada
     *    thread rodaria em um núcleo diferente e nunca disputariam o
     *    processador - o escalonamento não apareceria no experimento. */
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    CPU_SET(CPU_USADA, &cpus);
    if (sched_setaffinity(0, sizeof(cpus), &cpus) != 0) {
        perror("sched_setaffinity");
        return 1;
    }

    /* 2) Trava a memória na RAM para evitar atrasos por falta de página. */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        perror("aviso: mlockall");

    /* 3) A thread principal fica com prioridade acima de todas, para criar
     *    as tarefas sem ser interrompida. */
    struct sched_param sp_main = { .sched_priority = 40 };
    if (sched_setscheduler(0, SCHED_FIFO, &sp_main) != 0) {
        if (errno == EPERM)
            fprintf(stderr, "Erro: sem permissão para tempo real. Rode com sudo.\n");
        else
            perror("sched_setscheduler");
        return 1;
    }

    /* 4) Primeira liberação de todas as tarefas: daqui a 200 ms. */
    clock_gettime(CLOCK_MONOTONIC, &t0);
    soma_ms(&t0, 200);

    /* 5) Cria uma thread por tarefa com SCHED_FIFO e a prioridade definida. */
    pthread_t threads[NUM_TAREFAS];
    for (int i = 0; i < NUM_TAREFAS; i++) {
        pthread_attr_t attr;
        struct sched_param sp = { .sched_priority = tarefas[i].prioridade };
        pthread_attr_init(&attr);
        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
        pthread_attr_setschedparam(&attr, &sp);
        pthread_attr_setaffinity_np(&attr, sizeof(cpus), &cpus);

        int err = pthread_create(&threads[i], &attr, corpo_tarefa, &tarefas[i]);
        pthread_attr_destroy(&attr);
        if (err != 0) {
            fprintf(stderr, "Erro ao criar %s: %s\n", tarefas[i].nome, strerror(err));
            return 1;
        }
    }

    printf("Modo: %s | duracao: %.0f s | nucleo: %d\n", modo, duracao_s, CPU_USADA);
    printf("Rodando... (aguarde)\n");

    for (int i = 0; i < NUM_TAREFAS; i++)
        pthread_join(threads[i], NULL);

    /* 6) Grava todos os jobs em CSV para a análise em Python. */
    FILE *f = fopen(saida, "w");
    if (!f) {
        perror("fopen");
        return 1;
    }
    fprintf(f, "modo,tarefa,periodo_ms,execucao_ms,prioridade,job,liberacao_ms,inicio_ms,fim_ms,resposta_ms,perdeu_deadline\n");
    for (int i = 0; i < NUM_TAREFAS; i++) {
        Tarefa *t = &tarefas[i];
        for (int j = 0; j < t->num_jobs; j++) {
            RegistroJob *r = &t->jobs[j];
            fprintf(f, "%s,%s,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%d\n",
                    modo, t->nome, t->periodo_ms, t->execucao_ms, t->prioridade,
                    r->job, r->liberacao_ms, r->inicio_ms, r->fim_ms,
                    r->resposta_ms, r->perdeu);
        }
    }
    fclose(f);

    /* 7) Resumo na tela. */
    printf("\n%-12s %5s %5s %5s %6s %8s %10s %10s\n",
           "Tarefa", "P", "C", "Prio", "Jobs", "Perdas", "Resp.med", "Resp.max");
    for (int i = 0; i < NUM_TAREFAS; i++) {
        Tarefa *t = &tarefas[i];
        int perdas = 0;
        double soma = 0, max = 0;
        for (int j = 0; j < t->num_jobs; j++) {
            perdas += t->jobs[j].perdeu;
            soma += t->jobs[j].resposta_ms;
            if (t->jobs[j].resposta_ms > max)
                max = t->jobs[j].resposta_ms;
        }
        printf("%-12s %5d %5d %5d %6d %8d %8.2fms %8.2fms\n",
               t->nome, t->periodo_ms, t->execucao_ms, t->prioridade, t->num_jobs,
               perdas, t->num_jobs ? soma / t->num_jobs : 0.0, max);
    }
    printf("\nDados salvos em %s\n", saida);

    for (int i = 0; i < NUM_TAREFAS; i++)
        free(tarefas[i].jobs);
    return 0;
}
