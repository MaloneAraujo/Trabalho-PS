/* Fase 5 - Joao Victor: testes dos executores de carga.
 * Integrado (quando os colegas publicarem os contratos e dependencias):
 * gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -I. -Icarregamento
 *   testes/teste_carga_modos.c carregamento/carregador_absoluto.c
 *   carregamento/carregador_relocador.c carregamento/alocador.c
 *   carregamento/relocador.c -o teste_carga_modos.exe
 *
 * -DTESTE_CARGA_ISOLADO habilita substitutos de alocador/motor abaixo.
 * Nesse modo NAO ligar alocador.c/relocador.c. Os testes verificam os
 * executores e sua delegacao; nao comprovam a implementacao dos colegas. */
#include "carregamento/carregador_interno.h"
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned total, falhas;
#define CHECK(cond, msg) do { ++total; if (!(cond)) { ++falhas; \
    printf("FALHA linha %d: %s\n", __LINE__, (msg)); } } while (0)

#ifdef TESTE_CARGA_ISOLADO
/* Substitutos de teste: deliberadamente nao sao modulos de producao. */
static int falha_alocador, falha_motor, base_auto_invalida;
static unsigned chamadas_motor;
void aloc_inicializar(AlocadorMemoria *a) { memset(a, 0, sizeof *a); }
int aloc_reservar_fixo(AlocadorMemoria *a, const char *nome, unsigned origem,
                       unsigned base, unsigned n, char *erro, size_t tam) {
    unsigned i;
    SegmentoCarregado *s;
    if (!n || base >= MEM_TAMANHO || n > MEM_TAMANHO - base || a->nblocos >= CAR_MAX_SEGMENTOS) {
        snprintf(erro, tam, "Reserva invalida (substituto de teste)."); return 0;
    }
    for (i = 0; i < n; ++i) if (a->mapa_ocupacao[base+i]) {
        snprintf(erro, tam, "Colisao de segmentos."); return 0;
    }
    memset(a->mapa_ocupacao + base, 1, n);
    s = &a->blocos[a->nblocos++];
    memset(s, 0, sizeof *s); snprintf(s->nome, sizeof s->nome, "%s", nome);
    s->origem = origem; s->base = base; s->tamanho = n; s->delta = (int64_t)base-origem;
    if (falha_alocador) { snprintf(erro, tam, "Falha injetada apos reserva."); return 0; }
    return 1;
}
int aloc_reservar_auto(AlocadorMemoria *a, const char *nome, unsigned origem,
                       unsigned n, unsigned alinhamento, unsigned *base, char *erro, size_t tam) {
    unsigned p, i;
    if (!alinhamento) return 0;
    for (p = 0; p < MEM_TAMANHO && n <= MEM_TAMANHO-p; ++p) {
        if (p % alinhamento) continue;
        for (i = 0; i < n && !a->mapa_ocupacao[p+i]; ++i) {}
        if (i == n) {
            int ok = aloc_reservar_fixo(a, nome, origem, p, n, erro, tam);
            if (ok) *base = base_auto_invalida ? MEM_TAMANHO : p;
            return ok;
        }
    }
    snprintf(erro, tam, "Sem espaco livre."); return 0;
}
int reloc_aplicar_modulo(const ObjetoLido *obj, unsigned base,
                         uint8_t imagem[MEM_TAMANHO], ResultadoCarga *res) {
    unsigned i, j;
    ++chamadas_motor;
    if (falha_motor) {
        imagem[base] ^= 0xFF; ++res->nrelocacoes;
        snprintf(res->erro, sizeof res->erro, "Falha injetada no motor."); return 0;
    }
    /* Modelo minimo para os campos @ dos casos abaixo, sem parser nem TSG. */
    for (i = 0; i < obj->nrelocacoes; ++i) {
        const EntradaRelocacao *r = &obj->relocacoes[i];
        unsigned bytes = (r->nibbles+1)/2, addr = base+r->endereco_rel, campo = 0;
        unsigned mask = (1u << (4*r->nibbles))-1u, antes;
        int64_t v;
        if (strcmp(r->simbolo, "@")) {
            snprintf(res->erro, sizeof res->erro, "Simbolo externo nao resolvido."); return 0;
        }
        for (j = 0; j < bytes; ++j) campo = (campo << 8) | imagem[addr+j];
        antes = campo & mask;
        v = antes + r->sinal * ((int64_t)base-obj->origem);
        if (r->nibbles != 6 && (v < 0 || v > mask)) {
            snprintf(res->erro, sizeof res->erro, "Overflow no campo de endereco."); return 0;
        }
        campo = (campo & ~mask) | ((unsigned)v & mask);
        for (j = bytes; j > 0; --j) { imagem[addr+j-1] = (uint8_t)campo; campo >>= 8; }
        if (res->nrelocacoes < CAR_MAX_RELOCACOES) {
            RelocacaoCarga *hist = &res->relocacoes[res->nrelocacoes++];
            memset(hist, 0, sizeof *hist); memcpy(hist->segmento, obj->nome, sizeof hist->segmento);
            hist->endereco_orig = obj->origem+r->endereco_rel; hist->endereco_final = addr;
            hist->nibbles = r->nibbles; hist->valor_antes = antes; hist->valor_depois = (unsigned)v & mask;
            hist->via_mapa_bits = r->via_mapa_bits;
        }
        ++res->nrelocacoes_total;
    }
    return 1;
}
#endif

