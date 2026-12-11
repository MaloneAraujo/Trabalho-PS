/* Fase 5 - Joao Victor: executor do carregador absoluto.
 * Contrato: carregador_interno.h, secao 4.2 do planejamento da equipe.
 * A imagem e o alocador so sao publicados depois de validar toda a carga. */
#include "carregador_interno.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int falhar(ResultadoCarga *res, const char *mensagem) {
    if (res) snprintf(res->erro, sizeof res->erro, "%s", mensagem);
    return 0;
}

int executar_carga_absoluta(const ObjetoLido *obj, AlocadorMemoria *aloc,
                           ResultadoCarga *res) {
    ResultadoCarga *nova;
    AlocadorMemoria *reserva;
    SegmentoCarregado *segmento;
    unsigned i;
    int ok;
    char detalhe[320], nome[7] = {0};

    if (!obj || !aloc || !res) return falhar(res, "Argumentos invalidos na carga absoluta.");
    if (obj->formato != FMT_OBJ_ABSOLUTO && obj->formato != FMT_BINARIO_CRU)
        return falhar(res, "Carga absoluta exige objeto H/T/E absoluto ou binario cru.");
    if (!obj->tamanho || obj->origem >= MEM_TAMANHO ||
        obj->tamanho > MEM_TAMANHO - obj->origem)
        return falhar(res, "Segmento absoluto fora dos limites da memoria.");
    if (obj->entrada < obj->origem || obj->entrada - obj->origem >= obj->tamanho ||
        !obj->emitido[obj->entrada])
        return falhar(res, "Entrada absoluta deve apontar para texto emitido do segmento.");
    if (obj->nexternos || obj->nrelocacoes)
        return falhar(res, "Objeto absoluto contem referencias ou relocacoes pendentes.");
    if (res->nsegmentos >= CAR_MAX_SEGMENTOS || aloc->nblocos >= CAR_MAX_SEGMENTOS)
        return falhar(res, "Limite de segmentos carregados excedido.");
    if (res->tamanho_total > MEM_TAMANHO - obj->tamanho)
        return falhar(res, "Tamanho total de carga excede a memoria.");
    if (!memchr(obj->nome, '\0', sizeof obj->nome))
        return falhar(res, "Nome do segmento absoluto sem terminador.");
    for (i = 0; i < MEM_TAMANHO; ++i)
        if (obj->emitido[i] && (i < obj->origem || i - obj->origem >= obj->tamanho))
            return falhar(res, "Texto absoluto fora do segmento declarado.");

    nova = malloc(sizeof *nova);
    reserva = malloc(sizeof *reserva);
    if (!nova || !reserva) {
        free(nova);
        free(reserva);
        return falhar(res, "Memoria insuficiente para preparar carga absoluta.");
    }
    *nova = *res;
    *reserva = *aloc;
    nova->erro[0] = '\0';
    snprintf(nome, sizeof nome, "%s", obj->nome[0] ? obj->nome : "PROG");
    ok = aloc_reservar_fixo(reserva, nome, obj->origem, obj->origem,
                            obj->tamanho, nova->erro, sizeof nova->erro);
    if (ok) {
        /* Limpar inclusive RESB/RESW, sem reaproveitar bytes antigos da imagem. */
        memset(nova->imagem + obj->origem, 0, obj->tamanho);
        memset(nova->emitido + obj->origem, 0, obj->tamanho);
        for (i = 0; i < obj->tamanho; ++i) {
            unsigned addr = obj->origem + i;
            if (obj->emitido[addr]) {
                nova->imagem[addr] = obj->texto[addr];
                nova->emitido[addr] = 1;
            }
        }
        memcpy(nova->ocupado, reserva->mapa_ocupacao, sizeof nova->ocupado);
        segmento = &nova->segmentos[nova->nsegmentos++];
        memset(segmento, 0, sizeof *segmento);
        memcpy(segmento->nome, nome, sizeof nome);
        segmento->origem = segmento->base = obj->origem;
        segmento->tamanho = obj->tamanho;
        segmento->delta = 0;
        if (nova->nsegmentos == 1 || obj->origem < nova->inicio)
            nova->inicio = obj->origem;
        /* Total de bytes alocados, sem contar os intervalos entre segmentos. */
        nova->tamanho_total += obj->tamanho;
        nova->entrada = obj->entrada;
        nova->modo = obj->formato == FMT_BINARIO_CRU ? CAR_MODO_BINARIO_CRU : CAR_MODO_ABSOLUTO;
        *aloc = *reserva;
        *res = *nova;
    } else {
        snprintf(detalhe, sizeof detalhe, "%s", nova->erro[0] ? nova->erro :
                 "Falha ao reservar segmento absoluto.");
    }
    free(nova);
    free(reserva);
    if (!ok) return falhar(res, detalhe);
    return 1;
}
