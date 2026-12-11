#ifndef CARREGADOR_H
#define CARREGADOR_H

#include <stddef.h>
#include <stdint.h>
#include "sicxe_config.h"

#define CAR_MAX_SEGMENTOS 32u
#define CAR_MAX_RELOCACOES 1024u
#define CAR_ENDERECO_AUTO 0xFFFFFFFFu

typedef enum {
    CAR_MODO_ABSOLUTO = 1,
    CAR_MODO_RELOCADOR = 2,
    CAR_MODO_LIGADOR_CARREGADOR = 3,
    CAR_MODO_BINARIO_CRU = 4
} ModoCarga;

typedef struct {
    char nome[7];
    unsigned origem, base, tamanho;
    int64_t delta; /* base - origem */
} SegmentoCarregado;

typedef struct {
    char segmento[7];
    unsigned endereco_orig, endereco_final, nibbles;
    unsigned valor_antes, valor_depois;
    int via_mapa_bits;
} RelocacaoCarga;

typedef struct {
    ModoCarga modo;
    uint8_t imagem[MEM_TAMANHO];
    uint8_t ocupado[MEM_TAMANHO];
    uint8_t emitido[MEM_TAMANHO];
    unsigned inicio, tamanho_total, entrada;
    unsigned nsegmentos, nrelocacoes, nrelocacoes_total;
    SegmentoCarregado segmentos[CAR_MAX_SEGMENTOS];
    RelocacaoCarga relocacoes[CAR_MAX_RELOCACOES];
    char erro[320];
} ResultadoCarga;

/* Retorno: 1 em sucesso, 0 em erro. Alocar ResultadoCarga com calloc.
 * Nao altera o simulador nem grava arquivos. Em erro, somente saida->erro
 * e atualizado; o restante de um resultado anterior permanece preservado.
 * AUTO preserva a origem de absolutos e solicita alocacao de relocaveis.
 * Objetos absolutos e binarios crus mantem seus enderecos fixos. */
int carregar_arquivo(const char *caminho, unsigned endereco_carga,
                     ResultadoCarga *saida);

/* Liga e carrega 1..CAR_MAX_SEGMENTOS modulos SICXE-REL-1 diretamente
 * na imagem, em duas passagens, sem arquivo objeto intermediario.
 * AUTO escolhe a base zero na imagem inicialmente vazia. */
int carregar_modulos(const char *const *caminhos, unsigned quantidade,
                     unsigned endereco_carga, ResultadoCarga *saida);

#endif
