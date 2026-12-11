#include "carregador_interno.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct {
    unsigned endereco_rel;
    unsigned nibbles;
    int64_t fator_delta;
    int via_mapa_bits;
} GrupoRelocacao;

static void registrar_erro(char *destino, size_t tamanho, const char *mensagem)
{
    if (destino != NULL && tamanho > 0u) {
        snprintf(destino, tamanho, "%s", mensagem);
    }
}

static int largura_nibbles_valida(unsigned nibbles)
{
    return (nibbles == 3u || nibbles == 5u || nibbles == 6u);
}

static unsigned bytes_ocupados_campo(unsigned nibbles)
{
    if (nibbles == 3u) {
        return 2u;
    }
    return 3u;
}

static unsigned passo_mapa_bits(unsigned largura_nibbles)
{
    if (largura_nibbles == 5u) {
        return 4u;
    }
    return 3u;
}

static int hex_para_valor(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    return -1;
}

static void copiar_nome_segmento(char destino[7], const char origem[7])
{
    size_t i;

    for (i = 0u; i < 6u && origem[i] != '\0'; i++) {
        destino[i] = origem[i];
    }
    destino[i] = '\0';
}

static unsigned ler_campo_big_endian(const uint8_t imagem[MEM_TAMANHO],
                                     unsigned endereco, unsigned nibbles)
{
    if (nibbles == 3u) {
        unsigned alto = (unsigned)(imagem[endereco] & 0x0Fu);
        unsigned baixo = (unsigned)imagem[endereco + 1u];
        return (alto << 8) | baixo;
    }
    if (nibbles == 5u) {
        unsigned alto = (unsigned)(imagem[endereco] & 0x0Fu);
        unsigned meio = (unsigned)imagem[endereco + 1u];
        unsigned baixo = (unsigned)imagem[endereco + 2u];
        return (alto << 16) | (meio << 8) | baixo;
    }
    return ((unsigned)imagem[endereco] << 16) |
           ((unsigned)imagem[endereco + 1u] << 8) |
           (unsigned)imagem[endereco + 2u];
}

static void gravar_campo_big_endian(uint8_t imagem[MEM_TAMANHO],
                                    unsigned endereco, unsigned nibbles,
                                    unsigned valor)
{
    if (nibbles == 3u) {
        uint8_t flags_xbpe = (uint8_t)(imagem[endereco] & 0xF0u);
        imagem[endereco] = (uint8_t)(flags_xbpe | (uint8_t)((valor >> 8) & 0x0Fu));
        imagem[endereco + 1u] = (uint8_t)(valor & 0xFFu);
        return;
    }
    if (nibbles == 5u) {
        uint8_t flags_xbpe = (uint8_t)(imagem[endereco] & 0xF0u);
        imagem[endereco] = (uint8_t)(flags_xbpe | (uint8_t)((valor >> 16) & 0x0Fu));
        imagem[endereco + 1u] = (uint8_t)((valor >> 8) & 0xFFu);
        imagem[endereco + 2u] = (uint8_t)(valor & 0xFFu);
        return;
    }
    imagem[endereco] = (uint8_t)((valor >> 16) & 0xFFu);
    imagem[endereco + 1u] = (uint8_t)((valor >> 8) & 0xFFu);
    imagem[endereco + 2u] = (uint8_t)(valor & 0xFFu);
}

