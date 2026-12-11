/*
 * Fase 5 - Testes integrados do Carregador (Yago).
 * Cobre a matriz da Secao 8 que roda so pela API em C (cenarios 1-3, 6-12).
 * Obs.: exemplo.obj da raiz e H/T/E; o binario cru do cenario 2 e gerado aqui.
 * Os cenarios 4 e 5 (saidas de ligador.exe --relocavel / --mapa-bits) e a
 * regressao 13 ficam em testes/teste_cli_carregador.ps1.
 * Executar a partir da raiz do projeto. Arquivos temporarios usam "wx".
 */
#include "carregamento/carregador.h"
#include "ligacao/ligador.h"
#include "montagem/montador.h"
#include "sicxe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned total, falhas;
#define CHECK(x,msg) do {++total;if(!(x)){++falhas;printf("FALHA linha %d: %s\n",__LINE__,msg);}}while(0)

/* Layout de exemplos/carregamento/relocavel_simples.asm (origem 0). */
enum { RS_STA = 6, RS_PTR = 13, RS_VALOR = 16, RS_ABS = 19, RS_RESULT = 22, RS_TAM = 25 };
/* Layout de principal.asm + rotina.asm ligados (mesmo do teste_ligador). */
enum { PR_RESULT = 10, PR_ABS = 25, PR_ROTINA = 31, PR_TAM = 48 };
/* soma.obj: RESULT RESW 1 em 0x1E (ver exemplos/soma.lst). */
enum { SOMA_RESULT = 0x1E };

static const char *const REL_SIMPLES = "teste_carregador_simples.tmp";
static const char *const REL_PRINCIPAL = "teste_carregador_principal.tmp";
static const char *const REL_ROTINA = "teste_carregador_rotina.tmp";
static const char *const REL_RUIM = "teste_carregador_ruim.tmp";
static const char *const BIN_CRU = "teste_carregador_cru.tmp";

typedef struct { int simples, principal, rotina, ruim, cru; } Criados;

static unsigned word(const uint8_t *p) { return ((unsigned)p[0]<<16)|((unsigned)p[1]<<8)|p[2]; }

static int montar_rel(const char *fonte, const char *saida, Montagem *m) {
    FILE *f = fopen(fonte, "r"); int ok;
    if (!f) return 0;
    ok = montar_relocavel(f, m); fclose(f);
    if (!ok) { printf("%s: %s\n", fonte, m->erro); return 0; }
    f = fopen(saida, "wx");
    if (!f) return 0;
    ok = escrever_objeto(f, m); if (fclose(f)) ok = 0;
    return ok;
}

static int salvar(const char *path, const char *s) {
    FILE *f = fopen(path, "wx"); int ok;
    if (!f) return 0;
    ok = fputs(s, f) >= 0; if (fclose(f)) ok = 0;
    return ok;
}

/* Entrega a imagem a maquina e executa ate SIM_FIM. Retorna o ultimo status. */
static int executar(Maquina *maq, const ResultadoCarga *r) {
    char msg[320]; int st = SIM_OK;
    if (sim_carregar_imagem(maq, r->imagem, MEM_TAMANHO, r->entrada, msg, sizeof msg)) {
        printf("sim_carregar_imagem: %s\n", msg); return SIM_ERRO;
    }
    for (unsigned i = 0; i < 500 && st == SIM_OK; ++i) st = sim_passo(maq, msg, sizeof msg);
    return st;
}

/* Binario cru: LDA #5 / ADD #3 / J * a partir de 0000 (tem bytes nulos). */
static int salvar_binario(const char *path) {
    static const uint8_t prog[] = {0x01, 0x00, 0x05, 0x19, 0x00, 0x03, 0x3F, 0x2F, 0xFD};
    FILE *f = fopen(path, "wbx"); int ok;
    if (!f) return 0;
    ok = fwrite(prog, 1, sizeof prog, f) == sizeof prog; if (fclose(f)) ok = 0;
    return ok;
}

