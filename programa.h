#ifndef PROGRAMA_H
#define PROGRAMA_H

#include "carregador.h"
#include "sicxe.h"

/* Ponte independente da Raylib:
 * - .asm monta em memoria com macros;
 * - .obj, .rel, .rbm e binarios usam o subsistema carregador/ligador;
 * - em erro, preserva o estado anterior da maquina.
 * Retorno: 0=sucesso, -1=erro. */
int programa_carregar(Maquina *m, const char *caminho, char *erro, size_t tamanho);

int programa_carregar_em(Maquina *m, const char *caminho, unsigned endereco_carga,
                         ResultadoCarga *info, char *erro, size_t tamanho);

int programa_carregar_multiplos(Maquina *m, const char *const *caminhos,
                                unsigned quantidade, unsigned endereco_carga,
                                ResultadoCarga *info, char *erro, size_t tamanho);

#endif
