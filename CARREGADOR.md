# Carregador SIC/XE (Fase 5)

O subsistema `carregamento/` leva um programa objeto do disco para a memoria de
4096 bytes da maquina SIC/XE. Ele cobre os quatro carregadores dos slides de
*Ligacao e Carga*:

| Modo (`ModoCarga`) | Entrada | Slides | O que faz |
| --- | --- | --- | --- |
| `CAR_MODO_ABSOLUTO` | `.obj` H/T/E | 7 | Carrega nos enderecos fixos do objeto; reservas `RESB`/`RESW` ficam zeradas; PC recebe a entrada do registro E. |
| `CAR_MODO_BINARIO_CRU` | binario sem cabecalho | 7 | Copia os bytes a partir de `0000` (formato da Etapa 1). |
| `CAR_MODO_RELOCADOR` | `.rel` (SICXE-REL-1) ou `.rbm` (SICXE-RBM-1) | 8-11 | Carrega em qualquer base e soma `delta = base - origem` so nos campos relativos. |
| `CAR_MODO_LIGADOR_CARREGADOR` | 1..N `.rel` | 29-30 | Liga, reloca e carrega em duas passagens direto na memoria, sem gravar `.obj`. |

O carregador **nao altera** a memoria global. Ele monta e valida um
`ResultadoCarga` (imagem, mapa de ocupacao, segmentos, relocacoes e entrada) e so
depois entrega a imagem a `sim_carregar_imagem()`. Se a carga falha, a memoria e os
registradores da maquina continuam como estavam.

## Ligador x Carregador

O enunciado da Etapa 4 define dois pares:

- **Ligador-relocador + Carregador Absoluto:** quando o endereco de carga ja e
  conhecido, `ligador.exe <carga> saida.obj ...` faz toda a relocacao e gera H/T/E fixo.
- **Ligador + Carregador Relocador:** `ligador.exe --relocavel` (ou `--mapa-bits`)
  liga a partir da base relativa `0000`, resolve todos os externos pela TSG e deixa
  so os ajustes locais (`@`). A relocacao final acontece na carga.

O **Carregador Ligador** junta os dois papeis numa ferramenta so: recebe os modulos
`.rel` e coloca o resultado ja na memoria.

## Comandos prontos

Execute na pasta do projeto (os executaveis nao sobrescrevem arquivos existentes).

```powershell
# Fluxo (a): Ligador-Relocador -> Carregador Absoluto
.\montador.exe --relocavel exemplos\ligacao\principal.asm principal.rel
.\montador.exe --relocavel exemplos\ligacao\rotina.asm rotina.rel
.\ligador.exe 0300 ligado.obj principal.rel rotina.rel
.\simulador.exe ligado.obj

# Fluxo (b): Ligador --relocavel / --mapa-bits -> Carregador Relocador
.\ligador.exe --relocavel ligado.rel principal.rel rotina.rel
.\simulador.exe --carga 0600 ligado.rel
.\ligador.exe --mapa-bits ligado.rbm principal.rel rotina.rel
.\carregador.exe --carga 0300 --detalhado --mapa ligado.rbm

# Fluxo (c): Carregador Ligador direto na memoria
.\carregador.exe --carga 0400 --detalhado principal.rel rotina.rel
.\simulador.exe --carga 0400 principal.rel rotina.rel

# Mesmo modulo em tres bases
.\montador.exe --relocavel exemplos\carregamento\relocavel_simples.asm simples.rel
.\simulador.exe --carga 0000 simples.rel
.\simulador.exe --carga 0200 simples.rel
.\simulador.exe --carga 0500 simples.rel
```

Os tres fluxos terminam com `A=000008` e `RESULT=8`. O `relocavel_simples` termina
com `A=000008` em qualquer base.

Uso do `carregador.exe`:

```text
carregador [--carga <hex>] [--detalhado] [--mapa] <arq1> [arq2 ...]
```

- `--carga`: endereco de carga em hexadecimal (padrao: origem do objeto). Para os
  objetos relocaveis, sem `--carga` o alocador escolhe o primeiro bloco livre
  alinhado (`CAR_ENDERECO_AUTO`).
