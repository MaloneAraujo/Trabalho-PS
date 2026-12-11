/* Fase 5 - Joao Victor: executor do carregador relocador.
 * O motor reloc_aplicar_modulo pertence ao modulo relocador.c (Gabriel Britto).
 * Falhas preservam o alocador e o resultado anterior, exceto res->erro. */
#include "carregador_interno.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int falhar(ResultadoCarga *res, const char *mensagem) {
    if (res) snprintf(res->erro, sizeof res->erro, "%s", mensagem);
    return 0;
}

int executar_carga_relocavel(const ObjetoLido *obj, unsigned endereco_carga,
                             AlocadorMemoria *aloc, ResultadoCarga *res) {
    ResultadoCarga *nova;
    AlocadorMemoria *reserva;
    SegmentoCarregado *segmento;
    unsigned i, base_final = endereco_carga;
    int ok;
    char detalhe[320], nome[7] = {0};

    if (!obj || !aloc || !res) return falhar(res, "Argumentos invalidos na carga relocavel.");
    if (obj->formato != FMT_SICXE_REL_1 && obj->formato != FMT_SICXE_RBM_1)
        return falhar(res, "Carga relocavel exige SICXE-REL-1 ou SICXE-RBM-1.");
    if (!obj->tamanho || obj->origem >= MEM_TAMANHO ||
        obj->tamanho > MEM_TAMANHO - obj->origem)
        return falhar(res, "Segmento relocavel de origem invalido.");
    if (obj->nexternos)
        return falhar(res, "Modulo com simbolos externos pendentes: execute a ligacao primeiro.");
    if (obj->nrelocacoes > ASM_AJUSTES || res->nrelocacoes > CAR_MAX_RELOCACOES)
        return falhar(res, "Quantidade de relocacoes fora do limite.");
    if (obj->entrada < obj->origem || obj->entrada - obj->origem >= obj->tamanho ||
        !obj->emitido[obj->entrada])
        return falhar(res, "Entrada relocavel deve apontar para texto emitido do segmento.");
    if (res->nsegmentos >= CAR_MAX_SEGMENTOS || aloc->nblocos >= CAR_MAX_SEGMENTOS)
        return falhar(res, "Limite de segmentos carregados excedido.");
    if (res->tamanho_total > MEM_TAMANHO - obj->tamanho)
        return falhar(res, "Tamanho total de carga excede a memoria.");
    if (!memchr(obj->nome, '\0', sizeof obj->nome))
        return falhar(res, "Nome do segmento relocavel sem terminador.");
    for (i = 0; i < MEM_TAMANHO; ++i)
        if (obj->emitido[i] && (i < obj->origem || i - obj->origem >= obj->tamanho))
            return falhar(res, "Texto relocavel fora do segmento declarado.");
    if (endereco_carga != CAR_ENDERECO_AUTO &&
        (endereco_carga >= MEM_TAMANHO || obj->tamanho > MEM_TAMANHO - endereco_carga))
        return falhar(res, "Endereco de carga ultrapassa a memoria.");

    nova = malloc(sizeof *nova);
    reserva = malloc(sizeof *reserva);
    if (!nova || !reserva) {
        free(nova);
        free(reserva);
        return falhar(res, "Memoria insuficiente para preparar carga relocavel.");
    }
    *nova = *res;
    *reserva = *aloc;
    nova->erro[0] = '\0';
    snprintf(nome, sizeof nome, "%s", obj->nome[0] ? obj->nome : "PROG");
    if (endereco_carga == CAR_ENDERECO_AUTO)
        ok = aloc_reservar_auto(reserva, nome, obj->origem, obj->tamanho,
                                1u, &base_final, nova->erro, sizeof nova->erro);
    else
        ok = aloc_reservar_fixo(reserva, nome, obj->origem, base_final,
                                obj->tamanho, nova->erro, sizeof nova->erro);
    /* Validar tambem o retorno do alocador antes de indexar os vetores. */
    if (ok && (base_final >= MEM_TAMANHO || obj->tamanho > MEM_TAMANHO - base_final))
        ok = falhar(nova, "Alocador retornou base fora da memoria.");
    if (ok) {
        memset(nova->imagem + base_final, 0, obj->tamanho);
        memset(nova->emitido + base_final, 0, obj->tamanho);
        for (i = 0; i < obj->tamanho; ++i)
            if (obj->emitido[obj->origem + i]) {
                nova->imagem[base_final + i] = obj->texto[obj->origem + i];
                nova->emitido[base_final + i] = 1;
            }
        ok = reloc_aplicar_modulo(obj, base_final, nova->imagem, nova);
    }
    if (ok) {
        nova->entrada = base_final + (obj->entrada - obj->origem);
        if (!nova->emitido[nova->entrada])
            ok = falhar(nova, "Entrada final nao aponta para texto emitido.");
    }
    if (ok) {
        memcpy(nova->ocupado, reserva->mapa_ocupacao, sizeof nova->ocupado);
        segmento = &nova->segmentos[nova->nsegmentos++];
        memset(segmento, 0, sizeof *segmento);
        memcpy(segmento->nome, nome, sizeof nome);
        segmento->origem = obj->origem;
        segmento->base = base_final;
        segmento->tamanho = obj->tamanho;
        segmento->delta = (int64_t)base_final - obj->origem;
        if (nova->nsegmentos == 1 || base_final < nova->inicio)
            nova->inicio = base_final;
        nova->tamanho_total += obj->tamanho;
        nova->modo = CAR_MODO_RELOCADOR;
        *aloc = *reserva;
        *res = *nova;
    } else {
        snprintf(detalhe, sizeof detalhe, "%s", nova->erro[0] ? nova->erro :
                 "Falha ao reservar ou relocar o segmento.");
    }
    free(nova);
    free(reserva);
    if (!ok) return falhar(res, detalhe);
    return 1;
}
