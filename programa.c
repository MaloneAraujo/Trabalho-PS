#include "programa.h"
#include "montagem/macros.h"
#include "montagem/montador.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int eh_extensao_asm(const char *caminho) {
    const char *ext = strrchr(caminho, '.');
    return ext && strlen(ext) == 4 &&
           tolower((unsigned char)ext[1]) == 'a' &&
           tolower((unsigned char)ext[2]) == 's' &&
           tolower((unsigned char)ext[3]) == 'm';
}

static void preencher_info_asm(const Montagem *montagem, ResultadoCarga *info) {
    memset(info, 0, sizeof *info);
    info->modo = CAR_MODO_ABSOLUTO;
    info->inicio = montagem->inicio;
    info->tamanho_total = montagem->bytes;
    info->entrada = montagem->entrada;
    info->nsegmentos = 1;
    memcpy(info->imagem, montagem->imagem, sizeof info->imagem);

    snprintf(info->segmentos[0].nome, sizeof info->segmentos[0].nome, "%s",
             montagem->nome[0] ? montagem->nome : "PROG");
    info->segmentos[0].origem = montagem->inicio;
    info->segmentos[0].base = montagem->inicio;
    info->segmentos[0].tamanho = montagem->bytes;
    info->segmentos[0].delta = 0;

    for (unsigned i = 0; i < montagem->bytes && (montagem->inicio + i) < MEM_TAMANHO; ++i) {
        info->ocupado[montagem->inicio + i] = 1;
        info->emitido[montagem->inicio + i] = 1;
    }
}

int programa_carregar_em(Maquina *m, const char *caminho, unsigned endereco_carga,
                         ResultadoCarga *info, char *erro, size_t tamanho) {
    if (!m || !caminho || !*caminho) {
        if (erro && tamanho) snprintf(erro, tamanho, "maquina ou caminho invalido");
        return -1;
    }

    if (eh_extensao_asm(caminho)) {
        Montagem *montagem = calloc(1, sizeof *montagem);
        if (!montagem) {
            if (erro && tamanho) snprintf(erro, tamanho, "memoria insuficiente");
            return -1;
        }
        int ok = montar_com_macros(caminho, montagem, erro, tamanho);
        if (!ok) {
            if (erro && tamanho && !*erro)
                snprintf(erro, tamanho, "montador: %s", montagem->erro);
            free(montagem);
            return -1;
        }
        int res = sim_carregar_imagem(m, montagem->imagem, sizeof montagem->imagem,
                                      montagem->entrada, erro, tamanho);
        if (res == 0 && info) preencher_info_asm(montagem, info);
        free(montagem);
        return res;
    }

    ResultadoCarga *carga = calloc(1, sizeof *carga);
    if (!carga) {
        if (erro && tamanho) snprintf(erro, tamanho, "memoria insuficiente");
        return -1;
    }

    if (!carregar_arquivo(caminho, endereco_carga, carga)) {
        if (erro && tamanho) snprintf(erro, tamanho, "%s", carga->erro);
        free(carga);
        return -1;
    }

    int res = sim_carregar_imagem(m, carga->imagem, sizeof carga->imagem,
                                  carga->entrada, erro, tamanho);
    if (res == 0 && info) *info = *carga;
    free(carga);
    return res;
}

int programa_carregar_multiplos(Maquina *m, const char *const *caminhos,
                                unsigned quantidade, unsigned endereco_carga,
                                ResultadoCarga *info, char *erro, size_t tamanho) {
    if (!m || !caminhos || quantidade == 0) {
        if (erro && tamanho) snprintf(erro, tamanho, "nenhum modulo informado");
        return -1;
    }
    if (quantidade == 1) {
        return programa_carregar_em(m, caminhos[0], endereco_carga, info, erro, tamanho);
    }

    ResultadoCarga *carga = calloc(1, sizeof *carga);
    if (!carga) {
        if (erro && tamanho) snprintf(erro, tamanho, "memoria insuficiente");
        return -1;
    }

    if (!carregar_modulos(caminhos, quantidade, endereco_carga, carga)) {
        if (erro && tamanho) snprintf(erro, tamanho, "%s", carga->erro);
        free(carga);
        return -1;
    }

    int res = sim_carregar_imagem(m, carga->imagem, sizeof carga->imagem,
                                  carga->entrada, erro, tamanho);
    if (res == 0 && info) *info = *carga;
    free(carga);
    return res;
}

int programa_carregar(Maquina *m, const char *caminho, char *erro, size_t tamanho) {
    return programa_carregar_em(m, caminho, CAR_ENDERECO_AUTO, NULL, erro, tamanho);
}
