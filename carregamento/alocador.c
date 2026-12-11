/*
 * carregamento/alocador.c
 * Fase 5 - Integrante 1 (Malone Mendes de Araujo):
 * Gerenciador de alocacao de memoria SIC/XE (4096 bytes) com mapa de ocupacao,
 * reserva em endereco fixo, busca First-Fit alinhada e atomicidade em erros.
 */
#include "carregador_interno.h"
#include <stdio.h>
#include <string.h>

static void registrar_erro(char *erro, size_t erro_tam, const char *msg) {
    if (erro && erro_tam) {
        snprintf(erro, erro_tam, "%s", msg);
    }
}

void aloc_inicializar(AlocadorMemoria *aloc) {
    if (!aloc) return;
    memset(aloc, 0, sizeof *aloc);
}

int aloc_reservar_fixo(AlocadorMemoria *aloc, const char *nome,
                       unsigned origem, unsigned base, unsigned tamanho,
                       char *erro, size_t erro_tam) {
    SegmentoCarregado *seg;
    unsigned i;

    if (!aloc || !nome) {
        registrar_erro(erro, erro_tam, "Argumentos invalidos no alocador.");
        return 0;
    }
    if (!tamanho || base >= MEM_TAMANHO || tamanho > MEM_TAMANHO - base) {
        registrar_erro(erro, erro_tam, "Intervalo de memoria fora dos limites.");
        return 0;
    }
    if (aloc->nblocos >= CAR_MAX_SEGMENTOS) {
        registrar_erro(erro, erro_tam, "Limite de segmentos no alocador excedido.");
        return 0;
    }

    /* Verifica colisao antes de alterar qualquer byte (garante atomicidade). */
    for (i = 0u; i < tamanho; ++i) {
        if (aloc->mapa_ocupacao[base + i]) {
            if (erro && erro_tam) {
                snprintf(erro, erro_tam,
                         "Conflito de memoria no endereco 0x%05X ao carregar %s.",
                         base + i, nome[0] ? nome : "SEG");
            }
            return 0;
        }
    }

    memset(aloc->mapa_ocupacao + base, 1, tamanho);
    seg = &aloc->blocos[aloc->nblocos++];
    memset(seg, 0, sizeof *seg);
    snprintf(seg->nome, sizeof seg->nome, "%s", nome);
    seg->origem = origem;
    seg->base = base;
    seg->tamanho = tamanho;
    seg->delta = (int64_t)base - (int64_t)origem;
    return 1;
}

int aloc_reservar_auto(AlocadorMemoria *aloc, const char *nome,
                       unsigned origem, unsigned tamanho, unsigned alinhamento,
                       unsigned *base_out, char *erro, size_t erro_tam) {
    uint64_t step = alinhamento > 0u ? (uint64_t)alinhamento : 1u;
    uint64_t limite;
    uint64_t cand = 0u;

    if (!aloc || !nome || !base_out) {
        registrar_erro(erro, erro_tam, "Argumentos invalidos na alocacao automatica.");
        return 0;
    }
    if (!tamanho || tamanho > MEM_TAMANHO) {
        registrar_erro(erro, erro_tam, "Tamanho invalido para alocacao automatica.");
        return 0;
    }
    if (aloc->nblocos >= CAR_MAX_SEGMENTOS) {
        registrar_erro(erro, erro_tam, "Limite de segmentos no alocador excedido.");
        return 0;
    }

    limite = (uint64_t)(MEM_TAMANHO - tamanho);
    while (cand <= limite) {
        unsigned i = 0u;
        while (i < tamanho && !aloc->mapa_ocupacao[(unsigned)cand + i]) {
            ++i;
        }
        if (i == tamanho) {
            if (!aloc_reservar_fixo(aloc, nome, origem, (unsigned)cand, tamanho,
                                    erro, erro_tam)) {
                return 0;
            }
            *base_out = (unsigned)cand;
            return 1;
        }
        cand += (uint64_t)i + 1u;
        if (step > 1u && (cand % step) != 0u) {
            cand += step - (cand % step);
        }
    }

    if (erro && erro_tam) {
        snprintf(erro, erro_tam,
                 "Espaco contiguo insuficiente na memoria para %s (%u bytes).",
                 nome[0] ? nome : "SEG", tamanho);
    }
    return 0;
}

unsigned aloc_espaco_livre_total(const AlocadorMemoria *aloc) {
    unsigned i;
    unsigned livres = 0u;

    if (!aloc) return 0u;
    for (i = 0u; i < MEM_TAMANHO; ++i) {
        if (!aloc->mapa_ocupacao[i]) {
            ++livres;
        }
    }
    return livres;
}
