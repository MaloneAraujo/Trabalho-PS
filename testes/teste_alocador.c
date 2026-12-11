/*
 * testes/teste_alocador.c
 * Fase 5 - Integrante 1 (Malone Mendes de Araujo):
 * Bateria unitaria isolada do alocador de memoria SIC/XE (carregamento/alocador.c).
 */
#include "carregador_interno.h"
#include <stdio.h>
#include <string.h>

static int total = 0;
static int falhas = 0;

static void verificar(int cond, const char *desc) {
    ++total;
    if (!cond) {
        fprintf(stderr, "FALHA: %s\n", desc);
        ++falhas;
    }
}

static void testar_inicializacao_e_espaco_livre(void) {
    AlocadorMemoria aloc;
    memset(&aloc, 0xA5, sizeof aloc);
    aloc_inicializar(&aloc);

    verificar(aloc.nblocos == 0u, "aloc_inicializar zera nblocos");
    verificar(aloc_espaco_livre_total(&aloc) == MEM_TAMANHO,
              "memoria inicialmente 100% livre (4096 bytes)");
    verificar(aloc_espaco_livre_total(NULL) == 0u,
              "aloc_espaco_livre_total(NULL) retorna 0");
    aloc_inicializar(NULL);
}

static void testar_reserva_fixa_e_deltas(void) {
    AlocadorMemoria aloc;
    char erro[160] = "";

    aloc_inicializar(&aloc);
    verificar(aloc_reservar_fixo(&aloc, "MAIN", 0x0100u, 0x0300u, 32u, erro, sizeof erro),
              "reserva fixa valida com delta positivo");
    verificar(aloc.nblocos == 1u, "nblocos passa para 1");
    verificar(!strcmp(aloc.blocos[0].nome, "MAIN"), "nome do segmento preservado");
    verificar(aloc.blocos[0].origem == 0x0100u && aloc.blocos[0].base == 0x0300u,
              "origem e base registradas");
    verificar(aloc.blocos[0].tamanho == 32u && aloc.blocos[0].delta == 0x0200,
              "delta positivo calculado corretamente");
    verificar(aloc_espaco_livre_total(&aloc) == MEM_TAMANHO - 32u,
              "espaco livre decrementado em 32 bytes");
    verificar(aloc.mapa_ocupacao[0x02FFu] == 0u && aloc.mapa_ocupacao[0x0300u] == 1u &&
              aloc.mapa_ocupacao[0x031Fu] == 1u && aloc.mapa_ocupacao[0x0320u] == 0u,
              "fronteiras exatas do mapa de ocupacao marcadas");

    verificar(aloc_reservar_fixo(&aloc, "ROTINA", 0x0500u, 0x0000u, 16u, erro, sizeof erro),
              "reserva fixa valida com delta negativo");
    verificar(aloc.nblocos == 2u, "nblocos passa para 2");
    verificar(aloc.blocos[1].delta == -0x0500, "delta negativo calculado corretamente");
    verificar(aloc_espaco_livre_total(&aloc) == MEM_TAMANHO - 48u,
              "espaco livre apos dois segmentos");

    verificar(aloc_reservar_fixo(&aloc, "FIM", 0x0FF0u, 0x0FF0u, 16u, erro, sizeof erro),
              "reserva no limite exato da memoria (0x0FF0..0x0FFF)");
    verificar(aloc.blocos[2].delta == 0, "delta zero quando base == origem");
    verificar(aloc_espaco_livre_total(&aloc) == MEM_TAMANHO - 64u,
              "espaco livre apos tres segmentos");
}

static void testar_erros_e_atomicidade(void) {
    AlocadorMemoria aloc, copia;
    char erro[160] = "";

    aloc_inicializar(&aloc);
    verificar(aloc_reservar_fixo(&aloc, "BASE", 0x0100u, 0x0100u, 64u, erro, sizeof erro),
              "reserva base para testes de colisao e atomicidade");

    copia = aloc;
    verificar(!aloc_reservar_fixo(NULL, "X", 0u, 0u, 10u, erro, sizeof erro),
              "rejeita alocador nulo");
    verificar(!aloc_reservar_fixo(&aloc, NULL, 0u, 0u, 10u, erro, sizeof erro),
              "rejeita nome nulo");
    verificar(!aloc_reservar_fixo(&aloc, "Z", 0u, 0x0200u, 0u, erro, sizeof erro),
              "rejeita tamanho zero");
    verificar(!aloc_reservar_fixo(&aloc, "OUT", 0u, MEM_TAMANHO, 1u, erro, sizeof erro),
              "rejeita base igual a MEM_TAMANHO");
    verificar(!aloc_reservar_fixo(&aloc, "OVER", 0u, MEM_TAMANHO - 8u, 16u, erro, sizeof erro),
              "rejeita segmento que ultrapassa 4096 bytes");
    verificar(!aloc_reservar_fixo(&aloc, "WRAP", 0u, 0xFFFFFFF0u, 0x20u, erro, sizeof erro),
              "rejeita overflow aritmetico em base + tamanho");
    verificar(!aloc_reservar_fixo(&aloc, "COL1", 0u, 0x0100u, 64u, erro, sizeof erro),
              "rejeita sobreposicao exata");
    verificar(!aloc_reservar_fixo(&aloc, "COL2", 0u, 0x00F0u, 32u, erro, sizeof erro),
              "rejeita sobreposicao no inicio do bloco existente");
    verificar(!aloc_reservar_fixo(&aloc, "COL3", 0u, 0x0130u, 32u, erro, sizeof erro),
              "rejeita sobreposicao no final do bloco existente");
    verificar(!aloc_reservar_fixo(&aloc, "COL4", 0u, 0x0080u, 256u, erro, sizeof erro),
              "rejeita bloco que envolve segmento existente");
    verificar(erro[0] != '\0', "mensagem de erro preenchida em colisao");
    verificar(memcmp(&aloc, &copia, sizeof aloc) == 0,
              "atomicidade preservada: nenhuma falha alterou o estado do alocador");
}