typedef struct {
    ObjetoLido obj, original;
    AlocadorMemoria aloc, aloc_antes;
    ResultadoCarga res, antes;
} ContextoTeste;

static unsigned palavra(const uint8_t *p) { return ((unsigned)p[0]<<16) | ((unsigned)p[1]<<8) | p[2]; }
static void word(uint8_t *p, unsigned valor) {
    p[0] = (uint8_t)(valor>>16); p[1] = (uint8_t)(valor>>8); p[2] = (uint8_t)valor;
}
static void absoluto(ObjetoLido *o, unsigned origem) {
    memset(o, 0, sizeof *o); o->formato = FMT_OBJ_ABSOLUTO;
    strcpy(o->nome, "ABS"); o->origem = o->entrada = origem; o->tamanho = 9;
    o->texto[origem] = 0x01; o->texto[origem+2] = 5; /* LDA #5 */
    o->texto[origem+3] = 0x3F; o->texto[origem+4] = 0x2F; o->texto[origem+5] = 0xFD;
    memset(o->emitido+origem, 1, 6); /* ultimos 3 bytes: RESW */
}
static void relocavel(ObjetoLido *o) {
    unsigned origem = 0x100;
    memset(o, 0, sizeof *o); o->formato = FMT_SICXE_REL_1;
    strcpy(o->nome, "REL"); o->origem = o->entrada = origem; o->tamanho = 16;
    o->texto[origem] = 0x03; o->texto[origem+1] = 0x10;
    o->texto[origem+2] = 1; o->texto[origem+3] = 12; /* +LDA origem+12 */
    o->texto[origem+4] = 0x3F; o->texto[origem+5] = 0x2F; o->texto[origem+6] = 0xFD;
    word(o->texto+origem+7, origem+12); word(o->texto+origem+12, 5);
    memset(o->emitido+origem, 1, 10); memset(o->emitido+origem+12, 1, 3);
    o->nrelocacoes = 2;
    o->relocacoes[0].endereco_rel = 1; o->relocacoes[0].nibbles = 5;
    o->relocacoes[1].endereco_rel = 7; o->relocacoes[1].nibbles = 6;
    for (unsigned i = 0; i < 2; ++i) { o->relocacoes[i].sinal = 1; strcpy(o->relocacoes[i].simbolo, "@"); }
}
static void iniciar(ContextoTeste *c, int rel) {
    memset(c, 0, sizeof *c);
    aloc_inicializar(&c->aloc);
    memset(c->res.imagem, 0xCC, sizeof c->res.imagem); /* reservas precisam ser zeradas */
    if (rel) relocavel(&c->obj); else absoluto(&c->obj, 0x100);
}
static void guardar(ContextoTeste *c) { c->antes = c->res; c->aloc_antes = c->aloc; }
static void preservou(ContextoTeste *c, int ok, const char *nome) {
    CHECK(!ok, nome);
    CHECK(c->res.erro[0] != 0, "erro legivel");
    CHECK(!memcmp(&c->aloc, &c->aloc_antes, sizeof c->aloc), "falha preserva alocador");
    CHECK(!memcmp(&c->res, &c->antes, offsetof(ResultadoCarga, erro)), "falha preserva imagem e metadados");
}
static void falha_abs(ContextoTeste *c, const char *msg) {
    guardar(c); preservou(c, executar_carga_absoluta(&c->obj, &c->aloc, &c->res), msg);
}
static void falha_rel(ContextoTeste *c, unsigned base, const char *msg) {
    guardar(c); preservou(c, executar_carga_relocavel(&c->obj, base, &c->aloc, &c->res), msg);
}