static int agrupar_relocacoes(const ObjetoLido *obj, unsigned base_final,
                              GrupoRelocacao *grupos, unsigned *ngrupos_out,
                              char *erro, size_t erro_tam)
{
    unsigned ngrupos = 0u;
    unsigned i;

    for (i = 0u; i < obj->nrelocacoes; i++) {
        const EntradaRelocacao *entrada = &obj->relocacoes[i];
        unsigned bytes_campo;
        unsigned endereco_final;
        unsigned g;
        int encontrado = 0;

        if (strcmp(entrada->simbolo, "@") != 0) {
            snprintf(erro, erro_tam,
                     "Modulo %.6s possui simbolo externo nao resolvido: %s",
                     obj->nome,
                     entrada->simbolo[0] != '\0' ? entrada->simbolo : "(vazio)");
            return 0;
        }

        if (entrada->sinal != 1 && entrada->sinal != -1) {
            snprintf(erro, erro_tam,
                     "Modulo %.6s possui sinal de relocacao invalido (%d) no deslocamento 0x%04X",
                     obj->nome, entrada->sinal, entrada->endereco_rel);
            return 0;
        }

        if (!largura_nibbles_valida(entrada->nibbles)) {
            snprintf(erro, erro_tam,
                     "Modulo %.6s possui largura de relocacao invalida (%u nibbles) no deslocamento 0x%04X",
                     obj->nome, entrada->nibbles, entrada->endereco_rel);
            return 0;
        }

        bytes_campo = bytes_ocupados_campo(entrada->nibbles);

        if (obj->tamanho > 0u &&
            (entrada->endereco_rel > obj->tamanho ||
             bytes_campo > obj->tamanho - entrada->endereco_rel)) {
            snprintf(erro, erro_tam,
                     "Relocacao fora dos limites do modulo %.6s (deslocamento 0x%04X, tamanho 0x%04X)",
                     obj->nome, entrada->endereco_rel, obj->tamanho);
            return 0;
        }

        if (entrada->endereco_rel > MEM_TAMANHO - base_final) {
            snprintf(erro, erro_tam,
                     "Endereco relocado ultrapassa a memoria no modulo %.6s (base 0x%04X + 0x%04X)",
                     obj->nome, base_final, entrada->endereco_rel);
            return 0;
        }

        endereco_final = base_final + entrada->endereco_rel;
        if (endereco_final >= MEM_TAMANHO || bytes_campo > MEM_TAMANHO - endereco_final) {
            snprintf(erro, erro_tam,
                     "Campo de relocacao no modulo %.6s ultrapassa MEM_TAMANHO em 0x%04X",
                     obj->nome, endereco_final);
            return 0;
        }

        for (g = 0u; g < ngrupos; g++) {
            if (grupos[g].endereco_rel == entrada->endereco_rel) {
                if (grupos[g].nibbles != entrada->nibbles) {
                    snprintf(erro, erro_tam,
                             "Relocacoes conflitantes no modulo %.6s em 0x%04X (%u vs %u nibbles)",
                             obj->nome, endereco_final,
                             grupos[g].nibbles, entrada->nibbles);
                    return 0;
                }
                grupos[g].fator_delta += (int64_t)entrada->sinal;
                if (entrada->via_mapa_bits != 0) {
                    grupos[g].via_mapa_bits = 1;
                }
                encontrado = 1;
                break;
            }
        }

        if (!encontrado) {
            grupos[ngrupos].endereco_rel = entrada->endereco_rel;
            grupos[ngrupos].nibbles = entrada->nibbles;
            grupos[ngrupos].fator_delta = (int64_t)entrada->sinal;
            grupos[ngrupos].via_mapa_bits = (entrada->via_mapa_bits != 0) ? 1 : 0;
            ngrupos++;
        }
    }

    *ngrupos_out = ngrupos;
    return 1;
}

