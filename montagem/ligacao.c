#include "interno.h"
#include <ctype.h>
#include <limits.h>
#include <string.h>

static int nome_valido(const char *p) {
    if (!isalpha((unsigned char)*p) && *p != '_') return 0;
    while (*++p) if (!isalnum((unsigned char)*p) && *p != '_') return 0;
    return 1;
}

int declarar_ligacao(Montagem *m, const Linha *l, Diretiva d) {
    const char *nome = d == DIR_INTUSE ? l->rotulo : l->operando;
    char (*lista)[ASM_NOME] = d == DIR_INTUSE ? m->externos : m->exportados;
    unsigned *n = d == DIR_INTUSE ? &m->nexternos : &m->nexportados, i;
    if (!m->relocavel) return erro_montagem(m, "INTUSE/INTDEF exigem --relocavel");
    if ((d == DIR_INTUSE && *l->operando) || (d == DIR_INTDEF && *l->rotulo) ||
        strlen(nome) >= ASM_NOME || !nome_valido(nome))
        return erro_montagem(m, "use SIMBOLO INTUSE ou INTDEF SIMBOLO (um por linha)");
    for (i=0;i<*n;++i) if (!strcmp(lista[i],nome))
        return erro_montagem(m,"declaracao duplicada: %s",nome);
    if (*n == ASM_SIMBOLOS) return erro_montagem(m,"limite de declaracoes");
    strcpy(lista[(*n)++],nome);
    return 1;
}

int validar_exportados(Montagem *m) {
    unsigned i,j;
    for (i=0;i<m->nexternos;++i) {
        for (j=0;j<m->nsimbolos;++j) if (!strcmp(m->externos[i],m->simbolos[j].nome))
            return erro_montagem(m,"simbolo externo tambem definido localmente: %s",m->externos[i]);
    }
    for (i=0;i<m->nexportados;++i) {
        for (j=0;j<m->nsimbolos;++j) if (!strcmp(m->exportados[i],m->simbolos[j].nome)) break;
        if (j==m->nsimbolos) return erro_montagem(m,"INTDEF sem definicao: %s",m->exportados[i]);
    }
    return 1;
}

/* Soma/subtracao: o valor inicial contem apenas parcelas locais. Cada uso
 * externo e cada parcela local relativa vira um ajuste independente. */
static int expressao(Montagem *m,const char *p,unsigned lc,int32_t *valor,
                     int *relativo,int *externo,int registrar,unsigned addr,unsigned bits) {
    int sinal=1,rel=0,ext=0; int64_t total=0;
    while (isspace((unsigned char)*p)) ++p;
    if (*p=='+' || *p=='-') sinal=*p++=='-'?-1:1;
    for (;;) {
        char termo[ASM_OPERANDO]; unsigned n=0,i; int32_t v=0; int r=0,ex=0;
        while (isspace((unsigned char)*p)) ++p;
        while (*p && *p!='+' && *p!='-' && !isspace((unsigned char)*p)) {
            if (n+1==sizeof termo) return erro_montagem(m,"termo longo demais");
            termo[n++]=*p++;
        }
        termo[n]=0;
        if (!n) return erro_montagem(m,"expressao invalida");
        for (i=0;i<m->nexternos;++i) if (!strcmp(termo,m->externos[i])) {ex=1;break;}
        if (!ex && !avaliar(m,termo,lc,10,&v,&r)) return 0;
        total+=(int64_t)sinal*v; rel+=sinal*r; ext|=ex;
        if (registrar && (ex || r)) {
            Ajuste *a;
            if (m->najustes==ASM_AJUSTES) return erro_montagem(m,"limite de ajustes");
            a=&m->ajustes[m->najustes++]; a->endereco=addr; a->nibbles=bits; a->sinal=sinal;
            strcpy(a->simbolo,ex?termo:"@");
        }
        while (isspace((unsigned char)*p)) ++p;
        if (!*p) break;
        if (*p!='+' && *p!='-') return erro_montagem(m,"expressao invalida");
        sinal=*p++=='-'?-1:1;
    }
    if (total<INT32_MIN || total>INT32_MAX || (!ext && rel!=0 && rel!=1))
        return erro_montagem(m,"expressao fora do limite ou relatividade invalida");
    *valor=(int32_t)total; *relativo=rel; *externo=ext;
    return 1;
}

int avaliar_ligacao(Montagem *m,const char *texto,unsigned lc,
                    int32_t *v,int *rel,int *ext) {
    *ext=0;
    if (!m->relocavel) return avaliar(m,texto,lc,10,v,rel);
    return expressao(m,texto,lc,v,rel,ext,0,0,0);
}
int registrar_ajustes(Montagem *m,const char *texto,unsigned lc,unsigned addr,unsigned bits) {
    int32_t v; int r,e;
    if (!m->relocavel) return 1;
    return expressao(m,texto,lc,&v,&r,&e,1,addr,bits);
}