static void verificar_absoluto(ContextoTeste *c) {
    iniciar(c, 0); c->original = c->obj;
    CHECK(executar_carga_absoluta(&c->obj, &c->aloc, &c->res), "carga absoluta valida");
    CHECK(c->res.modo == CAR_MODO_ABSOLUTO && c->res.entrada == 0x100, "modo absoluto e PC original");
    CHECK(!memcmp(c->res.imagem+0x100, c->obj.texto+0x100, 6), "texto absoluto fiel");
    CHECK(c->res.imagem[0x106] == 0 && c->res.imagem[0x108] == 0, "RESW zerada mesmo em imagem suja");
    CHECK(c->res.ocupado[0x108] && !c->res.emitido[0x108], "reserva alocada sem byte emitido");
    CHECK(c->res.imagem[0xFF] == 0xCC && c->res.imagem[0x109] == 0xCC, "bytes vizinhos preservados");
    CHECK(c->res.nsegmentos == 1 && c->res.inicio == 0x100 && c->res.tamanho_total == 9, "resumo absoluto");
    CHECK(c->res.segmentos[0].base == 0x100 && c->res.segmentos[0].delta == 0, "segmento absoluto sem delta");
    CHECK(!memcmp(&c->obj, &c->original, sizeof c->obj), "carga absoluta nao altera objeto");
    falha_abs(c, "colisao com segmento ja carregado");
    absoluto(&c->obj, 0x20);
    CHECK(executar_carga_absoluta(&c->obj, &c->aloc, &c->res), "adiciona outro segmento");
    CHECK(c->res.nsegmentos == 2 && c->res.inicio == 0x20 && c->res.tamanho_total == 18, "acumula segmentos e total");
    CHECK(c->res.imagem[0x102] == 5, "segundo segmento preserva primeiro");
    iniciar(c, 0); absoluto(&c->obj, 0); c->obj.formato = FMT_BINARIO_CRU;
    CHECK(executar_carga_absoluta(&c->obj, &c->aloc, &c->res), "binario cru legado");
    CHECK(c->res.modo == CAR_MODO_BINARIO_CRU && c->res.entrada == 0, "modo e PC do binario");
    iniciar(c, 0); absoluto(&c->obj, MEM_TAMANHO-9);
    CHECK(executar_carga_absoluta(&c->obj, &c->aloc, &c->res) && c->res.ocupado[MEM_TAMANHO-1], "ultimo byte da memoria permitido");

    iniciar(c, 0); c->obj.formato = FMT_SICXE_REL_1; falha_abs(c, "absoluto rejeita .rel");
    iniciar(c, 0); c->obj.tamanho = 0; falha_abs(c, "segmento vazio");
    iniciar(c, 0); c->obj.tamanho = UINT_MAX; falha_abs(c, "tamanho enorme nao transborda");
    iniciar(c, 0); c->obj.origem = UINT_MAX; falha_abs(c, "origem enorme nao indexa vetor");
    iniciar(c, 0); c->obj.entrada = UINT_MAX; falha_abs(c, "entrada fora da memoria");
    iniciar(c, 0); c->obj.entrada += 6; falha_abs(c, "entrada em reserva");
    iniciar(c, 0); c->obj.emitido[0] = 1; falha_abs(c, "texto fora do segmento");
    iniciar(c, 0); c->obj.nexternos = 1; falha_abs(c, "externo em objeto absoluto");
    iniciar(c, 0); c->obj.nrelocacoes = 1; falha_abs(c, "ajuste em objeto absoluto");
    iniciar(c, 0); c->res.nsegmentos = CAR_MAX_SEGMENTOS; falha_abs(c, "limite do resultado");
    iniciar(c, 0); c->aloc.nblocos = CAR_MAX_SEGMENTOS; falha_abs(c, "limite do alocador");
    iniciar(c, 0); c->res.tamanho_total = MEM_TAMANHO; falha_abs(c, "total invalido");
    iniciar(c, 0); memset(c->obj.nome, 'X', sizeof c->obj.nome); falha_abs(c, "nome nao terminado");
}

