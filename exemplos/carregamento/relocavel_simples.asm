. Fase 5 - Carregador Relocador: modulo unico, sem externos.
. O mesmo .rel carregado em 0000, 0200 ou 0500 termina com A=000008.
.   LDA @PTR   : PC-relativo (absoluto na relocacao); PTR guarda o endereco de VALOR.
.   PTR WORD   : WORD relativa (registro M de 6 nibbles).
.   +STA       : formato 4 (registro M de 5 nibbles).
.   CONST/ABS  : EQU absoluto, nunca recebe delta.
.   RESULT     : RESW, area reservada que o carregador deixa zerada.
RELSIM  START 0
CONST   EQU 3
INICIO  LDA @PTR
        ADD #CONST
        +STA RESULT
FIM     J FIM
PTR     WORD VALOR
VALOR   WORD 5
ABS     WORD CONST
RESULT  RESW 1
        END INICIO
