#include "carregador_interno.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int testes_executados = 0;
static int testes_aprovados = 0;

static void verificar(int condicao, const char *descricao)
{
    testes_executados++;
    if (condicao) {
        testes_aprovados++;
    } else {
        fprintf(stderr, "[FALHA] %s\n", descricao);
    }
}

static void adicionar_relocacao(ObjetoLido *obj, unsigned endereco_rel,
                                unsigned nibbles, int sinal,
                                const char *simbolo, int via_mapa_bits)
{
    EntradaRelocacao *ent = &obj->relocacoes[obj->nrelocacoes++];
    ent->endereco_rel = endereco_rel;
    ent->nibbles = nibbles;
    ent->sinal = sinal;
    snprintf(ent->simbolo, sizeof(ent->simbolo), "%s", simbolo);
    ent->via_mapa_bits = via_mapa_bits;
}

static void preparar_objeto_basico(ObjetoLido *obj, const char *nome,
                                   unsigned origem, unsigned tamanho)
{
    memset(obj, 0, sizeof(*obj));
    obj->formato = FMT_SICXE_REL_1;
    snprintf(obj->nome, sizeof(obj->nome), "%s", nome);
    obj->origem = origem;
    obj->tamanho = tamanho;
    obj->entrada = origem;
}

static void teste_campos_e_preservacao_nixbpe(void)
{
    ObjetoLido obj;
    ResultadoCarga *res = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    uint8_t imagem[MEM_TAMANHO];
    unsigned base = 0x0200u;
    int ok;

    memset(imagem, 0, sizeof(imagem));
    preparar_objeto_basico(&obj, "TESTE1", 0x0000u, 0x000Du);

    imagem[base + 0x00u] = 0x03u;
    imagem[base + 0x01u] = 0x90u;
    imagem[base + 0x02u] = 0x00u;
    imagem[base + 0x03u] = 0x10u;
    imagem[base + 0x04u] = 0x0Fu;
    imagem[base + 0x05u] = 0x80u;
    imagem[base + 0x06u] = 0x20u;
    imagem[base + 0x07u] = 0x00u;
    imagem[base + 0x08u] = 0x00u;
    imagem[base + 0x09u] = 0x30u;
    imagem[base + 0x0Au] = 0x00u;
    imagem[base + 0x0Bu] = 0x00u;
    imagem[base + 0x0Cu] = 0x07u;

    adicionar_relocacao(&obj, 0x0001u, 5u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0005u, 3u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0007u, 6u, 1, "@", 0);

    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 1, "T1: reloc_aplicar_modulo retorna sucesso");
    verificar(res->nrelocacoes == 3u && res->nrelocacoes_total == 3u,
              "T1: registra exatamente 3 relocacoes");

    verificar(imagem[base + 0x00u] == 0x03u, "T1: opcode Formato 4 preservado");
    verificar((imagem[base + 0x01u] & 0xF0u) == 0x90u, "T1: flags xbpe Formato 4 preservadas");
    verificar(imagem[base + 0x01u] == 0x90u &&
              imagem[base + 0x02u] == 0x02u &&
              imagem[base + 0x03u] == 0x10u,
              "T1: endereco 20 bits relocado para 0x00210");

    verificar(imagem[base + 0x04u] == 0x0Fu, "T1: opcode Formato 3 preservado");
    verificar((imagem[base + 0x05u] & 0xF0u) == 0x80u, "T1: flags xbpe Formato 3 preservadas");
    verificar(imagem[base + 0x05u] == 0x82u && imagem[base + 0x06u] == 0x20u,
              "T1: campo 12 bits relocado para 0x220");

    verificar(imagem[base + 0x07u] == 0x00u &&
              imagem[base + 0x08u] == 0x02u &&
              imagem[base + 0x09u] == 0x30u,
              "T1: WORD relativa relocada para 0x000230");

    verificar(imagem[base + 0x0Au] == 0x00u &&
              imagem[base + 0x0Bu] == 0x00u &&
              imagem[base + 0x0Cu] == 0x07u,
              "T1: constante EQU absoluta preservada (7)");

    verificar(strcmp(res->relocacoes[0].segmento, "TESTE1") == 0 &&
              res->relocacoes[0].endereco_orig == 0x0001u &&
              res->relocacoes[0].endereco_final == 0x0201u &&
              res->relocacoes[0].nibbles == 5u &&
              res->relocacoes[0].valor_antes == 0x00010u &&
              res->relocacoes[0].valor_depois == 0x00210u &&
              res->relocacoes[0].via_mapa_bits == 0,
              "T1: registro historico de Formato 4 consistente");

    free(res);
}

