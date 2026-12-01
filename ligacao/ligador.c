#include "ligador.h"
#include "montagem/montador.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char nome[7], externos[ASM_SIMBOLOS][ASM_NOME];
    unsigned origem, tamanho, base, entrada, nexternos, ndefs, najustes;
    SimboloGlobal defs[ASM_SIMBOLOS];
    Ajuste ajustes[ASM_AJUSTES];
    uint8_t texto[MEM_TAMANHO], usado[MEM_TAMANHO];
} Modulo;

static int erro(Ligacao *l,const char *fmt,...) {
    va_list ap; va_start(ap,fmt); vsnprintf(l->erro,sizeof l->erro,fmt,ap); va_end(ap); return 0;
}
static int hex(const char *p,unsigned n,unsigned *v) {
    unsigned i,r=0;
    if (!n || n>8) return 0;
    for(i=0;i<n;++i) {
        unsigned char c=(unsigned char)p[i]; unsigned d;
        if(c>='0' && c<='9') d=c-'0';
        else if(c>='A' && c<='F') d=c-'A'+10;
        else if(c>='a' && c<='f') d=c-'a'+10;
        else return 0;
        r=(r<<4)|d;
    }
    *v=r; return 1;
}
static int nome(const char *s) {
    if(strlen(s)>=ASM_NOME || (!isalpha((unsigned char)*s) && *s!='_')) return 0;
    while(*++s) if(!isalnum((unsigned char)*s) && *s!='_') return 0;
    return 1;
}
static int campos(char *s,char **v,unsigned max) {
    unsigned n=0; char *p=s;
    for(;;) {
        char *fim;
        if(n==max || !*p) return 0;
        v[n++]=p; fim=strchr(p,'^');
        if(!fim) return (int)n;
        *fim=0; p=fim+1;
    }
}
static int declarado(const Modulo *m,const char *s) {
    unsigned i;
    for(i=0;i<m->nexternos;++i) if(!strcmp(m->externos[i],s)) return 1;
    return 0;
}
/* Le os registros do arquivo ja aberto. Retorna 1 se o objeto e valido e 0
 * no primeiro registro invalido; *linha indica onde a leitura parou. */
