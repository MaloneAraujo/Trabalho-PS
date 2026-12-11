#ifndef CARREGADOR_PARSER_H
#define CARREGADOR_PARSER_H

#include <stddef.h>
#include "carregador_interno.h"

/* Detecta o formato pelo conteudo do arquivo. */
FormatoObjeto car_parser_detectar_formato(const char *caminho);

/* Le e valida um objeto. Retorna 1 em sucesso e 0 em erro. */
int car_parser_ler_arquivo(const char *caminho, ObjetoLido *obj, char *erro, size_t erro_tam);

#endif
