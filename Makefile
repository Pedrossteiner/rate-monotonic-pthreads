CC = gcc
CFLAGS = -O2 -Wall -Wextra -pthread
DUR ?= 10

all: rt_tasks

rt_tasks: rt_tasks.c
	$(CC) $(CFLAGS) -o $@ $< -pthread

# Roda os três experimentos (precisa de sudo) e gera a análise
experimentos: rt_tasks
	mkdir -p resultados
	sudo ./rt_tasks rm $(DUR) resultados/rm.csv
	sudo ./rt_tasks invertido $(DUR) resultados/invertido.csv
	sudo ./rt_tasks sobrecarga $(DUR) resultados/sobrecarga.csv
	sudo chown -R $$USER resultados

analise:
	python3 analise.py

clean:
	rm -f rt_tasks
	rm -rf resultados figuras

.PHONY: all experimentos analise clean
