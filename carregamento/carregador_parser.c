#include "carregador_parser.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAM_LINHA 1024

enum { OBJ_ABS, OBJ_REL, OBJ_RBM };

static void erro(char *s, size_t tam, unsigned linha, const char *msg)
{
    if (!s || !tam) return;
    if (linha) snprintf(s, tam, "Linha %u: %s", linha, msg);
    else snprintf(s, tam, "%s", msg);
}

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int ler_hex(const char *s, unsigned n, unsigned *v)
{
    unsigned i, r = 0;
    if (!s || !v || !n || n > 8) return 0;
    for (i = 0; i < n; ++i) {
        int d = hex(s[i]);
        if (d < 0) return 0;
        r = (r << 4) | (unsigned)d;
    }
    *v = r;
    return 1;
}

static int nome_ok(const char *s)
{
    const unsigned char *p;
    if (!s || !*s || strlen(s) >= ASM_NOME) return 0;
    p = (const unsigned char *)s;
    if (!isalpha(*p) && *p != '_') return 0;
    for (++p; *p; ++p)
        if (!isalnum(*p) && *p != '_') return 0;
    return 1;
}

static int nome_existe(char nomes[][ASM_NOME], unsigned n, const char *s)
{
    unsigned i;
    for (i = 0; i < n; ++i)
        if (!strcmp(nomes[i], s)) return 1;
    return 0;
}

static int dividir(char *s, char *v[], unsigned max)
{
    unsigned n = 0;
    char *p = s;
    for (;;) {
        char *fim;
        if (n == max || !*p) return 0;
        v[n++] = p;
        fim = strchr(p, '^');
        if (!fim) return (int)n;
        *fim = '\0';
        p = fim + 1;
    }
}

static int linha_ler(FILE *f, char *s, unsigned *num, char *msg, size_t tam)
{
    size_t n;
    if (!fgets(s, TAM_LINHA, f)) return 0;
    ++*num;
    n = strlen(s);
    if (n == TAM_LINHA - 1 && s[n - 1] != '\n' && !feof(f)) {
        erro(msg, tam, *num, "registro muito grande");
        return -1;
    }
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = '\0';
    return 1;
}

static int vazia(const char *s)
{
    while (*s) {
        if (!isspace((unsigned char)*s)) return 0;
        ++s;
    }
    return 1;
}

static int ler_nome_modulo(const char *s, char nome[7])
{
    size_t a = 0, b = strlen(s);
    while (a < b && s[a] == ' ') ++a;
    while (b > a && s[b - 1] == ' ') --b;
    if (b == a || b - a > 6) return 0;
    memcpy(nome, s + a, b - a);
    nome[b - a] = '\0';
    return nome_ok(nome);
}

static int cabecalho(char *s, ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    unsigned origem, tamanho;
    int valido = 1;

    if (s[0] != 'H') valido = 0;
    else if (strchr(s, '^')) {
        char *v[4];
        if (dividir(s, v, 4) != 4 || strcmp(v[0], "H") ||
            strlen(v[2]) != 6 || strlen(v[3]) != 6 ||
            !ler_nome_modulo(v[1], o->nome) ||
            !ler_hex(v[2], 6, &origem) || !ler_hex(v[3], 6, &tamanho))
            valido = 0;
    } else {
        char nome[7];
        if (strlen(s) != 19) valido = 0;
        else {
            memcpy(nome, s + 1, 6);
            nome[6] = '\0';
            if (!ler_nome_modulo(nome, o->nome) ||
                !ler_hex(s + 7, 6, &origem) || !ler_hex(s + 13, 6, &tamanho))
                valido = 0;
        }
    }
    if (!valido) {
        erro(msg, tam, num, "cabecalho H invalido");
        return 0;
    }
    if (!tamanho || origem >= MEM_TAMANHO || tamanho > MEM_TAMANHO - origem) {
        erro(msg, tam, num, "origem ou tamanho fora dos limites da memoria");
        return 0;
    }
    o->origem = origem;
    o->tamanho = tamanho;
    return 1;
}

