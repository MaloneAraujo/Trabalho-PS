/* Andre - API publica e orquestracao do subsistema de carregamento. */
#include "carregador.h"
#include "carregador_interno.h"
#include "carregador_parser.h"
#include "ligacao/ligador.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int falhar(ResultadoCarga *saida, const char *formato, ...)
{
    if (saida) {
        va_list args;
        va_start(args, formato);
        vsnprintf(saida->erro, sizeof saida->erro, formato, args);
        va_end(args);
    }
    return 0;
}

/* Verificacao final antes de publicar a imagem. Nenhum byte reservado
 * pode conter texto, e nenhum segmento pode sobrepor outro. */
static int validar_resultado(ResultadoCarga *res)
{
    uint8_t mapa[MEM_TAMANHO] = {0};
    unsigned inicio = MEM_TAMANHO, total = 0;
    if (!res->nsegmentos || res->nsegmentos > CAR_MAX_SEGMENTOS ||
        res->nrelocacoes > CAR_MAX_RELOCACOES ||
        res->nrelocacoes > res->nrelocacoes_total)
        return falhar(res, "Contagens invalidas no resultado de carga");
    for (unsigned i = 0; i < res->nsegmentos; ++i) {
        const SegmentoCarregado *seg = &res->segmentos[i];
        if (!seg->tamanho || seg->base >= MEM_TAMANHO ||
            seg->tamanho > MEM_TAMANHO - seg->base)
            return falhar(res, "Segmento %.6s ultrapassa a memoria", seg->nome);
        if (seg->base < inicio) inicio = seg->base;
        total += seg->tamanho;
        for (unsigned j = 0; j < seg->tamanho; ++j) {
            unsigned endereco = seg->base + j;
            if (mapa[endereco])
                return falhar(res, "Segmentos sobrepostos em %06X", endereco);
            mapa[endereco] = 1;
        }
    }
    if (res->inicio != inicio || res->tamanho_total != total)
        return falhar(res, "Inicio ou tamanho inconsistente no resultado de carga");
    for (unsigned i = 0; i < MEM_TAMANHO; ++i) {
        if (res->ocupado[i] != mapa[i] || res->emitido[i] > 1 ||
            (res->emitido[i] && !mapa[i]) ||
            (!res->emitido[i] && res->imagem[i]))
            return falhar(res, "Mapa de carga inconsistente em %06X", i);
    }
    if (res->entrada >= MEM_TAMANHO || !mapa[res->entrada])
        return falhar(res, "Entrada fora dos segmentos carregados");
    if ((res->modo == CAR_MODO_RELOCADOR ||
         res->modo == CAR_MODO_LIGADOR_CARREGADOR) && !res->emitido[res->entrada])
        return falhar(res, "Entrada aponta para reserva de memoria");
    return 1;
}

int carregar_arquivo(const char *caminho, unsigned endereco_carga,
                     ResultadoCarga *saida)
{
    ObjetoLido *obj;
    AlocadorMemoria *aloc;
    ResultadoCarga *res;
    int ok;
    if (!saida) return 0;
    if (!caminho || !*caminho)
        return falhar(saida, "Caminho de arquivo invalido");
    if (endereco_carga != CAR_ENDERECO_AUTO && endereco_carga >= MEM_TAMANHO)
        return falhar(saida, "Endereco de carga fora da memoria de %u bytes", MEM_TAMANHO);
    obj = calloc(1, sizeof *obj);
    aloc = calloc(1, sizeof *aloc);
    res = calloc(1, sizeof *res);
    if (!obj || !aloc || !res) {
        free(obj);
        free(aloc);
        free(res);
        return falhar(saida, "Memoria insuficiente para carregar o arquivo");
    }
    aloc_inicializar(aloc);
    ok = car_parser_ler_arquivo(caminho, obj, res->erro, sizeof res->erro);
    /* Mantem o diagnostico de linha no padrao da API anterior. */
    if (!ok && !strncmp(res->erro, "Linha ", 6)) res->erro[0] = 'l';
    if (ok) {
        switch (obj->formato) {
            case FMT_OBJ_ABSOLUTO:
            case FMT_BINARIO_CRU:
                ok = executar_carga_absoluta(obj, aloc, res);
                res->modo = obj->formato == FMT_BINARIO_CRU
                          ? CAR_MODO_BINARIO_CRU : CAR_MODO_ABSOLUTO;
                break;
            case FMT_SICXE_REL_1:
            case FMT_SICXE_RBM_1:
                /* ObjetoLido nao guarda os nomes de R, mas os usos M
                 * permitem identificar o simbolo pendente no diagnostico. */
                if (obj->nrelocacoes > ASM_AJUSTES) {
                    ok = falhar(res, "Limite de relocacoes do modulo excedido");
                    break;
                }
                for (unsigned i = 0; i < obj->nrelocacoes; ++i) {
                    if (strcmp(obj->relocacoes[i].simbolo, "@")) {
                        ok = falhar(res, "Modulo %.6s: simbolo externo pendente: %s; "
                                    "use carregar_modulos", obj->nome,
                                    obj->relocacoes[i].simbolo);
                        break;
                    }
                }
                if (ok) ok = executar_carga_relocavel(obj, endereco_carga, aloc, res);
                res->modo = CAR_MODO_RELOCADOR;
                break;
            default:
                ok = falhar(res, "Formato de objeto nao suportado");
                break;
        }
    }
    if (ok && !*res->erro) ok = validar_resultado(res);
    else ok = 0;
    if (ok) *saida = *res;
    else falhar(saida, "%s", *res->erro ? res->erro : "Falha ao carregar o arquivo");
    free(res);
    free(aloc);
    free(obj);
    return ok;
}

