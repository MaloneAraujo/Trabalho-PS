#ifndef MEMVIEW_H
#define MEMVIEW_H

#include <stddef.h>
#include "raylib.h"
#include "sicxe.h"

#define MEMVIEW_COLUNAS 16 /* bytes por linha */

/* Guarda uma copia da memoria antes de cada sim_passo para destacar alteracoes. */
void memview_antes_do_passo(const Maquina *m);

/* Apaga os destaques de "o que mudou" (ao carregar programa ou resetar). */
void memview_esquecer_mudancas(void);
void memview_liberar(void);

/* Define o mapa de bytes ocupados pelo programa carregado (destaque sutil na grade). */
void memview_definir_regiao(const uint8_t *ocupado, size_t tam);

/* Quantas linhas de MEMVIEW_COLUNAS bytes cabem na area. */
int memview_linhas_visiveis(Rectangle area);

/* Desenha a memoria dentro de area, a partir do endereco inicio. */
void memview_desenhar(const Maquina *m, Rectangle area, uint32_t inicio);

#endif