static int texto(char *s, ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    unsigned end = 0, qtd = 0, i, byte;
    char *dados = NULL;
    int valido = 1;

    if (s[0] != 'T') valido = 0;
    else if (strchr(s, '^')) {
        char *v[4];
        if (dividir(s, v, 4) != 4 || strcmp(v[0], "T") ||
            strlen(v[1]) != 6 || strlen(v[2]) != 2 ||
            !ler_hex(v[1], 6, &end) || !ler_hex(v[2], 2, &qtd))
            valido = 0;
        else dados = v[3];
    } else {
        if (strlen(s) < 9 || !ler_hex(s + 1, 6, &end) ||
            !ler_hex(s + 7, 2, &qtd)) valido = 0;
        else dados = s + 9;
    }
    if (!valido) {
        erro(msg, tam, num, "registro T invalido");
        return 0;
    }
    if (!qtd || qtd > 30 || strlen(dados) != qtd * 2) {
        erro(msg, tam, num, "quantidade de bytes do registro T invalida");
        return 0;
    }
    if (end < o->origem || end > o->origem + o->tamanho ||
        qtd > o->origem + o->tamanho - end) {
        erro(msg, tam, num, "registro T ultrapassa o tamanho do modulo");
        return 0;
    }
    for (i = 0; i < qtd; ++i) {
        unsigned pos = end + i;
        if (o->emitido[pos]) {
            erro(msg, tam, num, "dois registros T escrevem no mesmo endereco");
            return 0;
        }
        if (!ler_hex(dados + i * 2, 2, &byte)) {
            erro(msg, tam, num, "byte invalido no registro T");
            return 0;
        }
        o->texto[pos] = (uint8_t)byte;
        o->emitido[pos] = 1;
    }
    return 1;
}

static int entrada(char *s, ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    unsigned e = 0;
    int valido = 1;

    if (s[0] == 'E' && strchr(s, '^')) {
        char *v[2];
        if (dividir(s, v, 2) != 2 || strcmp(v[0], "E") ||
            strlen(v[1]) != 6 || !ler_hex(v[1], 6, &e)) valido = 0;
    } else if (s[0] != 'E' || strlen(s) != 7 || !ler_hex(s + 1, 6, &e)) {
        valido = 0;
    }
    if (!valido) {
        erro(msg, tam, num, "registro E invalido");
        return 0;
    }
    if (e < o->origem || e >= o->origem + o->tamanho) {
        erro(msg, tam, num, "endereco de entrada fora do modulo");
        return 0;
    }
    o->entrada = e;
    return 1;
}

static int ler_def(char *s, char defs[][ASM_NOME], unsigned *nd,
                   ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    char *v[4];
    unsigned valor;
    if (dividir(s, v, 4) != 4 || strcmp(v[0], "D") ||
        strlen(v[2]) != 8 || !nome_ok(v[1]) ||
        !ler_hex(v[2], 8, &valor) ||
        (strcmp(v[3], "R") && strcmp(v[3], "A"))) {
        erro(msg, tam, num, "registro D invalido");
        return 0;
    }
    if (*nd >= ASM_SIMBOLOS || nome_existe(defs, *nd, v[1])) {
        erro(msg, tam, num, "simbolo definido mais de uma vez ou limite excedido");
        return 0;
    }
    if (!strcmp(v[3], "R") &&
        (valor < o->origem || valor > o->origem + o->tamanho)) {
        erro(msg, tam, num, "definicao relativa fora do modulo");
        return 0;
    }
    strcpy(defs[(*nd)++], v[1]);
    return 1;
}