static void teste_word_24bits_e_delta_negativo(void)
{
    ObjetoLido obj;
    ResultadoCarga *res = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    uint8_t imagem[MEM_TAMANHO];
    unsigned base = 0x0100u;
    int ok;

    memset(imagem, 0, sizeof(imagem));
    preparar_objeto_basico(&obj, "DELTAN", 0x0300u, 0x0006u);

    imagem[base + 0x00u] = 0x00u;
    imagem[base + 0x01u] = 0x00u;
    imagem[base + 0x02u] = 0x50u;
    imagem[base + 0x03u] = 0xFFu;
    imagem[base + 0x04u] = 0xFFu;
    imagem[base + 0x05u] = 0x00u;

    adicionar_relocacao(&obj, 0x0000u, 6u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0003u, 6u, -1, "@", 0);

    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 1, "T2: delta negativo e wraparound 24 bits retornam sucesso");
    verificar(imagem[base + 0x00u] == 0xFFu &&
              imagem[base + 0x01u] == 0xFEu &&
              imagem[base + 0x02u] == 0x50u,
              "T2: WORD com delta negativo aplica modulo 24 bits (0xFFFE50)");
    verificar(imagem[base + 0x03u] == 0x00u &&
              imagem[base + 0x04u] == 0x01u &&
              imagem[base + 0x05u] == 0x00u,
              "T2: WORD com sinal -1 e wraparound 24 bits (0x000100)");

    free(res);
}

static void teste_agrupamento_mesmo_endereco(void)
{
    ObjetoLido obj;
    ResultadoCarga *res = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    uint8_t imagem[MEM_TAMANHO];
    unsigned base = 0x0100u;
    int ok;

    memset(imagem, 0, sizeof(imagem));
    preparar_objeto_basico(&obj, "AGRUP", 0x0000u, 0x0006u);

    imagem[base + 0x00u] = 0x03u;
    imagem[base + 0x01u] = 0x2Fu; 
    imagem[base + 0x02u] = 0xF0u;
    imagem[base + 0x03u] = 0x00u;
    imagem[base + 0x04u] = 0x00u;
    imagem[base + 0x05u] = 0x10u;

    adicionar_relocacao(&obj, 0x0001u, 3u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0001u, 3u, -1, "@", 0);
    adicionar_relocacao(&obj, 0x0003u, 6u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0003u, 6u, 1, "@", 0);

    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 1, "T3: agrupamento evita falso overflow em 12 bits");
    verificar(imagem[base + 0x01u] == 0x2Fu && imagem[base + 0x02u] == 0xF0u,
              "T3: campo cancelado (+@ e -@) mantido intacto em 0xFF0");
    verificar(imagem[base + 0x03u] == 0x00u &&
              imagem[base + 0x04u] == 0x02u &&
              imagem[base + 0x05u] == 0x10u,
              "T3: dois ajustes +@ agrupados somam 2*delta (0x000210)");
    verificar(res->nrelocacoes == 1u, "T3: somente o grupo efetivo e contabilizado");

    preparar_objeto_basico(&obj, "CONFL", 0x0000u, 0x0006u);
    adicionar_relocacao(&obj, 0x0001u, 3u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0001u, 5u, 1, "@", 0);
    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 0 && res->erro[0] != '\0',
              "T3: rejeita relocacoes conflitantes (3 vs 5 nibbles no mesmo endereco)");

    free(res);
}