static void testar_alocacao_automatica_e_alinhamento(void) {
    AlocadorMemoria aloc, copia;
    unsigned base = 9999u;
    char erro[160] = "";

    aloc_inicializar(&aloc);
    /* Ocupa 0x0000..0x0009 (10 bytes). */
    verificar(aloc_reservar_fixo(&aloc, "BOOT", 0u, 0u, 10u, erro, sizeof erro),
              "reserva bloco inicial 0x0000..0x0009");

    /* Alocacao alinhada a 16 bytes deve escolher 0x0010. */
    verificar(aloc_reservar_auto(&aloc, "MOD1", 0x0100u, 20u, 16u, &base, erro, sizeof erro),
              "aloc_reservar_auto com alinhamento 16");
    verificar(base == 0x0010u, "alinhamento 16 escolhe 0x0010 apos bloco ate 0x0009");
    verificar(aloc.blocos[1].delta == (int64_t)0x0010 - (int64_t)0x0100,
              "delta da alocacao automatica correto");

    /* Proximo bloco alinhado a 16 apos 0x0010..0x0023 (20 bytes) deve ser 0x0030. */
    verificar(aloc_reservar_auto(&aloc, "MOD2", 0u, 16u, 16u, &base, erro, sizeof erro),
              "segunda aloc_reservar_auto com alinhamento 16");
    verificar(base == 0x0030u, "segundo bloco alinhado a 16 fica em 0x0030");

    /* Alinhamento 0 ou 1 aproveita a lacuna 0x000A..0x000F (6 bytes). */
    verificar(aloc_reservar_auto(&aloc, "GAP", 0u, 6u, 0u, &base, erro, sizeof erro),
              "aloc_reservar_auto sem alinhamento aproveita lacuna livre");
    verificar(base == 0x000Au, "First-Fit ocupa exatamente 0x000A..0x000F");

    /* Fragmentacao: reserva bloco no meio para impedir alocacao contigua grande. */
    aloc_inicializar(&aloc);
    verificar(aloc_reservar_fixo(&aloc, "MEIO", 0u, 2048u, 16u, erro, sizeof erro),
              "reserva barreira no meio da memoria");
    copia = aloc;
    verificar(aloc_espaco_livre_total(&aloc) == MEM_TAMANHO - 16u,
              "espaco total livre e 4080 bytes");
    verificar(!aloc_reservar_auto(&aloc, "GRANDE", 0u, 2050u, 1u, &base, erro, sizeof erro),
              "rejeita alocacao quando nao ha bloco contiguo suficiente");
    verificar(memcmp(&aloc, &copia, sizeof aloc) == 0,
              "falha por fragmentacao preserva estado do alocador");

    /* Alinhamento maior que a memoria nao pode causar loop infinito nem wrap. */
    verificar(!aloc_reservar_auto(&aloc, "BIGALN", 0u, 2049u, 0x10000u, &base, erro, sizeof erro),
              "alinhamento maior que MEM_TAMANHO termina com erro limpo");
}

static void testar_limite_segmentos_e_memoria_cheia(void) {
    AlocadorMemoria aloc;
    unsigned i, base = 0u;
    char nome[16], erro[160] = "";

    aloc_inicializar(&aloc);
    for (i = 0u; i < CAR_MAX_SEGMENTOS; ++i) {
        snprintf(nome, sizeof nome, "S%02u", i);
        verificar(aloc_reservar_auto(&aloc, nome, 0u, 16u, 16u, &base, erro, sizeof erro),
                  "alocacao dentro do limite CAR_MAX_SEGMENTOS");
        verificar(base == i * 16u, "base sequencial alinhada");
    }
    verificar(!aloc_reservar_auto(&aloc, "EXTRA", 0u, 16u, 16u, &base, erro, sizeof erro),
              "rejeita segmento alem de CAR_MAX_SEGMENTOS");
    verificar(!aloc_reservar_fixo(&aloc, "EXTRA", 0u, 0x0800u, 16u, erro, sizeof erro),
              "rejeita reserva fixa alem de CAR_MAX_SEGMENTOS");

    aloc_inicializar(&aloc);
    verificar(aloc_reservar_fixo(&aloc, "FULL", 0u, 0u, MEM_TAMANHO, erro, sizeof erro),
              "permite ocupar exatamente 4096 bytes");
    verificar(aloc_espaco_livre_total(&aloc) == 0u,
              "espaco livre igual a zero com memoria cheia");
    verificar(!aloc_reservar_auto(&aloc, "MAIS1", 0u, 1u, 1u, &base, erro, sizeof erro),
              "rejeita alocacao em memoria cheia");
}

int main(void) {
    testar_inicializacao_e_espaco_livre();
    testar_reserva_fixa_e_deltas();
    testar_erros_e_atomicidade();
    testar_alocacao_automatica_e_alinhamento();
    testar_limite_segmentos_e_memoria_cheia();

    printf("Alocador: %d verificacoes; %d falhas.\n", total, falhas);
    return falhas ? 1 : 0;
}