static int ler_ref(char *s, char refs[][ASM_NOME], unsigned *nr,
                   char defs[][ASM_NOME], unsigned nd,
                   ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    char *v[2];
    if (dividir(s, v, 2) != 2 || strcmp(v[0], "R") || !nome_ok(v[1])) {
        erro(msg, tam, num, "registro R invalido");
        return 0;
    }
    if (*nr >= ASM_SIMBOLOS || nome_existe(refs, *nr, v[1]) ||
        nome_existe(defs, nd, v[1])) {
        erro(msg, tam, num, "simbolo externo duplicado ou ja definido");
        return 0;
    }
    strcpy(refs[(*nr)++], v[1]);
    o->nexternos = *nr;
    return 1;
}

static int campo_ok(const ObjetoLido *o, unsigned end, unsigned n)
{
    unsigned i, bytes = (n + 1) / 2;
    if (end < o->origem || end > o->origem + o->tamanho ||
        bytes > o->origem + o->tamanho - end) return 0;
    for (i = 0; i < bytes; ++i)
        if (!o->emitido[end + i]) return 0;
    return 1;
}

static int sobrepoe(const ObjetoLido *o, unsigned end, unsigned n)
{
    unsigned i, bytes = (n + 1) / 2;
    for (i = 0; i < o->nrelocacoes; ++i) {
        const EntradaRelocacao *a = &o->relocacoes[i];
        unsigned outro = o->origem + a->endereco_rel;
        unsigned tam = (a->nibbles + 1) / 2;
        if (end == outro && n == a->nibbles) continue;
        if (end < outro + tam && outro < end + bytes) return 1;
    }
    return 0;
}

static int adicionar_ajuste(ObjetoLido *o, unsigned end, unsigned n,
                            int sinal, const char *simbolo, int mapa,
                            char *msg, size_t tam, unsigned num)
{
    EntradaRelocacao *a;
    if (!campo_ok(o, end, n)) {
        erro(msg, tam, num, "ajuste fora do modulo ou sobre memoria reservada");
        return 0;
    }
    if (sobrepoe(o, end, n)) {
        erro(msg, tam, num, "campos de ajuste parcialmente sobrepostos");
        return 0;
    }
    if (o->nrelocacoes >= ASM_AJUSTES) {
        erro(msg, tam, num, "limite de ajustes excedido");
        return 0;
    }
    a = &o->relocacoes[o->nrelocacoes++];
    a->endereco_rel = end - o->origem;
    a->nibbles = n;
    a->sinal = sinal;
    a->via_mapa_bits = mapa;
    strcpy(a->simbolo, simbolo);
    return 1;
}

static int ler_mod(char *s, char refs[][ASM_NOME], unsigned nr,
                   ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    char *v[5];
    unsigned end, n;
    if (dividir(s, v, 5) != 5 || strcmp(v[0], "M") ||
        strlen(v[1]) != 6 || strlen(v[2]) != 2 ||
        !ler_hex(v[1], 6, &end) || !ler_hex(v[2], 2, &n) ||
        (n != 3 && n != 5 && n != 6) ||
        (strcmp(v[3], "+") && strcmp(v[3], "-")) ||
        (strcmp(v[4], "@") && !nome_ok(v[4]))) {
        erro(msg, tam, num, "registro M invalido");
        return 0;
    }
    if (strcmp(v[4], "@") && !nome_existe(refs, nr, v[4])) {
        erro(msg, tam, num, "ajuste utiliza simbolo que nao foi declarado em R");
        return 0;
    }
    return adicionar_ajuste(o, end, n, !strcmp(v[3], "+") ? 1 : -1,
                            v[4], 0, msg, tam, num);
}

