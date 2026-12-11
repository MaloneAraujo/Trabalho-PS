#include "ligador.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    Ligacao *l; char *fim; unsigned long base=0; FILE *f; int ok,detalhado=0,modo=0;
    const char *saida; const char *const *modulos; unsigned nmodulos;
    while(argc>1) {
        if(!strcmp(argv[1],"--detalhado")) detalhado=1;
        else if(!strcmp(argv[1],"--relocavel")) {
            if(modo) {fprintf(stderr,"Use apenas --relocavel ou --mapa-bits\n"); return 2;}
            modo=1;
        } else if(!strcmp(argv[1],"--mapa-bits")) {
            if(modo) {fprintf(stderr,"Use apenas --relocavel ou --mapa-bits\n"); return 2;}
            modo=2;
        } else break;
        ++argv; --argc;
    }
    if((!modo && argc<4) || (modo && argc<3)) {
        fprintf(stderr,"Uso: ligador [--detalhado] endereco_hex saida.obj modulo1.rel [modulo2.rel ...]\n"
                       "     ligador [--detalhado] (--relocavel|--mapa-bits) saida modulo1.rel [modulo2.rel ...]\n");
        return 2;
    }
    if(!modo) {
        errno=0; base=strtoul(argv[1],&fim,16);
        if(errno || !*argv[1] || *argv[1]=='-' || *fim || base>=MEM_TAMANHO) {
            fprintf(stderr,"Endereco de carga invalido\n"); return 2;
        }
        saida=argv[2]; modulos=(const char *const *)(argv+3); nmodulos=(unsigned)argc-3;
    } else {
        saida=argv[1]; modulos=(const char *const *)(argv+2); nmodulos=(unsigned)argc-2;
    }
    l=calloc(1,sizeof *l); if(!l) return 1;
    ok=modo ? ligar_relocavel(modulos,nmodulos,l) : ligar(modulos,nmodulos,(unsigned)base,l);
    if(!ok) {fprintf(stderr,"%s\n",l->erro);free(l);return 1;}
    f=fopen(saida,"wx");
    if(!f) {fprintf(stderr,"Saida existente ou caminho invalido: %s\n",saida);free(l);return 1;}
    ok=modo==1 ? escrever_ligado_relocavel(f,l)
      : modo==2 ? escrever_ligado_mapa_bits(f,l)
      : escrever_ligado(f,l);
    if(fclose(f)) ok=0;
    if(!ok) {remove(saida);fprintf(stderr,"Falha ao escrever objeto ligado\n");}
    else {
        printf("Ligacao em duas passagens (%s): %u modulos; carga %06X; entrada %06X; tamanho %u; relocacoes %u.\n",
               l->nome,l->nmodulos,l->inicio,l->entrada,l->tamanho,l->nrelocacoes_total);
        printf("\nPassagem 1 - Modulos alocados:\n");
        for(unsigned i=0;i<l->nmodulos;++i) {
            const ModuloLigado *m=&l->modulos[i];
            printf("  %-6s  START=%06X  BASE=%06X  TAM=%u  DELTA=%+lld\n",
                   m->nome,m->origem,m->base,m->tamanho,(long long)m->delta);
        }
        printf("\nPassagem 1 - Tabela de Simbolos Globais (TSG):\n");
        for(unsigned i=0;i<l->nsimbolos;++i)
            printf("  %-31s %08llX %c\n",l->simbolos[i].nome,
                   (unsigned long long)(uint32_t)l->simbolos[i].valor,l->simbolos[i].relativo?'R':'A');
        if(detalhado) {
            printf("\nPassagem 2 - Campos relocados/resolvidos (%u de %u):\n",
                   l->nrelocacoes,l->nrelocacoes_total);
            for(unsigned i=0;i<l->nrelocacoes;++i) {
                const RelocacaoFeita *r=&l->relocacoes[i];
                printf("  %-6s  %06X -> %06X  (%2u bits)  %06X -> %06X\n",
                       r->modulo,r->endereco_orig,r->endereco_final,4*r->nibbles,
                       r->valor_antes,r->valor_depois);
            }
            if(modo) {
                printf("\nSaida %s - Ajustes pendentes para o Carregador Relocador (%u):\n",
                       modo==1 ? "SICXE-REL-1" : "SICXE-RBM-1", l->najustes_rel);
                for(unsigned i=0;i<l->najustes_rel;++i) {
                    const AjusteRelocavel *aj=&l->ajustes_rel[i];
                    printf("  %06X  (%2u bits)  %c@\n",aj->endereco,4*aj->nibbles,aj->sinal>0?'+':'-');
                }
            }
        }
    }
    free(l); return ok?0:1;
}
