#ifndef LIGADOR_H
#define LIGADOR_H
#include <stdio.h>
#include <stdint.h>
#include "sicxe_config.h"
#define LIG_MODULOS 32
#define LIG_SIMBOLOS 2048
#define LIG_RELOCACOES 1024
typedef struct {
    char nome[32];
    int64_t valor;
    int relativo;
} SimboloGlobal;
typedef struct {
    char nome[7];
    unsigned origem, base, tamanho;
    int64_t delta;
} ModuloLigado;
typedef struct {
    char modulo[7];
    unsigned endereco_orig, endereco_final, nibbles;
    unsigned valor_antes, valor_depois;
} RelocacaoFeita;
typedef struct {
    uint8_t imagem[MEM_TAMANHO], emitido[MEM_TAMANHO];
    char nome[7];
    unsigned inicio, tamanho, entrada, nmodulos, nsimbolos;
    unsigned nrelocacoes, nrelocacoes_total;
    ModuloLigado modulos[LIG_MODULOS];
    SimboloGlobal simbolos[LIG_SIMBOLOS];
    RelocacaoFeita relocacoes[LIG_RELOCACOES];
    char erro[320];
} Ligacao;
/* Duas passagens; entradas SICXE-REL-1. Saida valida somente no sucesso.
 * Alocar Ligacao no heap. A API nao altera o simulador nem cria arquivos. */
int ligar(const char *const *arquivos,unsigned quantidade,unsigned carga,Ligacao *saida);
int escrever_ligado(FILE *arquivo,const Ligacao *l);
#endif
