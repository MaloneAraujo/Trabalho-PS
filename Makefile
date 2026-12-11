# Simulador em Raylib + ferramentas de terminal (montador, ligador, carregador).
CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CPPFLAGS = -I. -Imontagem -Icarregamento
LDLIBS = -lm
ifeq ($(OS),Windows_NT)
EXE = .exe
GUI_CFLAGS = -Ivendor/raylib/include
GUI_LIBS = vendor/raylib/lib/libraylib.a -lopengl32 -lgdi32 -lwinmm -mwindows
else
GUI_CFLAGS = $(shell pkg-config --cflags raylib)
GUI_LIBS = $(shell pkg-config --libs raylib)
endif

NUCLEO = memoria.c decodificador.c Aritimetica.c instrucoes_movimentacao_desvios.c sim_real.c
CABECALHOS = sicxe_config.h sicxe.h memoria.h decodificador.h Aritimetica.h instrucoes_movimentacao_desvios.h
MONTADOR = montagem/parser.c montagem/tabelas.c montagem/passos.c montagem/objeto.c montagem/ligacao.c
MACROS = montagem/macros.c montagem/macros_parser.c montagem/macros_definicao.c montagem/macros_tabela.c montagem/macros_expansao.c
MONTADOR += $(MACROS) montagem/macro_montador.c
ASM_HEADERS = montagem/montador.h montagem/interno.h montagem/macros.h montagem/macros_interno.h montagem/macros_parser.h sicxe_config.h
CARREGADOR = carregamento/carregador.c carregamento/carregador_parser.c carregamento/carregador_absoluto.c carregamento/carregador_relocador.c carregamento/relocador.c carregamento/alocador.c ligacao/ligador.c
CAR_HEADERS = $(wildcard carregamento/*.h) ligacao/ligador.h sicxe_config.h

.PHONY: all terminal teste executar interface clean
all: terminal interface
terminal: simulador$(EXE) montador$(EXE) ligador$(EXE) carregador$(EXE)
interface: simulador-gui$(EXE)

carregador$(EXE): carregamento/main.c $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ carregamento/main.c $(CARREGADOR)

teste_carregador$(EXE): testes/teste_carregador.c $(CARREGADOR) $(CAR_HEADERS) $(MONTADOR) $(ASM_HEADERS) $(NUCLEO) $(CABECALHOS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_carregador.c $(CARREGADOR) $(MONTADOR) $(NUCLEO) $(LDLIBS)

teste_carregador_parser$(EXE): testes/teste_carregador_parser.c carregamento/carregador_parser.c $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_carregador_parser.c carregamento/carregador_parser.c

teste_alocador$(EXE): testes/teste_alocador.c carregamento/alocador.c $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_alocador.c carregamento/alocador.c

teste_relocador$(EXE): testes/teste_relocador.c carregamento/relocador.c $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_relocador.c carregamento/relocador.c

teste_carga_modos$(EXE): testes/teste_carga_modos.c carregamento/carregador_absoluto.c carregamento/carregador_relocador.c carregamento/alocador.c carregamento/relocador.c $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_carga_modos.c carregamento/carregador_absoluto.c carregamento/carregador_relocador.c carregamento/alocador.c carregamento/relocador.c

ligador$(EXE): ligacao/main.c ligacao/ligador.c ligacao/ligador.h montagem/montador.h sicxe_config.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ ligacao/main.c ligacao/ligador.c

teste_ligador$(EXE): testes/teste_ligador.c ligacao/ligador.h $(MONTADOR) $(ASM_HEADERS) $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_ligador.c $(MONTADOR) $(NUCLEO) $(CARREGADOR) $(LDLIBS)

simulador-gui$(EXE): main.c memview.c memview.h programa.c programa.h $(NUCLEO) $(CABECALHOS) $(MONTADOR) $(ASM_HEADERS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GUI_CFLAGS) -o $@ main.c memview.c programa.c $(NUCLEO) $(MONTADOR) $(CARREGADOR) $(GUI_LIBS) $(LDLIBS)

teste_programa$(EXE): testes/teste_programa.c programa.c programa.h $(NUCLEO) $(CABECALHOS) $(MONTADOR) $(ASM_HEADERS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_programa.c programa.c $(NUCLEO) $(MONTADOR) $(CARREGADOR) $(LDLIBS)

montador$(EXE): montagem/main.c $(MONTADOR) $(ASM_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ montagem/main.c $(MONTADOR)

teste_montador$(EXE): testes/teste_montador.c $(MONTADOR) $(ASM_HEADERS) $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_montador.c $(MONTADOR) $(NUCLEO) $(CARREGADOR) $(LDLIBS)

simulador$(EXE): main_cli.c $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ main_cli.c $(NUCLEO) $(CARREGADOR) $(LDLIBS)

teste_sim_real$(EXE): teste_sim_real.c $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ teste_sim_real.c $(NUCLEO) $(CARREGADOR) $(LDLIBS)

teste_integracao$(EXE): testes/teste_integracao.c $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_integracao.c $(NUCLEO) $(CARREGADOR) $(LDLIBS)

teste_instrucoes$(EXE): testes/teste_instrucoes.c $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_instrucoes.c $(NUCLEO) $(CARREGADOR) $(LDLIBS)

teste_macros_parser$(EXE): testes/teste_macros_parser.c montagem/macros_parser.c montagem/macros_parser.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_macros_parser.c montagem/macros_parser.c

teste_macros_tabela$(EXE): testes/teste_macros_tabela.c montagem/macros_tabela.c montagem/macros_interno.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_macros_tabela.c montagem/macros_tabela.c

teste_expansao$(EXE): testes/teste_expansao.c montagem/macros_expansao.c montagem/macros_interno.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_expansao.c montagem/macros_expansao.c

teste_macros$(EXE): testes/teste_macros.c montagem/macros_parser.c montagem/macros_definicao.c montagem/macros_tabela.c montagem/macros_expansao.c $(ASM_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_macros.c montagem/macros_parser.c montagem/macros_definicao.c montagem/macros_tabela.c montagem/macros_expansao.c

teste_interface_macros$(EXE): testes/teste_interface_macros.c programa.c programa.h $(MONTADOR) $(ASM_HEADERS) $(NUCLEO) $(CABECALHOS) $(CARREGADOR) $(CAR_HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ testes/teste_interface_macros.c programa.c $(MONTADOR) $(NUCLEO) $(CARREGADOR) $(LDLIBS)

teste: teste_sim_real$(EXE) teste_integracao$(EXE) teste_instrucoes$(EXE) teste_montador$(EXE) teste_programa$(EXE) teste_macros_parser$(EXE) teste_macros_tabela$(EXE) teste_expansao$(EXE) teste_macros$(EXE) teste_interface_macros$(EXE) teste_ligador$(EXE) teste_alocador$(EXE) teste_carregador_parser$(EXE) teste_relocador$(EXE) teste_carga_modos$(EXE) teste_carregador$(EXE)
	./teste_sim_real$(EXE) exemplo.obj
	./teste_integracao$(EXE)
	./teste_instrucoes$(EXE)
	./teste_montador$(EXE)
	./teste_programa$(EXE)
	./teste_macros_parser$(EXE)
	./teste_macros_tabela$(EXE)
	./teste_expansao$(EXE)
	./teste_macros$(EXE)
	./teste_interface_macros$(EXE)
	./teste_ligador$(EXE)
	./teste_alocador$(EXE)
	./teste_carregador_parser$(EXE)
	./teste_relocador$(EXE)
	./teste_carga_modos$(EXE)
	./teste_carregador$(EXE)

executar: simulador$(EXE)
	./simulador$(EXE) exemplo.obj

clean:
	rm -f carregador$(EXE) teste_alocador$(EXE) teste_relocador$(EXE) teste_carga_modos$(EXE) teste_carregador$(EXE) teste_carregador_parser$(EXE) ligador$(EXE) teste_ligador$(EXE) simulador$(EXE) simulador-gui$(EXE) montador$(EXE) teste_programa$(EXE) teste_montador$(EXE) teste_sim_real$(EXE) teste_integracao$(EXE) teste_instrucoes$(EXE) teste_macros_parser$(EXE) teste_macros_tabela$(EXE) teste_expansao$(EXE) teste_macros$(EXE) teste_interface_macros$(EXE)