static void verificar_relocavel(ContextoTeste *c) {
    const unsigned bases[] = {0, 0x200, 0x500};
    for (unsigned k = 0; k < sizeof bases/sizeof *bases; ++k) {
        unsigned b = bases[k];
        iniciar(c, 1); c->original = c->obj;
        CHECK(executar_carga_relocavel(&c->obj, b, &c->aloc, &c->res), "carga relocavel em tres bases");
        CHECK(c->res.entrada == b && c->res.inicio == b && c->res.modo == CAR_MODO_RELOCADOR, "entrada e modo relocados");
        CHECK(c->res.segmentos[0].delta == (int64_t)b-0x100, "delta positivo ou negativo");
        CHECK(c->res.segmentos[0].origem == 0x100 && c->res.segmentos[0].base == b, "origem e base registradas");
        CHECK((palavra(c->res.imagem+b+1) & 0xFFFFF) == b+12, "campo de 20 bits ajustado pelo motor");
        CHECK(c->res.imagem[b] == 0x03 && (c->res.imagem[b+1] & 0xF0) == 0x10, "opcode e flags preservados");
        CHECK(palavra(c->res.imagem+b+7) == b+12, "WORD relativa de 24 bits");
        CHECK(palavra(c->res.imagem+b+12) == 5 && palavra(c->res.imagem+b+4) == 0x3F2FFD, "constante e PC relativo intactos");
        CHECK(!c->res.imagem[b+10] && !c->res.emitido[b+10] && c->res.ocupado[b+10], "reserva relocada zerada");
        CHECK(c->res.nrelocacoes_total == 2 && c->res.nrelocacoes == 2, "historico do motor preservado");
        CHECK(!memcmp(&c->obj, &c->original, sizeof c->obj), "objeto relocavel imutavel");
    }
    iniciar(c, 1); c->obj.entrada += 4;
    CHECK(executar_carga_relocavel(&c->obj, 0x300, &c->aloc, &c->res) && c->res.entrada == 0x304, "PC inclui offset da entrada");
    iniciar(c, 1); c->obj.formato = FMT_SICXE_RBM_1;
    for (unsigned i = 0; i < 2; ++i) c->obj.relocacoes[i].via_mapa_bits = 1;
    CHECK(executar_carga_relocavel(&c->obj, 0x200, &c->aloc, &c->res), "recebe mapa de bits ja decodificado");
    CHECK(c->res.relocacoes[0].via_mapa_bits == 1, "mantem origem do ajuste no historico");
    iniciar(c, 1); c->obj.nrelocacoes = 1; c->obj.relocacoes[0].nibbles = 3;
    c->obj.texto[0x101] = 0x81; c->obj.texto[0x102] = 0x0C;
    CHECK(executar_carga_relocavel(&c->obj, 0x200, &c->aloc, &c->res), "delega campo de 12 bits");
    CHECK(c->res.imagem[0x201] == 0x82 && c->res.imagem[0x202] == 0x0C, "preserva flags no campo de 12 bits");
    iniciar(c, 0); absoluto(&c->obj, 0);
    CHECK(executar_carga_absoluta(&c->obj, &c->aloc, &c->res), "prepara ocupacao para carga automatica");
    relocavel(&c->obj);
    CHECK(executar_carga_relocavel(&c->obj, CAR_ENDERECO_AUTO, &c->aloc, &c->res), "alocacao automatica sem colisao");
    CHECK(c->res.nsegmentos == 2 && c->res.segmentos[1].base >= 9 && c->res.tamanho_total == 25, "auto preserva segmento anterior");
    CHECK(c->res.imagem[2] == 5, "auto nao altera segmento absoluto anterior");

    iniciar(c, 1); c->obj.nexternos = 1; falha_rel(c, 0, "externo pendente");
    iniciar(c, 1); c->obj.formato = FMT_OBJ_ABSOLUTO; falha_rel(c, 0, "relocador rejeita absoluto");
    iniciar(c, 1); falha_rel(c, MEM_TAMANHO-1, "base nao comporta segmento");
    iniciar(c, 1); falha_rel(c, MEM_TAMANHO, "base fora da memoria");
    iniciar(c, 1); c->obj.tamanho = UINT_MAX; falha_rel(c, 0, "tamanho relocavel enorme");
    iniciar(c, 1); c->obj.origem = UINT_MAX; falha_rel(c, 0, "origem relocavel enorme");
    iniciar(c, 1); c->obj.entrada = UINT_MAX; falha_rel(c, 0, "entrada relocavel enorme");
    iniciar(c, 1); c->obj.entrada += 10; falha_rel(c, 0, "entrada relocavel em reserva");
    iniciar(c, 1); c->obj.emitido[0] = 1; falha_rel(c, 0, "texto relocavel fora do segmento");
    iniciar(c, 1); c->obj.nrelocacoes = ASM_AJUSTES+1; falha_rel(c, 0, "limite dos ajustes");
    iniciar(c, 1); c->res.nrelocacoes = CAR_MAX_RELOCACOES+1; falha_rel(c, 0, "historico invalido");
    iniciar(c, 1); c->res.nsegmentos = CAR_MAX_SEGMENTOS; falha_rel(c, 0, "limite dos segmentos relocaveis");
    iniciar(c, 1); memset(c->obj.nome, 'X', sizeof c->obj.nome); falha_rel(c, 0, "nome relocavel nao terminado");
    iniciar(c, 1); strcpy(c->obj.relocacoes[0].simbolo, "EXT"); falha_rel(c, 0, "motor rejeita ajuste externo");
    iniciar(c, 1); c->obj.nrelocacoes = 1; c->obj.relocacoes[0].nibbles = 3;
    c->obj.texto[0x101] = 0x0F; c->obj.texto[0x102] = 0xFF;
    falha_rel(c, 0x200, "overflow de 12 bits desfaz reserva e copia");
    iniciar(c, 1); memset(c->aloc.mapa_ocupacao, 1, sizeof c->aloc.mapa_ocupacao);
    falha_rel(c, CAR_ENDERECO_AUTO, "falta de espaco automatico");
}