/* Cenarios 1 e 2: Carregador Absoluto (H/T/E) e binario cru (retrocompatibilidade). */
static void absolutos(ResultadoCarga *r, Maquina *maq, Criados *c) {
    static uint8_t referencia[MEM_TAMANHO]; char erro[320];
    const char *objs[] = {"exemplos/soma.obj", "exemplos/enderecamento.obj", "exemplo.obj"};
    for (unsigned i = 0; i < 3; ++i) {
        memset(r, 0, sizeof *r);
        CHECK(carregar_arquivo(objs[i], 0, r) && !*r->erro, objs[i]);
        if (*r->erro) { printf("%s\n", r->erro); continue; }
        CHECK(r->modo == CAR_MODO_ABSOLUTO, "modo absoluto detectado");
        CHECK(!sim_carregar(maq, objs[i], erro, sizeof erro), "carregador legado aceita o mesmo arquivo");
        memcpy(referencia, maq->mem, MEM_TAMANHO);
        CHECK(!memcmp(referencia, r->imagem, MEM_TAMANHO), "imagem identica ao carregador legado");
        CHECK(r->entrada == maq->PC, "entrada igual ao legado");
        CHECK(r->nsegmentos >= 1 && r->segmentos[0].delta == 0, "absoluto registra segmento com delta 0");
        if (i < 2) CHECK(executar(maq, r) == SIM_FIM, "absoluto executa ate o fim");
    }
    c->cru = salvar_binario(BIN_CRU);
    CHECK(c->cru, "cria binario cru");
    if (c->cru) {
        memset(r, 0, sizeof *r);
        CHECK(carregar_arquivo(BIN_CRU, 0, r) && r->modo == CAR_MODO_BINARIO_CRU, "binario cru detectado");
        CHECK(!sim_carregar(maq, BIN_CRU, erro, sizeof erro) && !memcmp(maq->mem, r->imagem, MEM_TAMANHO), "binario cru igual ao legado");
        CHECK(r->entrada == 0 && executar(maq, r) == SIM_FIM && maq->A == 8, "binario cru executa");
        remove(BIN_CRU); c->cru = 0;
    }
    memset(r, 0, sizeof *r);
    if (carregar_arquivo("exemplos/soma.obj", 0, r)) {
        CHECK(!r->emitido[SOMA_RESULT] && word(r->imagem + SOMA_RESULT) == 0, "RESW fica zerada e sem texto");
        CHECK(r->ocupado[SOMA_RESULT], "RESW pertence ao segmento alocado");
        CHECK(executar(maq, r) == SIM_FIM && maq->A == 8, "soma.obj termina com A=000008");
    }
}

/* Cenarios 3, 7 e 8: Carregador Relocador por registros M. */
static void relocador(ResultadoCarga *r, Maquina *maq) {
    static uint8_t base0[RS_TAM]; unsigned bases[] = {0x0000, 0x0200, 0x0500};
    for (unsigned i = 0; i < 3; ++i) {
        unsigned b = bases[i];
        memset(r, 0, sizeof *r);
        CHECK(carregar_arquivo(REL_SIMPLES, b, r) && !*r->erro, "relocavel_simples carregado");
        if (*r->erro) { printf("%s\n", r->erro); continue; }
        CHECK(r->modo == CAR_MODO_RELOCADOR, "modo relocador");
        CHECK(r->inicio == b && r->entrada == b && r->tamanho_total == RS_TAM, "base, entrada e tamanho");
        CHECK(r->nsegmentos == 1 && r->segmentos[0].base == b && r->segmentos[0].delta == (int64_t)b, "delta = base - origem");
        CHECK(r->nrelocacoes == 2, "dois campos relocados (formato 4 e WORD)");
        CHECK((word(r->imagem + b + RS_STA + 1) & 0xFFFFFu) == b + RS_RESULT, "+STA (20 bits) recebe delta");
        CHECK(r->imagem[b + RS_STA] == 0x0F && (r->imagem[b + RS_STA + 1] & 0xF0) == 0x10, "opcode e flags nixbpe preservados");
        CHECK(word(r->imagem + b + RS_PTR) == b + RS_VALOR, "WORD relativa (24 bits) recebe delta");
        CHECK(word(r->imagem + b + RS_ABS) == 3, "EQU absoluto nao recebe delta");
        CHECK(!r->emitido[b + RS_RESULT] && r->ocupado[b + RS_RESULT], "RESW zerada e reservada");
        if (i == 0) memcpy(base0, r->imagem, RS_TAM);
        else CHECK(!memcmp(base0, r->imagem + b, 6), "LDA @PTR e ADD # (PC-relativo/imediato) intactos");
        CHECK(executar(maq, r) == SIM_FIM && maq->A == 8, "mesmo resultado A=000008 em qualquer base");
        CHECK(maq->PC == b + 10 && word(maq->mem + b + RS_RESULT) == 8, "PC final e RESULT relocados");
    }
    memset(r, 0, sizeof *r);
    CHECK(carregar_arquivo(REL_SIMPLES, CAR_ENDERECO_AUTO, r) && !*r->erro, "alocacao automatica");
    if (!*r->erro) {
        unsigned b = r->segmentos[0].base;
        CHECK(b % 16 == 0 && b + RS_TAM <= MEM_TAMANHO, "primeiro bloco livre alinhado");
        CHECK(executar(maq, r) == SIM_FIM && maq->A == 8, "executa na base escolhida pelo alocador");
    }
}