- `--detalhado`: tabela de segmentos (`START`, `BASE`, `TAM`, `DELTA`) e relocacoes aplicadas.
- `--mapa`: dump da memoria ocupada.
- Varios arquivos ativam o Carregador Ligador.
- Codigos de saida: 0 = sucesso, 1 = erro de carga/arquivo, 2 = uso incorreto.

No `simulador.exe`, `--carga <hex>` e varios `.rel` sao opcionais; o uso antigo
(`simulador.exe programa.obj [limite]`) continua igual. Na GUI (`simulador-gui.exe`),
o campo **Carga (hex)** escolhe a base. Arrastar varios `.rel` juntos usa o
Carregador Ligador.

## Formatos de entrada

O parser (`car_parser_detectar_formato`) reconhece o formato pelo conteudo:

| Primeira linha / conteudo | Formato |
| --- | --- |
| `SICXE-REL-1` | Objeto relocavel (H, D, R, T, M, E); ver [LIGADOR.md](LIGADOR.md) |
| `SICXE-RBM-1` | Objeto com mapa de relocacao em bits |
| ASCII sem byte nulo comecando com `H` | Objeto absoluto H/T/E (aceita `^` como separador) |
| outro, ate 4096 bytes | Binario cru carregado em `0000` |

### SICXE-RBM-1 (mapa de relocacao em bits)

Formato didatico dos slides 9-11. Em vez de um registro M por campo, cada trecho
de texto traz uma cadeia de bits: `1` = campo relativo (recebe delta), `0` = absoluto.

```text
SICXE-RBM-1
H<nome 6><origem 6 hex><tamanho 6 hex>
T<endereco 6><tamanho 2><bytes hex>
B^<end_hex>^<largura_nibbles>^<bitmap_hex>
E<entrada 6>
```

- `end_hex`: endereco relativo do primeiro campo coberto pelo mapa.
- `largura_nibbles`: `03`, `05` ou `06` (campos de 12, 20 ou 24 bits).
- `bitmap_hex`: bits em hexadecimal, do mais significativo para o menos significativo.

`reloc_decodificar_mapa_bits()` transforma cada bit `1` numa `EntradaRelocacao`
com `via_mapa_bits = 1`. Depois disso o motor de relocacao trata esses campos
igual aos registros M. A imagem final e identica byte a byte (cenario 5 dos testes).

## O que e relocado e o que nao e

Recebem `delta`:
- endereco de 20 bits do formato 4 (`+JSUB`, `+STA`, ...);
- `WORD` com endereco relativo (24 bits, aritmetica modulo 2^24);
- endereco direto de 12 bits do formato 3 (com verificacao de overflow).

Ficam intactos: opcode, flags `nixbpe`, imediatos (`#n`), constantes `EQU`
absolutas, contagens de shift, registradores e deslocamentos PC-relativos ou
BASE-relativos (a distancia nao muda quando o programa inteiro se move).

## Estruturas e funcoes

| Arquivo | Dono | Conteudo |
| --- | --- | --- |
| `carregamento/carregador.h` | Andre | Contrato publico: `ModoCarga`, `SegmentoCarregado`, `RelocacaoCarga`, `ResultadoCarga`, `carregar_arquivo`, `carregar_modulos`. |
| `carregamento/carregador_interno.h` | Malone | `FormatoObjeto`, `EntradaRelocacao`, `ObjetoLido`, `AlocadorMemoria` e assinaturas internas. |
| `carregamento/alocador.c` | Malone | `aloc_inicializar`, `aloc_reservar_fixo`, `aloc_reservar_auto` (First-Fit com alinhamento), `aloc_espaco_livre_total`. Atomico: em erro o alocador nao muda. |
| `carregamento/carregador_parser.h/.c` | Gabriel Silveira | `car_parser_detectar_formato`, `car_parser_ler_arquivo`: valida H/T/E, REL-1, RBM-1 e binario cru, com numero da linha no erro. |
| `carregamento/relocador.c` | Gabriel Britto | `reloc_aplicar_modulo` (delta, sinal, campos de 3/5/6 nibbles, overflow) e `reloc_decodificar_mapa_bits`. |
| `ligacao/ligador.c/.h`, `ligacao/main.c` | Gabriel Britto | Opcoes `--relocavel` e `--mapa-bits` do `ligador.exe`. |
| `carregamento/carregador_absoluto.c` | Joao Victor | `executar_carga_absoluta`. |
| `carregamento/carregador_relocador.c` | Joao Victor | `executar_carga_relocavel`. |
| `carregamento/carregador.c`, `carregamento/main.c` | Andre | Despacho por formato, Carregador Ligador em duas passagens e CLI `carregador.exe`. |
| `sicxe.h`, `sim_real.c`, `main_cli.c` | Andre | `sim_carregar` passa a usar `carregar_arquivo`; novas `sim_carregar_em` e `sim_carregar_modulos`; `--carga` no `simulador.exe`. |
| `programa.c/.h`, `main.c`, `memview.c/.h` | Vitor | `programa_carregar_em`, `programa_carregar_multiplos`, campo Carga (hex) e destaque da regiao alocada. |
| `Makefile`, `compilar.ps1` | Vitor | Alvo `carregador.exe` e novas baterias. |
| `testes/teste_carregador.c`, `testes/teste_cli_carregador.ps1`, `exemplos/carregamento/` | Yago | Testes integrados, exemplos e esta documentacao. |