static int ler_bitmap(char *s, ObjetoLido *o, char *msg, size_t tam, unsigned num)
{
    char *v[4];
    unsigned end, n, indice = 0, bytes;
    size_t i;
    if (dividir(s, v, 4) != 4 || strcmp(v[0], "B") ||
        strlen(v[1]) != 6 || strlen(v[2]) != 2 ||
        !ler_hex(v[1], 6, &end) || !ler_hex(v[2], 2, &n) ||
        (n != 3 && n != 5 && n != 6) || !*v[3]) {
        erro(msg, tam, num, "registro B invalido");
        return 0;
    }
    bytes = (n + 1) / 2;
    for (i = 0; v[3][i]; ++i) {
        int d = hex(v[3][i]), bit;
        if (d < 0) {
            erro(msg, tam, num, "bitmap contem caractere que nao e hexadecimal");
            return 0;
        }
        for (bit = 3; bit >= 0; --bit, ++indice) {
            if ((d >> bit) & 1) {
                unsigned campo = end + indice * bytes;
                if (!adicionar_ajuste(o, campo, n, 1, "@", 1,
                                      msg, tam, num)) return 0;
            }
        }
    }
    return 1;
}

static int ler_texto_objeto(const char *caminho, ObjetoLido *o, int tipo,
                            char *msg, size_t tam)
{
    FILE *f = fopen(caminho, "r");
    char s[TAM_LINHA], defs[ASM_SIMBOLOS][ASM_NOME];
    char refs[ASM_SIMBOLOS][ASM_NOME];
    unsigned num = 0, nd = 0, nr = 0;
    int r, tem_h = 0, fim = 0, fase = 0, ok = 1;

    if (!f) {
        erro(msg, tam, 0, "nao foi possivel abrir o arquivo");
        return 0;
    }
    if (tipo != OBJ_ABS) {
        const char *assinatura = tipo == OBJ_REL ? "SICXE-REL-1" : "SICXE-RBM-1";
        r = linha_ler(f, s, &num, msg, tam);
        if (r <= 0 || strcmp(s, assinatura)) {
            erro(msg, tam, num, "identificacao do formato ausente ou invalida");
            ok = 0;
        }
    }

    while (ok && (r = linha_ler(f, s, &num, msg, tam)) != 0) {
        if (r < 0) ok = 0;
        else if (vazia(s)) continue;
        else if (fim) {
            erro(msg, tam, num, "nao pode haver registros depois de E");
            ok = 0;
        } else if (!tem_h) {
            ok = cabecalho(s, o, msg, tam, num);
            tem_h = ok;
        } else if (s[0] == 'T' && (tipo == OBJ_ABS || fase <= 1)) {
            ok = texto(s, o, msg, tam, num);
            if (ok && tipo != OBJ_ABS) fase = 1;
        } else if (tipo == OBJ_ABS && s[0] == 'E') {
            ok = entrada(s, o, msg, tam, num);
            fim = ok;
        } else if (tipo == OBJ_REL && fase == 0 && s[0] == 'D') {
            ok = ler_def(s, defs, &nd, o, msg, tam, num);
        } else if (tipo == OBJ_REL && fase == 0 && s[0] == 'R') {
            ok = ler_ref(s, refs, &nr, defs, nd, o, msg, tam, num);
        } else if (tipo == OBJ_REL && fase >= 1 && s[0] == 'M') {
            ok = ler_mod(s, refs, nr, o, msg, tam, num);
            if (ok) fase = 2;
        } else if (tipo == OBJ_REL && fase >= 1 && s[0] == 'E') {
            ok = entrada(s, o, msg, tam, num);
            fim = ok;
        } else if (tipo == OBJ_RBM && fase >= 1 && s[0] == 'B') {
            ok = ler_bitmap(s, o, msg, tam, num);
            if (ok) fase = 2;
        } else if (tipo == OBJ_RBM && fase == 2 && s[0] == 'E') {
            ok = entrada(s, o, msg, tam, num);
            fim = ok;
        } else {
            erro(msg, tam, num, "registro fora da ordem esperada");
            ok = 0;
        }
    }
    if (ferror(f)) {
        erro(msg, tam, num, "erro durante a leitura");
        ok = 0;
    }
    fclose(f);
    if (ok && (!tem_h || !fim)) {
        erro(msg, tam, num, "objeto incompleto: falta cabecalho H ou registro E");
        ok = 0;
    }
    return ok;
}