static void teste_mapa_bits_e_equivalencia_registros_m(void)
{
    ObjetoLido obj_m;
    ObjetoLido obj_bm;
    ResultadoCarga *res_m = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    ResultadoCarga *res_bm = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    uint8_t img_m[MEM_TAMANHO];
    uint8_t img_bm[MEM_TAMANHO];
    char erro[256];
    unsigned base = 0x0300u;
    int ok1;
    int ok2;

    memset(img_m, 0, sizeof(img_m));
    preparar_objeto_basico(&obj_m, "EQVBM", 0x0000u, 0x0015u);
    preparar_objeto_basico(&obj_bm, "EQVBM", 0x0000u, 0x0015u);
    obj_bm.formato = FMT_SICXE_RBM_1;

    img_m[base + 0x00u] = 0x4Bu; img_m[base + 0x01u] = 0x10u; img_m[base + 0x02u] = 0x00u; img_m[base + 0x03u] = 0x0Cu;
    img_m[base + 0x04u] = 0x01u; img_m[base + 0x05u] = 0x10u; img_m[base + 0x06u] = 0x00u; img_m[base + 0x07u] = 0x05u; 
    img_m[base + 0x08u] = 0x0Fu; img_m[base + 0x09u] = 0x10u; img_m[base + 0x0Au] = 0x00u; img_m[base + 0x0Bu] = 0x0Fu;
    img_m[base + 0x0Cu] = 0x00u; img_m[base + 0x0Du] = 0x00u; img_m[base + 0x0Eu] = 0x04u;
    img_m[base + 0x0Fu] = 0x00u; img_m[base + 0x10u] = 0x00u; img_m[base + 0x11u] = 0x08u;
    img_m[base + 0x12u] = 0x00u; img_m[base + 0x13u] = 0x00u; img_m[base + 0x14u] = 0x07u; 

    memcpy(img_bm, img_m, MEM_TAMANHO);

    adicionar_relocacao(&obj_m, 0x0001u, 5u, 1, "@", 0);
    adicionar_relocacao(&obj_m, 0x0009u, 5u, 1, "@", 0);
    adicionar_relocacao(&obj_m, 0x000Cu, 6u, 1, "@", 0);
    adicionar_relocacao(&obj_m, 0x000Fu, 6u, 1, "@", 0);

    ok1 = reloc_decodificar_mapa_bits("A", 0x0001u, 5u, &obj_bm, erro, sizeof(erro));
    ok2 = reloc_decodificar_mapa_bits("C", 0x000Cu, 6u, &obj_bm, erro, sizeof(erro));
    verificar(ok1 == 1 && ok2 == 1, "T4: decodificacao de mapas de bits 5 e 6 nibbles");
    verificar(obj_bm.nrelocacoes == 4u, "T4: mapa de bits gerou exatamente 4 entradas");
    verificar(obj_bm.relocacoes[0].endereco_rel == 0x0001u &&
              obj_bm.relocacoes[1].endereco_rel == 0x0009u &&
              obj_bm.relocacoes[2].endereco_rel == 0x000Cu &&
              obj_bm.relocacoes[3].endereco_rel == 0x000Fu &&
              obj_bm.relocacoes[0].via_mapa_bits == 1 &&
              obj_bm.relocacoes[3].via_mapa_bits == 1,
              "T4: enderecos e flag via_mapa_bits corretos");

    ok1 = reloc_aplicar_modulo(&obj_m, base, img_m, res_m);
    ok2 = reloc_aplicar_modulo(&obj_bm, base, img_bm, res_bm);
    verificar(ok1 == 1 && ok2 == 1, "T4: aplicacao por M e por Mapa de Bits bem-sucedidas");
    verificar(memcmp(img_m, img_bm, MEM_TAMANHO) == 0,
              "T4: imagem byte-a-byte identica entre registros M e Mapa de Bits");
    verificar(res_bm->relocacoes[0].via_mapa_bits == 1 &&
              res_m->relocacoes[0].via_mapa_bits == 0,
              "T4: origem via_mapa_bits preservada em ResultadoCarga");

    free(res_m);
    free(res_bm);
}