int main(void) {
    ContextoTeste *c = calloc(1, sizeof *c);
    CHECK(c != NULL, "alocacao dos testes");
    if (!c) return 1;
    verificar_absoluto(c);
    verificar_relocavel(c);
    iniciar(c, 0);
    CHECK(!executar_carga_absoluta(NULL, &c->aloc, &c->res), "objeto absoluto nulo");
    CHECK(!executar_carga_absoluta(&c->obj, NULL, &c->res), "alocador absoluto nulo");
    CHECK(!executar_carga_absoluta(&c->obj, &c->aloc, NULL), "resultado absoluto nulo");
    CHECK(!executar_carga_relocavel(NULL, 0, &c->aloc, &c->res), "objeto relocavel nulo");
    CHECK(!executar_carga_relocavel(&c->obj, 0, NULL, &c->res), "alocador relocavel nulo");
    CHECK(!executar_carga_relocavel(&c->obj, 0, &c->aloc, NULL), "resultado relocavel nulo");
#ifdef TESTE_CARGA_ISOLADO
    iniciar(c, 0); falha_alocador = 1; falha_abs(c, "falha parcial do alocador absoluto"); falha_alocador = 0;
    iniciar(c, 1); falha_alocador = 1; falha_rel(c, 0, "falha parcial do alocador relocavel"); falha_alocador = 0;
    iniciar(c, 1); falha_motor = 1; falha_rel(c, 0, "motor falha apos modificar candidato"); falha_motor = 0;
    iniciar(c, 1); base_auto_invalida = 1; falha_rel(c, CAR_ENDERECO_AUTO, "base automatica invalida"); base_auto_invalida = 0;
    CHECK(chamadas_motor > 0, "executor delegou ao motor");
    printf("Modo ISOLADO: contratos do PDF; alocador e motor substituidos para teste.\n");
#else
    printf("Modo INTEGRADO: dependencias reais da equipe.\n");
#endif
    free(c);
    printf("Carga modos: %u verificacoes; %u falhas.\n", total, falhas);
    return falhas ? 1 : 0;
}
