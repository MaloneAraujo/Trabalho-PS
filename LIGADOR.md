# Ligador-relocador SIC/XE em duas passagens

Implementacao em C para a modalidade com endereco de carga conhecido. Recebe
modulos montados separadamente e produz um unico objeto absoluto H/T/E,
compativel com o carregador do simulador. A modalidade que deixa a relocacao
final para um carregador relocador nao faz parte desta etapa.

## Exemplo completo no Windows

Abra o PowerShell na raiz do projeto. GCC/MinGW e necessario para compilar:

```powershell
.\compilar.ps1
.\montador.exe --relocavel exemplos\ligacao\principal.asm principal.rel
.\montador.exe --relocavel exemplos\ligacao\rotina.asm rotina.rel
.\ligador.exe --detalhado 0300 ligado.obj principal.rel rotina.rel
.\simulador.exe ligado.obj
```

A opcao `--detalhado` e opcional: sem ela, o ligador exibe o resumo dos modulos
alocados na Passagem 1 e a Tabela de Simbolos Globais (TSG); com `--detalhado`,
tambem lista cada campo relocado/resolvido na Passagem 2. O registro `H` do
objeto ligado preserva o nome do modulo principal.

O endereco `0300` e hexadecimal. O exemplo deve terminar com `A=000008`,
`PC=00031C` e a palavra `RESULT`, em `00030A`, com valor 8. O modulo principal
ocupa 31 bytes; a rotina comeca em `00031F` e ocupa 17 bytes. Os START originais
sao `0100` e `0200`: ambos sao substituidos pelo posicionamento escolhido.

Para abrir o resultado na interface existente:

```powershell
.\simulador-gui.exe ligado.obj
```

Tambem e possivel arrastar `ligado.obj` para a janela. Os comandos de montagem
e ligacao sao executados no terminal; nao foram adicionados botoes de ligacao.
Um arquivo `.rel` ainda nao e executavel e deve passar pelo ligador.

Arquivos de saida existentes nunca sao sobrescritos. Para repetir, escolha
novos nomes. Sem `--relocavel`, o montador continua produzindo objetos absolutos
como antes. O processamento de macros continua ocorrendo antes da montagem,
com publicacao de `MASMAPRG.ASM` no diretorio corrente.

## Duas passagens

1. `passagem1`, em `ligacao/ligador.c`, le e valida os modulos, reserva espacos
   consecutivos e constroi a Tabela de Simbolos Globais (TSG). Acrescenta os
   nomes dos modulos e os simbolos exportados. Rejeita nomes duplicados,
   referencias sem definicao e programas que nao cabem na memoria.
2. `passagem2` copia os bytes e resolve os campos indicados pelas tabelas de
   uso e pelos ajustes locais. Os ajustes de um mesmo campo sao somados antes
   da verificacao do resultado. Os bits de opcode e flags sao preservados.

Para cada modulo:

```text
delta = endereco final do modulo - START original
simbolo relativo final = valor original + delta
simbolo absoluto final = valor original
```

O endereco de entrada vem do END do primeiro modulo. Esse modulo deve conter
o programa principal e sua entrada deve apontar para texto emitido. Modulos
posteriores podem conter somente dados ou reservas. Reservas ocupam espaco,
sem gerar registros de texto; o carregador absoluto zera essas posicoes.

## Declaracoes e campos relocaveis

As diretivas seguem a grafia apresentada nos slides:

```asm
ROTINA INTUSE
       INTDEF RESULT
```

`INTUSE` declara um nome externo no campo de rotulo, sem operando. `INTDEF`
recebe um simbolo definido localmente, sem rotulo. Cada linha declara um nome.
Os simbolos sao normalizados para maiusculas pelo parser do montador.

- Referencias externas em instrucoes exigem formato 4: `+JSUB ROTINA`,
  `+LDA DADO`, `+STA RESULT`. A parcela local inicial de um endereco deve ser
  nao negativa; diferencas negativas podem ser representadas em WORD.
- WORD admite expressoes com soma/subtracao de simbolos locais, externos e
  constantes, por exemplo `ROTINA+2`, `ROTINA-INICIO` e `INICIO-ROTINA`.
  O resultado e representado em 24 bits, inclusive valores negativos.
- Campos diretos locais de 12 bits e campos de 20 bits recebem ajustes quando
  relativos. Um endereco que transborde o campo e rejeitado pelo ligador.
- Deslocamentos relativos ao PC nao recebem ajustes, pois alvo e PC se movem
  juntos. O mesmo vale para BASE e alvo com a mesma relatividade. A carga do
  registrador B continua sendo responsabilidade do programa (`+LDB #ALVO`).