int reloc_aplicar_modulo(const ObjetoLido *obj, unsigned base_final,
                         uint8_t imagem[MEM_TAMANHO], ResultadoCarga *res)
{
    uint8_t copia_imagem[MEM_TAMANHO];
    GrupoRelocacao *grupos = NULL;
    unsigned ngrupos = 0u;
    unsigned nreloc_orig;
    unsigned nreloc_total_orig;
    int64_t delta;
    unsigned g;

    if (res == NULL) {
        return 0;
    }

    if (obj == NULL || imagem == NULL) {
        registrar_erro(res->erro, sizeof(res->erro),
                       "Parametros nulos ao aplicar relocacao do modulo");
        return 0;
    }

    if (obj->nrelocacoes > ASM_AJUSTES) {
        snprintf(res->erro, sizeof(res->erro),
                 "Modulo %.6s excede o limite de ajustes (%u > %u)",
                 obj->nome, obj->nrelocacoes, (unsigned)ASM_AJUSTES);
        return 0;
    }

    if (base_final > MEM_TAMANHO || obj->tamanho > MEM_TAMANHO - base_final) {
        snprintf(res->erro, sizeof(res->erro),
                 "Modulo %.6s na base 0x%04X (tam 0x%04X) ultrapassa os %u bytes de memoria",
                 obj->nome, base_final, obj->tamanho, (unsigned)MEM_TAMANHO);
        return 0;
    }

    if (obj->nrelocacoes == 0u) {
        res->erro[0] = '\0';
        return 1;
    }

    grupos = (GrupoRelocacao *)calloc(obj->nrelocacoes, sizeof(GrupoRelocacao));
    if (grupos == NULL) {
        registrar_erro(res->erro, sizeof(res->erro),
                       "Falha ao alocar memoria auxiliar para agrupamento de relocacoes");
        return 0;
    }

    if (!agrupar_relocacoes(obj, base_final, grupos, &ngrupos,
                            res->erro, sizeof(res->erro))) {
        free(grupos);
        return 0;
    }

    memcpy(copia_imagem, imagem, MEM_TAMANHO);
    nreloc_orig = res->nrelocacoes;
    nreloc_total_orig = res->nrelocacoes_total;
    delta = (int64_t)base_final - (int64_t)obj->origem;

    for (g = 0u; g < ngrupos; g++) {
        unsigned endereco_orig = obj->origem + grupos[g].endereco_rel;
        unsigned endereco_final = base_final + grupos[g].endereco_rel;
        unsigned nibbles = grupos[g].nibbles;
        unsigned valor_antes;
        unsigned valor_depois;
        int64_t ajuste;
        int64_t resultado;

        if (grupos[g].fator_delta == 0) {
            continue;
        }

        valor_antes = ler_campo_big_endian(copia_imagem, endereco_final, nibbles);
        ajuste = grupos[g].fator_delta * delta;
        resultado = (int64_t)valor_antes + ajuste;

        if (nibbles == 3u) {
            if (resultado < 0 || resultado > 0x0FFF) {
                snprintf(res->erro, sizeof(res->erro),
                         "Overflow na relocacao de 12 bits no modulo %.6s, endereco 0x%04X (antes 0x%03X, base 0x%04X, origem 0x%04X)",
                         obj->nome, endereco_final, valor_antes, base_final, obj->origem);
                res->nrelocacoes = nreloc_orig;
                res->nrelocacoes_total = nreloc_total_orig;
                free(grupos);
                return 0;
            }
            valor_depois = (unsigned)resultado;
        } else if (nibbles == 5u) {
            if (resultado < 0 || resultado > 0xFFFFF) {
                snprintf(res->erro, sizeof(res->erro),
                         "Overflow na relocacao de 20 bits no modulo %.6s, endereco 0x%04X (antes 0x%05X, base 0x%04X, origem 0x%04X)",
                         obj->nome, endereco_final, valor_antes, base_final, obj->origem);
                res->nrelocacoes = nreloc_orig;
                res->nrelocacoes_total = nreloc_total_orig;
                free(grupos);
                return 0;
            }
            valor_depois = (unsigned)resultado;
        } else {
            valor_depois = (unsigned)((uint64_t)resultado & (uint64_t)MASK24);
        }

        gravar_campo_big_endian(copia_imagem, endereco_final, nibbles, valor_depois);

        res->nrelocacoes_total++;
        if (res->nrelocacoes < CAR_MAX_RELOCACOES) {
            RelocacaoCarga *registro = &res->relocacoes[res->nrelocacoes];
            copiar_nome_segmento(registro->segmento, obj->nome);
            registro->endereco_orig = endereco_orig;
            registro->endereco_final = endereco_final;
            registro->nibbles = nibbles;
            registro->valor_antes = valor_antes;
            registro->valor_depois = valor_depois;
            registro->via_mapa_bits = grupos[g].via_mapa_bits;
            res->nrelocacoes++;
        }
    }

    memcpy(imagem, copia_imagem, MEM_TAMANHO);
    res->erro[0] = '\0';
    free(grupos);
    return 1;
}