`ResultadoCarga` e grande (tres vetores de 4096 bytes mais as tabelas): aloque
com `calloc`. As funcoes publicas retornam 1 em sucesso e 0 em erro, com a
mensagem em `saida->erro`.

## Limites

- Memoria: 4096 bytes (`MEM_TAMANHO`). Todo segmento precisa caber em `0000..0FFF`.
- Ate 32 segmentos (`CAR_MAX_SEGMENTOS`) e 1024 relocacoes registradas (`CAR_MAX_RELOCACOES`).
- Campos relocaveis de 3, 5 ou 6 nibbles. Overflow em 12 ou 20 bits e erro;
  `WORD` usa aritmetica de 24 bits.
- O Carregador Relocador recusa modulo com externo pendente. Para varios modulos,
  use o Carregador Ligador ou `ligador.exe --relocavel`.
- Arquivos gravados pelas ferramentas usam modo `"wx"`, entao nada existente e sobrescrito.

## Exemplos

| Arquivo | Uso |
| --- | --- |
| `exemplos/carregamento/relocavel_simples.asm` | Modulo unico com `LDA @PTR` (PC-relativo), `WORD` relativa, `+STA` (formato 4), `EQU` absoluto e `RESW`. Termina com `A=000008` em qualquer base. |
| `exemplos/ligacao/principal.asm` + `rotina.asm` | Os tres fluxos (a), (b) e (c). |
| `exemplos/soma.obj`, `enderecamento.obj` | Carregador Absoluto. |

## Testes

```powershell
.\compilar.ps1 -Testar
powershell -NoProfile -ExecutionPolicy Bypass -File testes\teste_cli_carregador.ps1
```

A matriz da Secao 8 fica dividida assim:

| # | Cenario | Onde |
| --- | --- | --- |
| 1 | `soma.obj` e `enderecamento.obj` (absoluto, RESW zerada, A=000008) | `teste_carregador.c` |
| 2 | Binario cru e `exemplo.obj` (retrocompatibilidade) | `teste_carregador.c` |
| 3 | `.rel` em 0000, 0200 e 0500 | `teste_carregador.c` e CLI |
| 4 | `ligador --relocavel` em 0100 e 0600 | CLI |
| 5 | `ligador --mapa-bits` em 0300, identico aos registros M | CLI |
| 6 | Carregador Ligador em 0400 (A=000008, RESULT=8) | `teste_carregador.c` e CLI |
| 7 | Opcodes, `nixbpe` e EQU preservados (CONST = 7) | `teste_carregador.c` |
| 8 | `CAR_ENDERECO_AUTO` | `teste_carregador.c` |
| 9 | Carga alem de 4096 bytes | `teste_carregador.c` e CLI |
| 10 | Externo nao resolvido no Relocador | `teste_carregador.c` e CLI |
| 11 | Overflow em campo de 12 bits | `teste_carregador.c` |
| 12 | `objeto_invalido.obj`, `sem_registro_e.obj` | `teste_carregador.c` e CLI |
| 13 | Regressao das 11 baterias das Fases 1-4 | CLI |

Observacao: `exemplo.obj` da raiz e um objeto H/T/E. O binario cru do cenario 2 e
gerado pelo proprio teste.