- Constantes imediatas, opcodes, registradores e simbolos EQU absolutos nao
  recebem o delta de carga. EQU/ORG/BASE/reservas/END nao aceitam externos.

## Formato de entrada: SICXE-REL-1

O PDF descreve tabelas e algoritmo, sem fixar uma serializacao de arquivo.
Foi adotado um formato textual versionado proprio do projeto. Ele nao deve
ser confundido com compatibilidade geral com objetos SIC/XE de outras ferramentas.
Cada arquivo representa um modulo, identificado por seu rotulo START unico.

```text
SICXE-REL-1
HMAIN  00010000001F
D^RESULT^0000010A^R
D^CONST^00000007^A
R^ROTINA
T...                 (mesmo formato de texto hexadecimal H/T/E existente)
M^000101^05^+^ROTINA
E000100
```

A linha `T...` acima e apenas ilustrativa, nao uma entrada literal valida.

| Registro | Conteudo |
|---|---|
| H | Nome de 6 caracteres, START de 6 hex e tamanho de 6 hex. |
| D | Nome exportado, valor de 8 hex e modo R (relativo) ou A (absoluto). |
| R | Nome externo declarado. |
| T | Endereco de 6 hex, quantidade de 2 hex e ate 30 bytes em hexadecimal. |
| M | Endereco do campo, tamanho em meios bytes (03/05/06), sinal +/-, nome. |
| E | Endereco de entrada original de 6 hex. |

Em M, `@` significa o delta local, em vez de um nome externo. Campos de 3 ou
5 meios bytes comecam no nibble baixo do byte indicado; o nibble alto pertence
as flags e e preservado. Campos de 6 meios bytes representam uma WORD inteira.
Valores D absolutos usam a representacao de 32 bits do montador, incluindo EQU
negativo. Nomes de simbolos tem ate 31 caracteres.

O parser valida comprimentos, hexadecimal, limites, registros H/E, referencias,
texto sobreposto, ajustes em reservas e campos de ajuste sobrepostos.
Objetos absolutos antigos sao recusados como entrada: eles perderam as
informacoes necessarias para uma relocacao segura. Devem ser remontados.

Limites: 32 modulos, 2048 simbolos globais, 1024 definicoes/referencias e 4096
parcelas de ajuste por modulo, alem dos 4096 bytes de memoria do simulador.

## Arquivos

| Arquivo | Responsabilidade |
|---|---|
| `montagem/ligacao.c` | Declaracoes, expressoes externas e registro dos ajustes. |
| `montagem/passos.c` | Codificacao e selecao dos campos que precisam de relocacao. |
| `montagem/objeto.c` | Emissao dos objetos absolutos ou relocaveis. |
| `montagem/macro_montador.c` | Macros antes de ambos os modos de montagem. |
| `ligacao/ligador.h` | API publica e resultado da ligacao. |
| `ligacao/ligador.c` | Leitura, TSG, duas passagens e escrita absoluta. |
| `ligacao/main.c` | CLI e protecao dos arquivos de saida. |
| `testes/teste_ligador.c` | Montagem, ligacao, relocacao, execucao e erros. |
| `testes/teste_cli_ligador.ps1` | Fluxo completo pelo terminal e preservacao de arquivos. |

## Validacao

```powershell
mingw32-make all teste
.\compilar.ps1 -Testar -VerificarOverflow
powershell -NoProfile -ExecutionPolicy Bypass -File testes\teste_cli_ligador.ps1
```

A validacao automatizada executa o mesmo programa nas bases 0000, 0300 e 0600,
com START originais distintos, chamada/retorno entre modulos, referencias locais
e externas, WORD negativa, constante absoluta, reserva e carregamento H/T/E.
Tambem cobre relocacao direta de 12 bits e enderecamento por BASE.

Resultados locais em 23/11/2026: compilacao dos executaveis pelo Makefile e
PowerShell sem avisos; 93 verificacoes do ligador sem falhas. Regressao:
montador 114, ponte 19, ponte com macros 24, instrucoes 72, integracao do
simulador 57, parser de macros 45, tabela 13, expansao 27 e integracao parcial
de macros 14 passaram em execucoes separadas.

A suite completa foi interrompida pelo Controle de Aplicativos do Windows,
que bloqueou alguns executaveis de forma intermitente. O script de CLI do
ligador tambem encontrou esse bloqueio; seu fluxo nao e declarado aprovado.
Os 93 testes em C cobrem o fluxo das APIs ate a execucao no simulador e a
leitura do objeto pelo carregador. A janela grafica e os testes de overflow
nao foram validados nesta etapa.
