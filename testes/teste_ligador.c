#include "ligacao/ligador.h"
#include "montagem/montador.h"
#include "montagem/macros.h"
#include "sicxe.h"
#include <stdlib.h>
#include <string.h>

static unsigned total,falhas;
#define CHECK(x,msg) do {++total;if(!(x)){++falhas;printf("FALHA linha %d: %s\n",__LINE__,msg);}}while(0)
static unsigned word(const uint8_t *p) {return ((unsigned)p[0]<<16)|((unsigned)p[1]<<8)|p[2];}
static int montar_texto(Montagem *m,const char *s,int rel) {
    FILE *f=tmpfile(); int ok;
    if(!f) return 0;
    fputs(s,f);rewind(f);ok=rel?montar_relocavel(f,m):montar(f,m);fclose(f);return ok;
}
static int salvar(const char *path,const char *s) {
    FILE *f=fopen(path,"wx"); int ok;
    if(!f) return 0;
    ok=fputs(s,f)>=0; if(fclose(f)) ok=0; return ok;
}
static int objeto(const char *path,Montagem *m) {
    FILE *f=fopen(path,"wx");int ok;
    if(!f) return 0;
    ok=escrever_objeto(f,m);if(fclose(f))ok=0;return ok;
}
static int montar_arquivo(Montagem *m,const char *path) {
    FILE *f=fopen(path,"r");int ok;
    if(!f)return 0;
    ok=montar_relocavel(f,m);fclose(f);return ok;
}
static const char *const paths[]={"teste_ligador_a.tmp","teste_ligador_b.tmp"};
static const char *const bad[]={"teste_ligador_invalido.tmp"};
static const char *const out="teste_ligador_saida.tmp";
/* Arquivos temporarios criados por esta execucao; main remove apenas estes. */
typedef struct { int a,b,bad,out; } Criados;
/* Executa as verificacoes; retorna cedo se uma pre-condicao falhar. */
static void verificar(Ligacao *l,Montagem *m,Maquina *maq,Criados *criou) {
    char erro[320]; FILE *f; unsigned bases[]={0,0x300,0x600};
    CHECK(montar_com_macros_relocavel("exemplos/macros_aninhadas.asm",m,erro,sizeof erro),"macros antes da montagem relocavel");
    CHECK(m->relocavel && m->bytes>0,"integrador entrega objeto relocavel");
    CHECK(montar_com_macros_relocavel("exemplos/ligacao/principal.asm",m,erro,sizeof erro),"integrador monta principal com INTUSE/INTDEF");
    CHECK(m->relocavel && m->nexternos==1 && m->nexportados==2,"tabelas de uso/definicao");
    CHECK(m->najustes==7,"campos de relocacao principal");
    criou->a=objeto(paths[0],m);CHECK(criou->a,"salva principal");
    CHECK(montar_arquivo(m,"exemplos/ligacao/rotina.asm"),"montagem rotina");
    CHECK(m->najustes==2,"relocacao local e uso externo na rotina");
    criou->b=objeto(paths[1],m);CHECK(criou->b,"salva rotina");
    if(!criou->a || !criou->b)return;
    for(unsigned b=0;b<3;++b) {
        unsigned base=bases[b];int r=SIM_OK;
        CHECK(ligar(paths,2,base,l),"liga em base diferente");
        if(*l->erro){printf("%s\n",l->erro);continue;}
        CHECK(l->inicio==base && l->entrada==base && l->tamanho==48,"posicionamento dos modulos");
        CHECK((word(l->imagem+base+1)&0xFFFFF)==base+31,"JSUB externo recebe endereco final");
        CHECK(l->imagem[base+1]==0x10,"preserva flags formato 4");
        CHECK(word(l->imagem+base+13)==base+33,"referencia externa com constante +2");
        CHECK(word(l->imagem+base+16)==31,"externo menos local cancela carga");
        CHECK(word(l->imagem+base+19)==(0x1000000u-31),"local menos externo em WORD negativo");
        CHECK(word(l->imagem+base+22)==base,"WORD local recebe delta, nao carga duplicada");
        CHECK(word(l->imagem+base+25)==7,"EQU absoluto preservado");
        CHECK(l->imagem[base+4]==0x0F && l->imagem[base+5]==0x20 && l->imagem[base+6]==3,"PC relativo preservado");
        CHECK(!l->emitido[base+10] && !l->emitido[base+12],"reservas sem texto");
        CHECK(!sim_carregar_imagem(maq,l->imagem,sizeof l->imagem,l->entrada,erro,sizeof erro),"carrega imagem ligada");
        for(unsigned i=0;i<50 && r==SIM_OK;++i)r=sim_passo(maq,erro,sizeof erro);
        CHECK(r==SIM_FIM && maq->A==8,"executa JSUB e RSUB entre modulos");
        CHECK(word(maq->mem+base+10)==8,"STA externo e resultado principal");
    }
    CHECK(!ligar(paths,1,0,l) && strstr(l->erro,"nao resolvido"),"externo ausente rejeitado");
    {const char *dup[]={paths[0],paths[0]};CHECK(!ligar(dup,2,0,l) && strstr(l->erro,"duplicado"),"global duplicado rejeitado");}
    CHECK(!ligar(paths,2,MEM_TAMANHO-20,l),"estouro de memoria rejeitado");
    CHECK(!ligar(NULL,0,0,l),"argumentos invalidos rejeitados");
    CHECK(!montar_texto(m,"P START 0\nX INTUSE\n +LDA X\n END\n",0),"absoluto rejeita INTUSE");
    CHECK(!montar_texto(m,"P START 0\nX INTUSE\n LDA X\n END\n",1),"externo formato 3 rejeitado");
    CHECK(!montar_texto(m,"P START 0\n INTDEF AUSENTE\n J *\n END\n",1),"exportacao sem definicao rejeitada");
    CHECK(!montar_texto(m,"P START 0\nX INTUSE\nX WORD 1\n END\n",1),"externo definido localmente rejeitado");
    CHECK(montar_texto(m,"DATA START 0\n INTDEF VAL\nVAL WORD 9\n END\n",1),"modulo somente de dados");
    CHECK(montar_texto(m,"P START 0\n LDA #7\n +LDA #8\n J *\n END\n",1) && m->najustes==0,"imediatos absolutos sem relocacao");
    CHECK(montar_texto(m,"DIR START 0\n LDA FAR\n ORG 3000\nFAR WORD 5\n END\n",1) && m->najustes==1 && m->ajustes[0].nibbles==3,"endereco direto de 12 bits gera ajuste");
    criou->bad=objeto(bad[0],m);CHECK(criou->bad,"salva endereco direto");
    if(criou->bad) {
        CHECK(ligar(bad,1,0x100,l) && (word(l->imagem+0x100)&0xFFF)==3256,"reloca endereco direto de 12 bits");
        CHECK(l->imagem[0x101]==0x0C,"preserva nibble de flags formato 3");
        remove(bad[0]);criou->bad=0;
    }
    CHECK(montar_texto(m,"BAS START 0\n +LDB #FAR\n BASE FAR\n LDA FAR\n J *\n ORG 3000\nFAR WORD 5\n END\n",1) && m->najustes==1,"BASE relativa cancela delta do operando");
    criou->bad=objeto(bad[0],m);CHECK(criou->bad,"salva BASE relativa");
    if(criou->bad) {
        int r=SIM_OK;
        CHECK(ligar(bad,1,0x100,l) && l->imagem[0x105]==0x40 && l->imagem[0x106]==0,"preserva deslocamento relativo a BASE");
        CHECK(!sim_carregar_imagem(maq,l->imagem,sizeof l->imagem,l->entrada,erro,sizeof erro),"carrega exemplo BASE");
        for(unsigned i=0;i<10 && r==SIM_OK;++i)r=sim_passo(maq,erro,sizeof erro);
        CHECK(r==SIM_FIM && maq->A==5 && maq->B==3256,"executa BASE relocada");
        remove(bad[0]);criou->bad=0;
    }
    CHECK(montar_texto(m,"BSS START 0\n INTDEF AREA\nAREA RESW 10\n END\n",1),"modulo de reservas");
    criou->bad=objeto(bad[0],m);CHECK(criou->bad,"salva modulo BSS");
    if(criou->bad) {
        const char *bss[]={paths[0],paths[1],bad[0]};
        CHECK(ligar(bss,3,0x300,l) && l->tamanho==78 && !l->emitido[0x330],"reserva participa do tamanho e da TSG");
        CHECK(!ligar(bad,1,0,l),"entrada em reserva rejeitada");
        remove(bad[0]);criou->bad=0;
    }
    /* Parser estrito e validacao dos campos antes de modificar a imagem. */
    {
        const char *invalidos[]={
            "HP     000000000003\nT000000034F0000\nE000000\n",
            "SICXE-REL-1\nHP     000000000003\nT000000034F0000\nT000000014F\nE000000\n",
            "SICXE-REL-1\nHP     000000000004\nT000000034F0000\nM^000002^06^+^@\nE000000\n",
            "SICXE-REL-1\nHP     000000000003\nT000000034F0000\nM^000000^06^+^X\nE000000\n",
            "SICXE-REL-1\nHP     000000000003\nT000000034F0000\n",
            "SICXE-REL-1\nHP     000000000003\nT00000003FFFFFF\nM^000001^03^+^@\nE000000\n"
        };
        for(unsigned i=0;i<sizeof invalidos/sizeof *invalidos;++i) {
            criou->bad=salvar(bad[0],invalidos[i]);CHECK(criou->bad,"cria caso invalido");
            if(criou->bad){CHECK(!ligar(bad,1,i==5?1:0,l),"objeto invalido ou campo transbordado rejeitado");remove(bad[0]);criou->bad=0;}
        }
    }
    CHECK(montar_texto(m,"PROGA START 0050\n INTDEF PROGA\n J *\n END PROGA\n",1),"INTDEF com o proprio nome START");
    criou->bad=objeto(bad[0],m);CHECK(criou->bad,"salva modulo com INTDEF do START");
    if(criou->bad) {
        CHECK(ligar(bad,1,0x200,l) && !strcmp(l->nome,"PROGA") && l->nsimbolos==1 && l->simbolos[0].valor==0x200,"INTDEF do proprio START nao duplica na TSG");
        remove(bad[0]);criou->bad=0;
    }
    CHECK(ligar(paths,2,0x300,l),"restaura ligacao valida");
    CHECK(!strcmp(l->nome,"MAIN") && l->modulos[0].base==0x300 && l->modulos[1].base==0x31F && l->nrelocacoes_total==7,"metadados de passagem 1 e 2");
    f=fopen(out,"wx");CHECK(f!=NULL,"saida exclusiva");
    if(f){char cabecalho[32]="";criou->out=1;CHECK(escrever_ligado(f,l),"escreve objeto HTE");CHECK(!fclose(f),"fecha objeto");
        f=fopen(out,"r"); if(f){fgets(cabecalho,sizeof cabecalho,f);fclose(f);}
        CHECK(!strncmp(cabecalho,"HMAIN  000300000030",19),"cabecalho H preserva nome do modulo principal");
        CHECK(!sim_carregar(maq,out,erro,sizeof erro),"carregador absoluto aceita saida");
        CHECK(maq->PC==0x300 && (word(maq->mem+0x301)&0xFFFFF)==0x31F,"objeto carregado na base correta");}
}
int main(void) {
    Ligacao *l=calloc(1,sizeof *l); Montagem *m=calloc(1,sizeof *m);
    Maquina *maq=sim_criar(); Criados criou={0,0,0,0};
    CHECK(l && m && maq,"alocacao");
    if(l && m && maq) verificar(l,m,maq,&criou);
    if(criou.a)remove(paths[0]);
    if(criou.b)remove(paths[1]);
    if(criou.bad)remove(bad[0]);
    if(criou.out)remove(out);
    free(l);free(m);if(maq)sim_destruir(maq);
    printf("Ligador: %u verificacoes; %u falhas.\n",total,falhas);return falhas?1:0;
}
