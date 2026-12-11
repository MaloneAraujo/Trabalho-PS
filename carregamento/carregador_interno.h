/*
 * carregamento/carregador_interno.h
 * Fase 5 - Integrante 1 (Malone Mendes de Araujo):
 * Contratos internos, estruturas de dados e assinaturas do subsistema de carga.
 */
#ifndef CARREGADOR_INTERNO_H
#define CARREGADOR_INTERNO_H

#include <stddef.h>
#include <stdint.h>
#include "carregador.h"
#include "montagem/montador.h"

typedef enum {
    FMT_DESCONHECIDO = 0,
    FMT_OBJ_ABSOLUTO = 1,
    FMT_SICXE_REL_1 = 2,
    FMT_SICXE_RBM_1 = 3,
    FMT_BINARIO_CRU = 4
} FormatoObjeto;

typedef struct {
    unsigned endereco_rel;     /* Deslocamento relativo ao inicio do modulo */
    unsigned nibbles;          /* 3 (12 bits), 5 (20 bits) ou 6 (24 bits) */
    int sinal;                 /* +1 ou -1 */
    char simbolo[ASM_NOME];    /* "@" representa a constante de relocacao local */
    int via_mapa_bits;         /* 0 = registro M, 1 = mapa de relocacao em bits */
} EntradaRelocacao;

typedef struct {
    FormatoObjeto formato;
    char nome[7];
    unsigned origem;
    unsigned tamanho;
    unsigned entrada;
    uint8_t texto[MEM_TAMANHO];
    uint8_t emitido[MEM_TAMANHO];
    unsigned nexternos;
    unsigned nrelocacoes;
    EntradaRelocacao relocacoes[ASM_AJUSTES];
} ObjetoLido;

typedef struct {
    uint8_t mapa_ocupacao[MEM_TAMANHO]; /* 0 = livre, 1 = alocado */
    unsigned nblocos;
    SegmentoCarregado blocos[CAR_MAX_SEGMENTOS];
} AlocadorMemoria;

/* --- Alocador de Memoria (carregamento/alocador.c - Malone) --- */
void aloc_inicializar(AlocadorMemoria *aloc);
int aloc_reservar_fixo(AlocadorMemoria *aloc, const char *nome,
                       unsigned origem, unsigned base, unsigned tamanho,
                       char *erro, size_t erro_tam);
int aloc_reservar_auto(AlocadorMemoria *aloc, const char *nome,
                       unsigned origem, unsigned tamanho, unsigned alinhamento,
                       unsigned *base_out, char *erro, size_t erro_tam);
unsigned aloc_espaco_livre_total(const AlocadorMemoria *aloc);

/* --- Motor de Relocacao (carregamento/relocador.c - Gabriel Britto) --- */
int reloc_aplicar_modulo(const ObjetoLido *obj, unsigned base_final,
                         uint8_t imagem[MEM_TAMANHO], ResultadoCarga *res);
int reloc_decodificar_mapa_bits(const char *bits_hex, unsigned base_rel,
                                unsigned largura_nibbles, ObjetoLido *obj,
                                char *erro, size_t erro_tam);

/* --- Executores de Carga (carregador_absoluto.c / carregador_relocador.c - Joao Victor) --- */
int executar_carga_absoluta(const ObjetoLido *obj, AlocadorMemoria *aloc,
                            ResultadoCarga *res);
int executar_carga_relocavel(const ObjetoLido *obj, unsigned endereco_carga,
                             AlocadorMemoria *aloc, ResultadoCarga *res);

#endif
