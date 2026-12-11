#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sicxe.h"
#include "carregamento/carregador.h"

static void uso(FILE *saida, const char *programa)
{
    fprintf(saida, "Uso: %s [programa.obj] [limite_de_passos]\n"
                  "     %s [--carga <hex>] [--limite <passos>] <arq1> [arq2 ...]\n",
            programa, programa);
}

static int ler_limite(const char *texto, unsigned long *limite)
{
    char *fim;
    unsigned long valor;
    const char *p = texto[0] == '+' ? texto + 1 : texto;
    if (!*p) return 0;
    for (; *p; ++p) if (*p < '0' || *p > '9') return 0;
    errno = 0;
    valor = strtoul(texto, &fim, 10);
    if (errno || *fim || !valor) return 0;
    *limite = valor;
    return 1;
}

static int ler_carga(const char *texto, unsigned *carga)
{
    const char *p = texto;
    char *fim;
    unsigned long valor;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    if (!*p) return 0;
    for (const char *d = p; *d; ++d)
        if (!strchr("0123456789abcdefABCDEF", *d)) return 0;
    errno = 0;
    valor = strtoul(p, &fim, 16);
    if (errno || *fim || valor >= MEM_TAMANHO) return 0;
    *carga = (unsigned)valor;
    return 1;
}

int main(int argc, char **argv)
{
    /* Uma posicao extra permite reconhecer o limite legado apos 32 modulos. */
    const char *arquivos[CAR_MAX_SEGMENTOS + 1];
    unsigned quantidade = 0, carga = CAR_ENDERECO_AUTO;
    unsigned long limite = 10000;
    int fim_opcoes = 0, carga_informada = 0, limite_informado = 0;
    Maquina *m;
    char texto[320];
    int resultado = 2, carga_resultado;
    for (int i = 1; i < argc; ++i) {
        if (!fim_opcoes && !strcmp(argv[i], "--")) {
            fim_opcoes = 1;
        } else if (!fim_opcoes && (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h"))) {
            uso(stdout, argv[0]);
            return 0;
        } else if (!fim_opcoes && !strcmp(argv[i], "--carga")) {
            if (carga_informada || i + 1 == argc || !ler_carga(argv[i + 1], &carga)) {
                fputs("Informe --carga uma vez, com hexadecimal entre 0000 e 0FFF.\n", stderr);
                return 2;
            }
            carga_informada = 1;
            ++i;
        } else if (!fim_opcoes && !strcmp(argv[i], "--limite")) {
            if (limite_informado || i + 1 == argc || !ler_limite(argv[i + 1], &limite)) {
                fputs("O limite deve ser um inteiro positivo, informado uma vez.\n", stderr);
                return 2;
            }
            limite_informado = 1;
            ++i;
        } else if (!fim_opcoes && argv[i][0] == '-') {
            fprintf(stderr, "Opcao desconhecida: %s\n", argv[i]);
            uso(stderr, argv[0]);
            return 2;
        } else {
            if (!argv[i][0] || quantidade == CAR_MAX_SEGMENTOS + 1) {
                uso(stderr, argv[0]);
                return 2;
            }
            arquivos[quantidade++] = argv[i];
        }
    }
    /* O uso legado continua sendo arquivo + limite decimal. Para um modulo
     * cujo nome seja so numerico, use --limite explicitamente ou ./nome. */
    if (quantidade > 1 && !limite_informado && !fim_opcoes) {
        const char *ultimo = arquivos[quantidade - 1];
        if (strspn(ultimo, "+0123456789") == strlen(ultimo)) {
            if (!ler_limite(ultimo, &limite)) {
                fputs("O limite deve ser um inteiro positivo.\n", stderr);
                return 2;
            }
            --quantidade;
        }
    }
    if (quantidade > CAR_MAX_SEGMENTOS) {
        fprintf(stderr, "Limite de %u modulos por carga.\n", CAR_MAX_SEGMENTOS);
        return 2;
    }
    if (!quantidade) arquivos[quantidade++] = "exemplo.obj";
    m = sim_criar();
    if (!m) {
        fputs("Memoria insuficiente.\n", stderr);
        return 1;
    }
    carga_resultado = quantidade == 1
        ? sim_carregar_em(m, arquivos[0], carga, texto, sizeof texto)
        : sim_carregar_modulos(m, arquivos, quantidade, carga, texto, sizeof texto);
    if (carga_resultado != 0) {
        fprintf(stderr, "Erro ao carregar: %s\n", texto);
        sim_destruir(m);
        return 1;
    }
    printf("Programa: %s | memoria: %zu bytes | entrada: %06X\n",
           arquivos[0], m->mem_tam, (unsigned)m->PC);
    if (quantidade > 1) printf("Modulos ligados diretamente na memoria: %u\n", quantidade);
    for (unsigned long passo = 0; passo < limite; ++passo) {
        int r = sim_passo(m, texto, sizeof texto);
        printf("%lu  %s\n", passo + 1, texto);
        if (r != SIM_OK) {
            resultado = r == SIM_FIM ? 0 : 1;
            break;
        }
    }
    printf("A=%06X X=%06X L=%06X B=%06X S=%06X T=%06X PC=%06X SW=%06X\n",
           (unsigned)m->A, (unsigned)m->X, (unsigned)m->L, (unsigned)m->B,
           (unsigned)m->S, (unsigned)m->T, (unsigned)m->PC, (unsigned)m->SW);
    if (resultado == 2) fputs("Limite de passos atingido; execucao interrompida.\n", stderr);
    sim_destruir(m);
    return resultado;
}