int reloc_decodificar_mapa_bits(const char *bits_hex, unsigned base_rel,
                                unsigned largura_nibbles, ObjetoLido *obj,
                                char *erro, size_t erro_tam)
{
    size_t comprimento;
    size_t idx_char;
    unsigned passo;
    unsigned bytes_campo;
    unsigned total_novos = 0u;

    if (obj == NULL) {
        registrar_erro(erro, erro_tam,
                       "Objeto de destino nulo ao decodificar mapa de bits");
        return 0;
    }

    if (bits_hex == NULL || bits_hex[0] == '\0') {
        registrar_erro(erro, erro_tam,
                       "Mapa de bits de relocacao vazio ou nulo");
        return 0;
    }

    if (!largura_nibbles_valida(largura_nibbles)) {
        snprintf(erro, erro_tam,
                 "Largura de campo invalida no mapa de bits (%u nibbles; esperado 3, 5 ou 6)",
                 largura_nibbles);
        return 0;
    }

    if (obj->nrelocacoes > ASM_AJUSTES) {
        registrar_erro(erro, erro_tam,
                       "Contador de relocacoes do objeto ja excede ASM_AJUSTES");
        return 0;
    }

    comprimento = strlen(bits_hex);
    passo = passo_mapa_bits(largura_nibbles);
    bytes_campo = bytes_ocupados_campo(largura_nibbles);

    for (idx_char = 0u; idx_char < comprimento; idx_char++) {
        int valor_hex = hex_para_valor(bits_hex[idx_char]);
        unsigned bit;

        if (valor_hex < 0) {
            snprintf(erro, erro_tam,
                     "Caractere hexadecimal invalido '%c' no mapa de bits",
                     isprint((unsigned char)bits_hex[idx_char]) ? bits_hex[idx_char] : '?');
            return 0;
        }

        for (bit = 0u; bit < 4u; bit++) {
            int marcado = (valor_hex >> (3u - bit)) & 1;
            unsigned indice_bit;
            unsigned deslocamento;
            unsigned endereco_rel;

            if (!marcado) {
                continue;
            }

            indice_bit = (unsigned)(idx_char * 4u + bit);
            if (indice_bit > (MEM_TAMANHO / passo)) {
                snprintf(erro, erro_tam,
                         "Bit %u do mapa de relocacao ultrapassa o limite de memoria",
                         indice_bit);
                return 0;
            }

            deslocamento = indice_bit * passo;
            if (base_rel > MEM_TAMANHO - deslocamento) {
                snprintf(erro, erro_tam,
                         "Endereco decodificado no mapa de bits ultrapassa MEM_TAMANHO (base 0x%04X)",
                         base_rel);
                return 0;
            }

            endereco_rel = base_rel + deslocamento;
            if (endereco_rel >= MEM_TAMANHO || bytes_campo > MEM_TAMANHO - endereco_rel) {
                snprintf(erro, erro_tam,
                         "Campo decodificado no mapa de bits ultrapassa MEM_TAMANHO em 0x%04X",
                         endereco_rel);
                return 0;
            }

            if (obj->tamanho > 0u &&
                (endereco_rel > obj->tamanho || bytes_campo > obj->tamanho - endereco_rel)) {
                snprintf(erro, erro_tam,
                         "Campo decodificado no mapa de bits (0x%04X) ultrapassa o tamanho do modulo (0x%04X)",
                         endereco_rel, obj->tamanho);
                return 0;
            }

            total_novos++;
            if (total_novos > ASM_AJUSTES - obj->nrelocacoes) {
                snprintf(erro, erro_tam,
                         "Limite de relocacoes (ASM_AJUSTES = %u) excedido no mapa de bits",
                         (unsigned)ASM_AJUSTES);
                return 0;
            }
        }
    }

    for (idx_char = 0u; idx_char < comprimento; idx_char++) {
        int valor_hex = hex_para_valor(bits_hex[idx_char]);
        unsigned bit;

        for (bit = 0u; bit < 4u; bit++) {
            int marcado = (valor_hex >> (3u - bit)) & 1;
            unsigned indice_bit;
            EntradaRelocacao *entrada;

            if (!marcado) {
                continue;
            }

            indice_bit = (unsigned)(idx_char * 4u + bit);
            entrada = &obj->relocacoes[obj->nrelocacoes];
            entrada->endereco_rel = base_rel + (indice_bit * passo);
            entrada->nibbles = largura_nibbles;
            entrada->sinal = 1;
            entrada->simbolo[0] = '@';
            entrada->simbolo[1] = '\0';
            entrada->via_mapa_bits = 1;
            obj->nrelocacoes++;
        }
    }

    registrar_erro(erro, erro_tam, "");
    return 1;
}