static int ler_registros(FILE *f,Modulo *m,unsigned *linha) {
    char s[1024]; int header=0,fim=0;
    *linha=0;
    while(fgets(s,sizeof s,f)) {
        size_t n=strlen(s); unsigned a,b,i; char *v[5]; int nc;
        ++*linha;
        if(n==sizeof s-1 && s[n-1]!='\n') return 0;
        while(n && (s[n-1]=='\n' || s[n-1]=='\r')) s[--n]=0;
        if(*linha==1) {if(strcmp(s,"SICXE-REL-1")) return 0; continue;}
        if(fim) return 0;
        if(!header) {
            if(n!=19 || s[0]!='H' || !hex(s+7,6,&m->origem) || !hex(s+13,6,&m->tamanho)) return 0;
            memcpy(m->nome,s+1,6); m->nome[6]=0;
            for(i=6;i && m->nome[i-1]==' ';--i) m->nome[i-1]=0;
            if(!nome(m->nome) || !m->tamanho || m->origem>=MEM_TAMANHO || m->tamanho>MEM_TAMANHO-m->origem) return 0;
            header=1; continue;
        }
        if(s[0]=='T') {
            if(n<9 || !hex(s+1,6,&a) || !hex(s+7,2,&b) || !b || b>30 || n!=9+2*b ||
               a<m->origem || a>m->origem+m->tamanho || b>m->origem+m->tamanho-a) return 0;
            for(i=0;i<b;++i) {
                unsigned byte;
                if(m->usado[a+i] || !hex(s+9+2*i,2,&byte)) return 0;
                m->usado[a+i]=1; m->texto[a+i]=(uint8_t)byte;
            }
        } else if(s[0]=='E') {
            if(n!=7 || !hex(s+1,6,&m->entrada) || m->entrada<m->origem ||
               m->entrada>=m->origem+m->tamanho) return 0;
            fim=1;
        } else {
            nc=campos(s,v,5);
            if(nc==4 && !strcmp(v[0],"D")) {
                SimboloGlobal *d;
                if(m->ndefs==ASM_SIMBOLOS || !nome(v[1]) || strlen(v[2])!=8 || !hex(v[2],8,&a) ||
                   (strcmp(v[3],"R") && strcmp(v[3],"A"))) return 0;
                d=&m->defs[m->ndefs++]; strcpy(d->nome,v[1]); d->relativo=*v[3]=='R';
                if(d->relativo && (a<m->origem || a>m->origem+m->tamanho)) return 0;
                d->valor = a<=0x7FFFFFFFu ? (int64_t)a : (int64_t)a-4294967296LL;
            } else if(nc==2 && !strcmp(v[0],"R")) {
                if(m->nexternos==ASM_SIMBOLOS || !nome(v[1]) || declarado(m,v[1])) return 0;
                strcpy(m->externos[m->nexternos++],v[1]);
            } else if(nc==5 && !strcmp(v[0],"M")) {
                Ajuste *aj;
                if(m->najustes==ASM_AJUSTES || strlen(v[1])!=6 || !hex(v[1],6,&a) ||
                   strlen(v[2])!=2 || !hex(v[2],2,&b) || (b!=3 && b!=5 && b!=6) ||
                   (strcmp(v[3],"+") && strcmp(v[3],"-")) || (strcmp(v[4],"@") && !nome(v[4]))) return 0;
                aj=&m->ajustes[m->najustes++]; aj->endereco=a; aj->nibbles=b;
                aj->sinal=*v[3]=='+'?1:-1; strcpy(aj->simbolo,v[4]);
            } else return 0;
        }
    }
    return !ferror(f) && fim;
}
static int ler(const char *path,Modulo *m,Ligacao *l) {
    FILE *f=fopen(path,"r"); unsigned linha; int ok;
    if(!f) return erro(l,"Nao foi possivel abrir %s",path);
    ok=ler_registros(f,m,&linha);
    fclose(f);
    if(!ok) return erro(l,"Objeto relocavel invalido: %s, linha %u",path,linha);
    for(linha=0;linha<m->najustes;++linha) {
        const Ajuste *a=&m->ajustes[linha]; unsigned bytes=(a->nibbles+1)/2,i,j;
        if(a->endereco<m->origem || a->endereco>=m->origem+m->tamanho ||
           bytes>m->origem+m->tamanho-a->endereco ||
           (strcmp(a->simbolo,"@") && !declarado(m,a->simbolo)))
            return erro(l,"Ajuste invalido em %s",path);
        for(i=0;i<bytes;++i) if(!m->usado[a->endereco+i]) return erro(l,"Ajuste em reserva de memoria: %s",path);
        for(j=0;j<linha;++j) {
            const Ajuste *b=&m->ajustes[j];
            if(a->endereco==b->endereco && a->nibbles==b->nibbles) continue;
            if(a->endereco<b->endereco+(b->nibbles+1)/2 && b->endereco<a->endereco+bytes)
                return erro(l,"Campos de ajuste sobrepostos: %s",path);
        }
    }
    return 1;
}

static int global(Ligacao *l,const char *s) {
    unsigned i;
    for(i=0;i<l->nsimbolos;++i) if(!strcmp(l->simbolos[i].nome,s)) return (int)i;
    return -1;
}
static int adicionar(Ligacao *l,SimboloGlobal d) {
    if(global(l,d.nome)>=0) return erro(l,"Simbolo global duplicado: %s",d.nome);
    if(l->nsimbolos==LIG_SIMBOLOS) return erro(l,"Limite de simbolos globais");
    l->simbolos[l->nsimbolos++]=d; return 1;
}
/* Passagem 1: posicionar segmentos consecutivos e construir a TSG. */
static int passagem1(const char *const *paths,unsigned n,Modulo *m,Ligacao *l) {
    unsigned i,j,proximo=l->inicio;
    for(i=0;i<n;++i) {
        SimboloGlobal d;
        ModuloLigado *ml=&l->modulos[i];
        if(!ler(paths[i],&m[i],l)) return 0;
        if(m[i].tamanho>MEM_TAMANHO-proximo) return erro(l,"Modulos nao cabem na memoria de %u bytes",MEM_TAMANHO);
        m[i].base=proximo; proximo+=m[i].tamanho;
        strcpy(ml->nome,m[i].nome); ml->origem=m[i].origem; ml->base=m[i].base;
        ml->tamanho=m[i].tamanho; ml->delta=(int64_t)m[i].base-(int64_t)m[i].origem;
        strcpy(d.nome,m[i].nome); d.valor=m[i].base; d.relativo=1;
        if(!adicionar(l,d)) return 0;
        for(j=0;j<m[i].ndefs;++j) {
            d=m[i].defs[j];
            if(d.relativo) d.valor+=ml->delta;
            if(!strcmp(d.nome,m[i].nome) && d.relativo && d.valor==(int64_t)m[i].base) continue;
            if(!adicionar(l,d)) return 0;
        }
    }
    strcpy(l->nome,m[0].nome);
    l->tamanho=proximo-l->inicio; l->entrada=m[0].base+m[0].entrada-m[0].origem;
    if(!m[0].usado[m[0].entrada]) return erro(l,"Entrada do primeiro modulo aponta para reserva de memoria");
    for(i=0;i<n;++i) for(j=0;j<m[i].nexternos;++j)
        if(global(l,m[i].externos[j])<0) return erro(l,"Simbolo externo nao resolvido: %s",m[i].externos[j]);
    return 1;
}
/* Passagem 2: copiar texto e resolver cada campo usando a TSG e os usos.
 * Ajustes no mesmo campo sao somados antes da verificacao de alcance. */
