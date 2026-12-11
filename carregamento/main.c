/* CLI do carregador. Nao executa instrucoes e nao cria arquivos. */
#include "carregador.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void uso(FILE *saida, const char *programa)
{
    fprintf(saida, "Uso: %s [--carga <hex>] [--detalhado] [--mapa] "
                  "<arq1> [arq2 ...]\n", programa);
}

static int ler_carga(const char *texto, unsigned *carga)
{
    const char *p = texto;
    char *fim;
    unsigned long valor;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    if (!*p) return 0;
    for (const char *digito = p; *digito; ++digito)
        if (!strchr("0123456789abcdefABCDEF", *digito)) return 0;
    errno = 0;
    valor = strtoul(p, &fim, 16);
    if (errno || *fim || valor >= MEM_TAMANHO) return 0;
    *carga = (unsigned)valor;
    return 1;
}

static const char *nome_modo(ModoCarga modo)
{
    switch (modo) {
        case CAR_MODO_ABSOLUTO: return "Carregador Absoluto";
        case CAR_MODO_RELOCADOR: return "Carregador Relocador";
        case CAR_MODO_LIGADOR_CARREGADOR: return "Carregador Ligador (duas passagens)";
        case CAR_MODO_BINARIO_CRU: return "Binario cru (absoluto)";
        default: return "Desconhecido";
    }
}

static void mostrar_detalhes(const ResultadoCarga *res)
{
    puts("Segmento  START   BASE    TAM     DELTA");
    for (unsigned i = 0; i < res->nsegmentos; ++i) {
        const SegmentoCarregado *seg = &res->segmentos[i];
        printf("%-6.6s    %06X  %06X  %06X  %" PRId64 "\n",
               seg->nome, seg->origem, seg->base, seg->tamanho, seg->delta);
    }
    puts("Relocacoes: segmento origem destino bits antes depois via");
    for (unsigned i = 0; i < res->nrelocacoes; ++i) {
        const RelocacaoCarga *rel = &res->relocacoes[i];
        printf("%-6.6s  %06X  %06X  %2u  %06X  %06X  %s\n",
               rel->segmento, rel->endereco_orig, rel->endereco_final,
               rel->nibbles * 4, rel->valor_antes, rel->valor_depois,
               rel->via_mapa_bits ? "mapa-bits" : "M");
    }
    if (res->nrelocacoes < res->nrelocacoes_total)
        printf("Historico limitado: %u de %u relocacoes exibidas.\n",
               res->nrelocacoes, res->nrelocacoes_total);
}

static void mostrar_mapa(const ResultadoCarga *res)
{
    puts("Mapa de memoria (bytes em hexadecimal; -- = endereco livre):");
    for (unsigned base = 0; base < MEM_TAMANHO; base += 16) {
        unsigned ocupados = 0;
        for (unsigned i = base; i < base + 16 && i < MEM_TAMANHO; ++i)
            ocupados += res->ocupado[i] != 0;
        if (!ocupados) continue;
        printf("%06X: ", base);
        for (unsigned i = base; i < base + 16 && i < MEM_TAMANHO; ++i) {
            if (res->ocupado[i]) printf("%02X ", res->imagem[i]);
            else printf("-- ");
        }
        putchar('\n');
    }
}

int main(int argc, char **argv)
{
    const char *arquivos[CAR_MAX_SEGMENTOS];
    unsigned quantidade = 0, carga = CAR_ENDERECO_AUTO;
    int detalhado = 0, mapa = 0, fim_opcoes = 0, carga_informada = 0;
    ResultadoCarga *res;
    int ok;
    for (int i = 1; i < argc; ++i) {
        if (!fim_opcoes && !strcmp(argv[i], "--")) {
            fim_opcoes = 1;
        } else if (!fim_opcoes && (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h"))) {
            uso(stdout, argv[0]);
            return 0;
        } else if (!fim_opcoes && !strcmp(argv[i], "--carga")) {
            if (carga_informada || i + 1 == argc || !ler_carga(argv[i + 1], &carga)) {
                fprintf(stderr, "Informe --carga uma vez, com hexadecimal entre 0000 e 0FFF.\n");
                return 2;
            }
            carga_informada = 1;
            ++i;
        } else if (!fim_opcoes && !strcmp(argv[i], "--detalhado")) {
            detalhado = 1;
        } else if (!fim_opcoes && !strcmp(argv[i], "--mapa")) {
            mapa = 1;
        } else if (!fim_opcoes && argv[i][0] == '-') {
            fprintf(stderr, "Opcao desconhecida: %s\n", argv[i]);
            uso(stderr, argv[0]);
            return 2;
        } else {
            if (!argv[i][0] || quantidade == CAR_MAX_SEGMENTOS) {
                fprintf(stderr, "Informe de 1 a %u arquivos validos.\n", CAR_MAX_SEGMENTOS);
                return 2;
            }
            arquivos[quantidade++] = argv[i];
        }
    }
    if (!quantidade) {
        uso(stderr, argv[0]);
        return 2;
    }
    res = calloc(1, sizeof *res);
    if (!res) {
        fputs("Memoria insuficiente.\n", stderr);
        return 1;
    }
    ok = quantidade == 1 ? carregar_arquivo(arquivos[0], carga, res)
                         : carregar_modulos(arquivos, quantidade, carga, res);
    if (ok) {
        printf("Modo: %s\nInicio: %06X | entrada (PC): %06X | tamanho: %u bytes\n",
               nome_modo(res->modo), res->inicio, res->entrada, res->tamanho_total);
        printf("Segmentos: %u | relocacoes aplicadas: %u\n",
               res->nsegmentos, res->nrelocacoes_total);
        if (detalhado) mostrar_detalhes(res);
        if (mapa) mostrar_mapa(res);
    } else {
        fprintf(stderr, "Erro ao carregar: %s\n", res->erro);
    }
    free(res);
    return ok ? 0 : 1;
}