static int ler_binario(const char *caminho, ObjetoLido *o, char *msg, size_t tam)
{
    FILE *f = fopen(caminho, "rb");
    long fim;
    size_t n, i;
    if (!f) {
        erro(msg, tam, 0, "nao foi possivel abrir o arquivo");
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (fim = ftell(f)) <= 0 ||
        (unsigned long)fim > MEM_TAMANHO || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        erro(msg, tam, 0, "binario vazio, grande demais ou impossivel de ler");
        return 0;
    }
    n = fread(o->texto, 1, (size_t)fim, f);
    if (fclose(f) != 0 || n != (size_t)fim) {
        erro(msg, tam, 0, "erro durante a leitura do binario");
        return 0;
    }
    strcpy(o->nome, "BINCRU"); /* nome com no maximo 6 caracteres */
    o->formato = FMT_BINARIO_CRU;
    o->tamanho = (unsigned)n;
    for (i = 0; i < n; ++i) o->emitido[i] = 1;
    return 1;
}

FormatoObjeto car_parser_detectar_formato(const char *caminho)
{
    FILE *f;
    char primeira[TAM_LINHA];
    int c, ascii = 1;
    long tamanho;
    if (!caminho) return FMT_DESCONHECIDO;
    f = fopen(caminho, "rb");
    if (!f) return FMT_DESCONHECIDO;
    if (!fgets(primeira, sizeof primeira, f)) {
        fclose(f);
        return FMT_DESCONHECIDO;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return FMT_DESCONHECIDO;
    }
    while ((c = fgetc(f)) != EOF) {
        if (c == 0 || (c != '\n' && c != '\r' && c != '\t' &&
                       !isprint((unsigned char)c))) ascii = 0;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return FMT_DESCONHECIDO;
    }
    tamanho = ftell(f);
    fclose(f);
    primeira[strcspn(primeira, "\r\n")] = '\0';
    if (!strcmp(primeira, "SICXE-REL-1")) return FMT_SICXE_REL_1;
    if (!strcmp(primeira, "SICXE-RBM-1")) return FMT_SICXE_RBM_1;
    if (ascii && primeira[0] == 'H') return FMT_OBJ_ABSOLUTO;
    if (tamanho > 0 && (unsigned long)tamanho <= MEM_TAMANHO)
        return FMT_BINARIO_CRU;
    return FMT_DESCONHECIDO;
}

int car_parser_ler_arquivo(const char *caminho, ObjetoLido *obj,
                           char *msg, size_t tam)
{
    ObjetoLido *tmp;
    FormatoObjeto formato;
    int ok = 0;
    if (msg && tam) msg[0] = '\0';
    if (!caminho || !obj) {
        erro(msg, tam, 0, "caminho ou objeto invalido");
        return 0;
    }
    formato = car_parser_detectar_formato(caminho);
    if (formato == FMT_DESCONHECIDO) {
        erro(msg, tam, 0, "formato desconhecido ou arquivo nao encontrado");
        return 0;
    }
    tmp = (ObjetoLido *)calloc(1, sizeof *tmp);
    if (!tmp) {
        erro(msg, tam, 0, "memoria insuficiente para ler objeto");
        return 0;
    }
    tmp->formato = formato;
    if (formato == FMT_OBJ_ABSOLUTO)
        ok = ler_texto_objeto(caminho, tmp, OBJ_ABS, msg, tam);
    else if (formato == FMT_SICXE_REL_1)
        ok = ler_texto_objeto(caminho, tmp, OBJ_REL, msg, tam);
    else if (formato == FMT_SICXE_RBM_1)
        ok = ler_texto_objeto(caminho, tmp, OBJ_RBM, msg, tam);
    else if (formato == FMT_BINARIO_CRU)
        ok = ler_binario(caminho, tmp, msg, tam);
    if (ok) *obj = *tmp;
    free(tmp);
    return ok;
}