static int passagem2(Modulo *m,unsigned n,Ligacao *l) {
    unsigned i,j,k;
    for(i=0;i<n;++i) {
        Modulo *s=&m[i];
        for(j=0;j<s->tamanho;++j) if(s->usado[s->origem+j]) {
            l->imagem[s->base+j]=s->texto[s->origem+j]; l->emitido[s->base+j]=1;
        }
        for(j=0;j<s->najustes;++j) {
            Ajuste *a=&s->ajustes[j]; unsigned addr=a->endereco,bytes=(a->nibbles+1)/2;
            unsigned campo=0,mask=(1u<<(4*a->nibbles))-1u,dest=s->base+addr-s->origem;
            unsigned antes,depois;
            int64_t valor;
            for(k=0;k<j;++k) if(s->ajustes[k].endereco==addr) break;
            if(k<j) continue;
            for(k=0;k<bytes;++k) campo=(campo<<8)|s->texto[addr+k];
            antes=campo & mask;
            valor=antes;
            for(k=j;k<s->najustes;++k) if(s->ajustes[k].endereco==addr) {
                Ajuste *uso=&s->ajustes[k];
                int64_t parcela=!strcmp(uso->simbolo,"@") ? (int64_t)s->base-s->origem
                                : l->simbolos[global(l,uso->simbolo)].valor;
                valor+=uso->sinal*parcela;
            }
            /* WORD usa aritmetica de 24 bits; enderecos nao podem transbordar. */
            if(a->nibbles!=6 && (valor<0 || valor>mask)) return erro(l,"Endereco fora do campo de %u bits em %s:%06X",4*a->nibbles,s->nome,addr);
            depois=(unsigned)valor & mask;
            if(l->nrelocacoes<LIG_RELOCACOES) {
                RelocacaoFeita *rf=&l->relocacoes[l->nrelocacoes++];
                strcpy(rf->modulo,s->nome); rf->endereco_orig=addr; rf->endereco_final=dest;
                rf->nibbles=a->nibbles; rf->valor_antes=antes; rf->valor_depois=depois;
            }
            ++l->nrelocacoes_total;
            campo=(campo & ~mask)|depois;
            for(k=bytes;k>0;--k) {l->imagem[dest+k-1]=(uint8_t)campo; campo>>=8;}
        }
    }
    return 1;
}
int ligar(const char *const *paths,unsigned n,unsigned carga,Ligacao *l) {
    Modulo *m; int ok;
    if(!l) return 0;
    memset(l,0,sizeof *l);
    if(!paths || !n || n>LIG_MODULOS || carga>=MEM_TAMANHO) return erro(l,"Parametros de ligacao invalidos");
    for(unsigned i=0;i<n;++i) if(!paths[i]) return erro(l,"Caminho de modulo invalido");
    m=calloc(n,sizeof *m);
    if(!m) return erro(l,"Memoria insuficiente");
    l->inicio=carga; l->nmodulos=n;
    ok=passagem1(paths,n,m,l) && passagem2(m,n,l);
    free(m); return ok;
}
int escrever_ligado(FILE *f,const Ligacao *l) {
    unsigned p,n,i;
    if(!f || !l || *l->erro || !l->tamanho) return 0;
    fprintf(f,"H%-6s%06X%06X\n",*l->nome ? l->nome : "LIGADO",l->inicio,l->tamanho);
    for(p=l->inicio;p<l->inicio+l->tamanho;) {
        if(!l->emitido[p]) {++p;continue;}
        for(n=0;n<30 && p+n<l->inicio+l->tamanho && l->emitido[p+n];++n) {}
        fprintf(f,"T%06X%02X",p,n);
        for(i=0;i<n;++i) fprintf(f,"%02X",l->imagem[p+i]);
        fputc('\n',f); p+=n;
    }
    fprintf(f,"E%06X\n",l->entrada); return !ferror(f);
}