static void teste_erros_e_atomicidade(void)
{
    ObjetoLido obj;
    ResultadoCarga *res = (ResultadoCarga *)calloc(1u, sizeof(ResultadoCarga));
    uint8_t imagem[MEM_TAMANHO];
    uint8_t snapshot[MEM_TAMANHO];
    char erro[256];
    unsigned base = 0x0200u;
    int ok;

    memset(imagem, 0xAA, sizeof(imagem));
    memcpy(snapshot, imagem, MEM_TAMANHO);
    preparar_objeto_basico(&obj, "EXTMOD", 0x0000u, 0x0010u);
    adicionar_relocacao(&obj, 0x0001u, 5u, 1, "ROTINA", 0);

    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 0, "T5a: rejeita simbolo externo nao resolvido");
    verificar(strstr(res->erro, "ROTINA") != NULL,
              "T5a: mensagem de erro identifica o simbolo externo pendente");
    verificar(memcmp(imagem, snapshot, MEM_TAMANHO) == 0,
              "T5a: imagem preservada intacta em caso de erro");

    memset(imagem, 0, sizeof(imagem));
    imagem[base + 0x00u] = 0x03u;
    imagem[base + 0x01u] = 0x10u;
    imagem[base + 0x02u] = 0x00u;
    imagem[base + 0x03u] = 0x10u;
    imagem[base + 0x04u] = 0x0Fu;
    imagem[base + 0x05u] = 0x8Fu;
    imagem[base + 0x06u] = 0x00u;
    memcpy(snapshot, imagem, MEM_TAMANHO);

    preparar_objeto_basico(&obj, "OVF12", 0x0000u, 0x0008u);
    adicionar_relocacao(&obj, 0x0001u, 5u, 1, "@", 0);
    adicionar_relocacao(&obj, 0x0005u, 3u, 1, "@", 0);

    memset(res, 0, sizeof(*res));
    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 0, "T5b: rejeita overflow em campo de 12 bits");
    verificar(strstr(res->erro, "OVF12") != NULL && strstr(res->erro, "0205") != NULL,
              "T5b: erro informa modulo e endereco do overflow de 12 bits");
    verificar(memcmp(imagem, snapshot, MEM_TAMANHO) == 0,
              "T5b: atomicidade - primeira relocacao nao corrompe imagem apos falha");
    verificar(res->nrelocacoes == 0u && res->nrelocacoes_total == 0u,
              "T5b: atomicidade - contadores de relocacao restaurados");

    memset(imagem, 0, sizeof(imagem));
    imagem[base + 0x00u] = 0x03u;
    imagem[base + 0x01u] = 0x1Fu;
    imagem[base + 0x02u] = 0xFFu;
    imagem[base + 0x03u] = 0x00u;
    memcpy(snapshot, imagem, MEM_TAMANHO);

    preparar_objeto_basico(&obj, "OVF20", 0x0000u, 0x0004u);
    adicionar_relocacao(&obj, 0x0001u, 5u, 1, "@", 0);
    ok = reloc_aplicar_modulo(&obj, base, imagem, res);
    verificar(ok == 0 && memcmp(imagem, snapshot, MEM_TAMANHO) == 0,
              "T5c: rejeita overflow de 20 bits mantendo imagem intacta");

    preparar_objeto_basico(&obj, "BMINV", 0x0000u, 0x0010u);
    verificar(reloc_decodificar_mapa_bits("", 0x0000u, 6u, &obj, erro, sizeof(erro)) == 0,
              "T5d: rejeita mapa de bits vazio");
    verificar(reloc_decodificar_mapa_bits("1G", 0x0000u, 6u, &obj, erro, sizeof(erro)) == 0,
              "T5d: rejeita caractere nao hexadecimal no mapa de bits");
    verificar(reloc_decodificar_mapa_bits("F", 0x0000u, 4u, &obj, erro, sizeof(erro)) == 0,
              "T5d: rejeita largura invalida (4 nibbles) no mapa de bits");
    verificar(obj.nrelocacoes == 0u,
              "T5d: nenhuma entrada gravada apos rejeicoes do mapa de bits");

    free(res);
}

int main(void)
{
    teste_campos_e_preservacao_nixbpe();
    teste_word_24bits_e_delta_negativo();
    teste_agrupamento_mesmo_endereco();
    teste_mapa_bits_e_equivalencia_registros_m();
    teste_erros_e_atomicidade();

    printf("teste_relocador: %d/%d verificacoes aprovadas.\n",
           testes_aprovados, testes_executados);
    return (testes_aprovados == testes_executados) ? 0 : 1;
}