int carregar_modulos(const char *const *caminhos, unsigned quantidade,
                     unsigned endereco_carga, ResultadoCarga *saida)
{
    Ligacao *ligacao;
    ResultadoCarga *res;
    unsigned base = endereco_carga == CAR_ENDERECO_AUTO ? 0 : endereco_carga;
    int ok;
    if (!saida) return 0;
    if (!caminhos || !quantidade || quantidade > CAR_MAX_SEGMENTOS ||
        quantidade > LIG_MODULOS)
        return falhar(saida, "Informe de 1 a %u modulos relocaveis", CAR_MAX_SEGMENTOS);
    if (base >= MEM_TAMANHO)
        return falhar(saida, "Endereco de carga fora da memoria de %u bytes", MEM_TAMANHO);
    for (unsigned i = 0; i < quantidade; ++i)
        if (!caminhos[i] || !*caminhos[i])
            return falhar(saida, "Caminho invalido no modulo %u", i + 1);
    ligacao = calloc(1, sizeof *ligacao);
    res = calloc(1, sizeof *res);
    if (!ligacao || !res) {
        free(ligacao);
        free(res);
        return falhar(saida, "Memoria insuficiente para ligar os modulos");
    }
    /* ligar() aloca os segmentos e constroi a TSG na passagem 1;
     * na passagem 2 copia o texto e resolve usos locais e externos.
     * A imagem resultante ja esta na base final: nao relocar novamente. */
    ok = ligar(caminhos, quantidade, base, ligacao);
    if (!ok) {
        falhar(res, "%s", *ligacao->erro ? ligacao->erro : "Falha na ligacao");
    } else if (ligacao->nmodulos != quantidade ||
               ligacao->nrelocacoes > LIG_RELOCACOES) {
        ok = falhar(res, "Contagens invalidas retornadas pelo ligador");
    } else {
        res->modo = CAR_MODO_LIGADOR_CARREGADOR;
        res->inicio = ligacao->inicio;
        res->tamanho_total = ligacao->tamanho;
        res->entrada = ligacao->entrada;
        res->nsegmentos = ligacao->nmodulos;
        memcpy(res->imagem, ligacao->imagem, sizeof res->imagem);
        memcpy(res->emitido, ligacao->emitido, sizeof res->emitido);
        for (unsigned i = 0; i < res->nsegmentos && ok; ++i) {
            const ModuloLigado *mod = &ligacao->modulos[i];
            SegmentoCarregado *seg = &res->segmentos[i];
            memcpy(seg->nome, mod->nome, sizeof seg->nome);
            seg->nome[sizeof seg->nome - 1] = '\0';
            seg->origem = mod->origem;
            seg->base = mod->base;
            seg->tamanho = mod->tamanho;
            seg->delta = mod->delta;
            if (seg->base >= MEM_TAMANHO || !seg->tamanho ||
                seg->tamanho > MEM_TAMANHO - seg->base) {
                ok = falhar(res, "Segmento %.6s ultrapassa a memoria", seg->nome);
            } else {
                memset(res->ocupado + seg->base, 1, seg->tamanho);
            }
        }
        res->nrelocacoes_total = ligacao->nrelocacoes_total;
        res->nrelocacoes = ligacao->nrelocacoes < CAR_MAX_RELOCACOES
                        ? ligacao->nrelocacoes : CAR_MAX_RELOCACOES;
        for (unsigned i = 0; i < res->nrelocacoes; ++i) {
            const RelocacaoFeita *origem = &ligacao->relocacoes[i];
            RelocacaoCarga *destino = &res->relocacoes[i];
            memcpy(destino->segmento, origem->modulo, sizeof destino->segmento);
            destino->segmento[sizeof destino->segmento - 1] = '\0';
            destino->endereco_orig = origem->endereco_orig;
            destino->endereco_final = origem->endereco_final;
            destino->nibbles = origem->nibbles;
            destino->valor_antes = origem->valor_antes;
            destino->valor_depois = origem->valor_depois;
            destino->via_mapa_bits = 0;
        }
    }
    if (ok && !*res->erro) ok = validar_resultado(res);
    else ok = 0;
    if (ok) *saida = *res;
    else falhar(saida, "%s", *res->erro ? res->erro : "Falha ao carregar os modulos");
    free(res);
    free(ligacao);
    return ok;
}