/* Cenario 6: Carregador Ligador em duas passagens (sem .obj intermediario). */
static void ligador_carregador(ResultadoCarga *r, Ligacao *l, Maquina *maq) {
    const char *mods[] = {REL_PRINCIPAL, REL_ROTINA}; const unsigned b = 0x400;
    memset(r, 0, sizeof *r);
    CHECK(carregar_modulos(mods, 2, b, r) && !*r->erro, "carrega principal + rotina");
    if (*r->erro) { printf("%s\n", r->erro); return; }
    CHECK(r->modo == CAR_MODO_LIGADOR_CARREGADOR, "modo ligador-carregador");
    CHECK(r->nsegmentos == 2 && r->segmentos[0].base == b && r->segmentos[1].base == b + PR_ROTINA, "TSG e bases dos dois segmentos");
    CHECK(r->entrada == b && r->tamanho_total == PR_TAM, "entrada e tamanho total");
    CHECK((word(r->imagem + b + 1) & 0xFFFFFu) == b + PR_ROTINA, "+JSUB externo resolvido");
    CHECK(word(r->imagem + b + PR_ABS) == 7, "ABS WORD CONST = 7");
    CHECK(ligar(mods, 2, b, l) && !memcmp(l->imagem, r->imagem, MEM_TAMANHO), "imagem igual a do ligador-relocador");
    CHECK(executar(maq, r) == SIM_FIM && maq->A == 8, "A=000008");
    CHECK(word(maq->mem + b + PR_RESULT) == 8, "RESULT=8");
}

/* Cenarios 9-12: erros claros e estado da maquina preservado. */
static void erros(ResultadoCarga *r, Maquina *maq, Criados *c) {
    static uint8_t antes[MEM_TAMANHO]; uint32_t pc, a;
    char erro[320];
    CHECK(!sim_carregar(maq, "exemplos/soma.obj", erro, sizeof erro), "estado inicial conhecido");
    memcpy(antes, maq->mem, MEM_TAMANHO); pc = maq->PC; a = maq->A;

    memset(r, 0, sizeof *r);
    CHECK(!carregar_arquivo(REL_SIMPLES, MEM_TAMANHO - 10, r) && *r->erro, "9: carga alem de 4096 bytes rejeitada");
    memset(r, 0, sizeof *r);
    c->ruim = salvar(REL_RUIM, "SICXE-REL-1\nHGRANDE000000000F00\nT0000000300000\nE000000\n");
    if (c->ruim) {
        CHECK(!carregar_arquivo(REL_RUIM, 0x200, r) && *r->erro, "9: segmento de 3840 bytes nao cabe em 0200");
        remove(REL_RUIM); c->ruim = 0;
    }

    memset(r, 0, sizeof *r);
    CHECK(!carregar_arquivo(REL_PRINCIPAL, 0x100, r) && strstr(r->erro, "ROTINA"), "10: externo pendente apontado");

    memset(r, 0, sizeof *r);
    c->ruim = salvar(REL_RUIM, "SICXE-REL-1\nHP     000000000003\nT00000003FFFFFF\nM^000001^03^+^@\nE000000\n");
    if (c->ruim) {
        CHECK(!carregar_arquivo(REL_RUIM, 0x010, r) && *r->erro, "11: overflow em campo de 12 bits");
        CHECK(strstr(r->erro, "000001") || strstr(r->erro, "000011") || strstr(r->erro, "P"), "11: erro informa modulo/endereco");
        remove(REL_RUIM); c->ruim = 0;
    }

    {
        const char *corrompidos[] = {"testes/objeto_invalido.obj", "testes/sem_registro_e.obj"};
        for (unsigned i = 0; i < 2; ++i) {
            memset(r, 0, sizeof *r);
            CHECK(!carregar_arquivo(corrompidos[i], 0, r) && strstr(r->erro, "linha"), "12: objeto corrompido com numero da linha");
            CHECK(sim_carregar(maq, corrompidos[i], erro, sizeof erro), "12: simulador tambem rejeita");
        }
    }
    CHECK(!memcmp(antes, maq->mem, MEM_TAMANHO) && maq->PC == pc && maq->A == a, "9-12: memoria e registradores preservados");
}

int main(void) {
    ResultadoCarga *r = calloc(1, sizeof *r); Ligacao *l = calloc(1, sizeof *l);
    Montagem *m = calloc(1, sizeof *m); Maquina *maq = sim_criar();
    Criados c = {0, 0, 0, 0, 0};
    CHECK(r && l && m && maq, "alocacao");
    if (r && l && m && maq) {
        c.simples = montar_rel("exemplos/carregamento/relocavel_simples.asm", REL_SIMPLES, m);
        CHECK(c.simples && m->najustes == 2 && m->nexternos == 0, "monta relocavel_simples.rel");
        c.principal = montar_rel("exemplos/ligacao/principal.asm", REL_PRINCIPAL, m);
        c.rotina = montar_rel("exemplos/ligacao/rotina.asm", REL_ROTINA, m);
        CHECK(c.principal && c.rotina, "monta principal.rel e rotina.rel");
        absolutos(r, maq, &c);
        if (c.simples) relocador(r, maq);
        if (c.principal && c.rotina) { ligador_carregador(r, l, maq); erros(r, maq, &c); }
    }
    if (c.simples) remove(REL_SIMPLES);
    if (c.principal) remove(REL_PRINCIPAL);
    if (c.rotina) remove(REL_ROTINA);
    if (c.ruim) remove(REL_RUIM);
    if (c.cru) remove(BIN_CRU);
    free(r); free(l); free(m); if (maq) sim_destruir(maq);
    printf("Carregador: %u verificacoes; %u falhas.\n", total, falhas);
    return falhas ? 1 : 0;
}
