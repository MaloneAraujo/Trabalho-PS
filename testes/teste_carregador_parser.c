#include "carregador_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int aprovados = 0;
static int falhas = 0;

static int gravar_arquivo(const char *nome, const unsigned char *conteudo,
                          size_t tamanho)
{
    FILE *arquivo = fopen(nome, "wb");
    int ok;

    if (arquivo == NULL) return 0;
    ok = fwrite(conteudo, 1, tamanho, arquivo) == tamanho;
    if (fclose(arquivo) != 0) ok = 0;
    return ok;
}

static int gravar_texto(const char *nome, const char *conteudo)
{
    return gravar_arquivo(nome, (const unsigned char *)conteudo,
                          strlen(conteudo));
}

static void verificar(int condicao, const char *descricao)
{
    if (condicao) {
        printf("[OK] %s\n", descricao);
        ++aprovados;
    } else {
        printf("[FALHOU] %s\n", descricao);
        ++falhas;
    }
}

int main(void)
{
    ObjetoLido *obj = (ObjetoLido *)calloc(1, sizeof *obj);
    char erro[320];
    const unsigned char binario[] = {0x01, 0x02, 0x00, 0xFF};
    const char *absoluto =
        "HTESTE 000000000006\n"
        "T00000003010203\n"
        "T00000303040506\n"
        "E000000\n";
    const char *separadores =
        "H^TESTE ^000100^000004\n"
        "T^000100^02^AABB\n"
        "E^000100\n";
    const char *relocavel =
        "SICXE-REL-1\n"
        "HMOD   000000000006\n"
        "D^EXP^00000004^R\n"
        "R^EXT\n"
        "T00000006000000000000\n"
        "M^000000^06^+^@\n"
        "M^000003^03^-^EXT\n"
        "E000000\n";
    const char *rbm =
        "SICXE-RBM-1\n"
        "HRBM   000000000006\n"
        "T00000006000000000000\n"
        "B^000000^03^A0\n"
        "E000000\n";
    const char *sobreposto =
        "HTESTE 000000000006\n"
        "T00000003010203\n"
        "T000002020405\n"
        "E000000\n";
    const char *sem_entrada =
        "HTESTE 000000000003\n"
        "T00000003010203\n";
    const char *externo_invalido =
        "SICXE-REL-1\n"
        "HMOD   000000000003\n"
        "T00000003000000\n"
        "M^000000^03^+^NAOEXISTE\n"
        "E000000\n";

    if (obj == NULL) {
        printf("Nao foi possivel alocar memoria para os testes.\n");
        return 1;
    }

    verificar(gravar_texto("teste_parser_abs.tmp", absoluto),
              "criar objeto absoluto de teste");
    if (car_parser_ler_arquivo("teste_parser_abs.tmp", obj, erro, sizeof erro)) {
        verificar(obj->formato == FMT_OBJ_ABSOLUTO && obj->origem == 0 &&
                  obj->tamanho == 6 && obj->entrada == 0 &&
                  obj->emitido[0] && obj->texto[0] == 1 &&
                  obj->texto[5] == 6,
                  "ler objeto absoluto H/T/E compacto");
    } else {
        verificar(0, "ler objeto absoluto H/T/E compacto");
        printf("  Motivo: %s\n", erro);
    }

    verificar(gravar_texto("teste_parser_sep.tmp", separadores),
              "criar objeto com separadores");
    if (car_parser_ler_arquivo("teste_parser_sep.tmp", obj, erro, sizeof erro)) {
        verificar(obj->origem == 0x100 && obj->tamanho == 4 &&
                  obj->texto[0x100] == 0xAA && obj->texto[0x101] == 0xBB,
                  "aceitar separadores ^ no objeto absoluto");
    } else {
        verificar(0, "aceitar separadores ^ no objeto absoluto");
        printf("  Motivo: %s\n", erro);
    }

    verificar(gravar_texto("teste_parser_rel.tmp", relocavel),
              "criar objeto SICXE-REL-1");
    if (car_parser_ler_arquivo("teste_parser_rel.tmp", obj, erro, sizeof erro)) {
        verificar(obj->formato == FMT_SICXE_REL_1 && obj->nexternos == 1 &&
                  obj->nrelocacoes == 2 &&
                  obj->relocacoes[0].endereco_rel == 0 &&
                  obj->relocacoes[0].nibbles == 6 &&
                  obj->relocacoes[0].sinal == 1 &&
                  strcmp(obj->relocacoes[0].simbolo, "@") == 0 &&
                  obj->relocacoes[1].via_mapa_bits == 0,
                  "ler D/R/T/M/E e guardar ajustes relativos");
    } else {
        verificar(0, "ler D/R/T/M/E e guardar ajustes relativos");
        printf("  Motivo: %s\n", erro);
    }

    verificar(gravar_texto("teste_parser_rbm.tmp", rbm),
              "criar objeto SICXE-RBM-1");
    if (car_parser_ler_arquivo("teste_parser_rbm.tmp", obj, erro, sizeof erro)) {
        verificar(obj->formato == FMT_SICXE_RBM_1 &&
                  obj->nrelocacoes == 2 &&
                  obj->relocacoes[0].endereco_rel == 0 &&
                  obj->relocacoes[1].endereco_rel == 4 &&
                  obj->relocacoes[0].via_mapa_bits == 1 &&
                  strcmp(obj->relocacoes[0].simbolo, "@") == 0,
                  "ler bitmap e gerar ajustes para os bits relativos");
    } else {
        verificar(0, "ler bitmap e gerar ajustes para os bits relativos");
        printf("  Motivo: %s\n", erro);
    }

    verificar(gravar_arquivo("teste_parser_bin.tmp", binario, sizeof binario),
              "criar binario cru");
    if (car_parser_ler_arquivo("teste_parser_bin.tmp", obj, erro, sizeof erro)) {
        verificar(obj->formato == FMT_BINARIO_CRU && obj->tamanho == 4 &&
                  obj->texto[0] == 1 && obj->texto[2] == 0 &&
                  obj->texto[3] == 0xFF && obj->emitido[3],
                  "ler binario cru e marcar bytes emitidos");
    } else {
        verificar(0, "ler binario cru e marcar bytes emitidos");
        printf("  Motivo: %s\n", erro);
    }

    verificar(gravar_texto("teste_parser_overlap.tmp", sobreposto),
              "criar objeto com texto sobreposto");
    verificar(!car_parser_ler_arquivo("teste_parser_overlap.tmp", obj,
                                     erro, sizeof erro) &&
              strstr(erro, "Linha 3") != NULL,
              "rejeitar registros T sobrepostos e informar a linha");

    verificar(gravar_texto("teste_parser_sem_e.tmp", sem_entrada),
              "criar objeto sem registro E");
    verificar(!car_parser_ler_arquivo("teste_parser_sem_e.tmp", obj,
                                     erro, sizeof erro) &&
              strstr(erro, "falta") != NULL,
              "rejeitar objeto sem registro E");

    verificar(gravar_texto("teste_parser_ext.tmp", externo_invalido),
              "criar objeto com simbolo externo nao declarado");
    verificar(!car_parser_ler_arquivo("teste_parser_ext.tmp", obj,
                                     erro, sizeof erro) &&
              strstr(erro, "nao foi declarado") != NULL,
              "rejeitar ajuste M que usa simbolo sem registro R");

    verificar(car_parser_detectar_formato("teste_parser_abs.tmp") ==
              FMT_OBJ_ABSOLUTO &&
              car_parser_detectar_formato("teste_parser_rel.tmp") ==
              FMT_SICXE_REL_1 &&
              car_parser_detectar_formato("teste_parser_rbm.tmp") ==
              FMT_SICXE_RBM_1 &&
              car_parser_detectar_formato("teste_parser_bin.tmp") ==
              FMT_BINARIO_CRU,
              "detectar automaticamente os quatro formatos");

    remove("teste_parser_abs.tmp");
    remove("teste_parser_sep.tmp");
    remove("teste_parser_rel.tmp");
    remove("teste_parser_rbm.tmp");
    remove("teste_parser_bin.tmp");
    remove("teste_parser_overlap.tmp");
    remove("teste_parser_sem_e.tmp");
    remove("teste_parser_ext.tmp");
    free(obj);

    printf("\nResultado: %d aprovados; %d falhas.\n", aprovados, falhas);
    return falhas == 0 ? 0 : 1;
}
