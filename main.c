/*
 * main.c - janela principal do simulador SIC/XE em Raylib.
 * Suporta .asm, .obj, .rel, .rbm e multiplos .rel via drag-and-drop com endereco de carga.
 */
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memview.h"
#include "programa.h"
#include "raylib.h"
#include "sicxe.h"

#define LARGURA      1000
#define ALTURA       680
#define NUM_REGS     9
#define LOG_MAX      200
#define LOG_LINHA    320
#define LOG_VISIVEIS 6
#define INTERVALO_S  0.15f
#define MAX_ARQ_DROP 32

static const char *NOMES[NUM_REGS] = {"A", "X", "L", "B", "S", "T", "F", "PC", "SW"};

static const Rectangle AREA_MEM   = {280, 82, 710, 410};
static const Rectangle CAIXA_CARGA = {425, 10, 88, 36};
static const Rectangle CAIXA_END   = {615, 10, 88, 36};

typedef struct {
    Maquina *m;
    int carregado;
    int parado;
    unsigned passos;
    uint8_t imagem_inicial[MEM_TAMANHO];
    uint32_t entrada_inicial;
    char caminhos[MAX_ARQ_DROP][1024];
    unsigned ncaminhos;
    int executando;
    float acumulado;
    uint32_t mem_inicio;
    char antes[NUM_REGS][16];
    int tem_antes;
    char log[LOG_MAX][LOG_LINHA];
    int log_n;
    int caixa_ativa;            /* 0=nenhuma, 1=Mem(hex), 2=Carga(hex) */
    char caixa[8];
    int caixa_n;
    char caixa_carga[8];
    int caixa_carga_n;
} App;

/* ---------- utilitarios ---------- */

static void log_texto(App *a, const char *texto) {
    if (a->log_n == LOG_MAX) {
        memmove(a->log[0], a->log[1], (size_t)(LOG_MAX - 1) * LOG_LINHA);
        a->log_n--;
    }
    snprintf(a->log[a->log_n++], LOG_LINHA, "%s", texto);
}

static const char *nome_modo_carga(ModoCarga modo) {
    switch (modo) {
        case CAR_MODO_ABSOLUTO:           return "Absoluto";
        case CAR_MODO_RELOCADOR:          return "Relocador";
        case CAR_MODO_LIGADOR_CARREGADOR: return "Carregador Ligador (2 passagens)";
        case CAR_MODO_BINARIO_CRU:        return "Binario cru";
        default:                          return "Desconhecido";
    }
}

static unsigned obter_endereco_carga(const App *a) {
    if (a->caixa_carga_n == 0) return CAR_ENDERECO_AUTO;
    return (unsigned)strtoul(a->caixa_carga, NULL, 16);
}

static void valor_reg(const Maquina *m, int i, char *buf, size_t n) {
    switch (i) {
        case 0: snprintf(buf, n, "%06X", (unsigned)(m->A & MASK24)); break;
        case 1: snprintf(buf, n, "%06X", (unsigned)(m->X & MASK24)); break;
        case 2: snprintf(buf, n, "%06X", (unsigned)(m->L & MASK24)); break;
        case 3: snprintf(buf, n, "%06X", (unsigned)(m->B & MASK24)); break;
        case 4: snprintf(buf, n, "%06X", (unsigned)(m->S & MASK24)); break;
        case 5: snprintf(buf, n, "%06X", (unsigned)(m->T & MASK24)); break;
        case 6: snprintf(buf, n, "%012llX", (unsigned long long)(m->F & MASK48)); break;
        case 7: snprintf(buf, n, "%06X", (unsigned)(m->PC & MASK24)); break;
        default: snprintf(buf, n, "%06X", (unsigned)(m->SW & MASK24)); break;
    }
}

static void guardar_registradores(App *a) {
    for (int i = 0; i < NUM_REGS; i++) valor_reg(a->m, i, a->antes[i], sizeof a->antes[i]);
    a->tem_antes = 1;
}

static void esquecer_mudancas(App *a) {
    a->tem_antes = 0;
    memview_esquecer_mudancas();
}

/* ---------- acoes ---------- */

static int exige_programa(App *a) {
    if (!a->carregado) {
        log_texto(a, "Carregue um programa primeiro (arraste o arquivo para a janela).");
        return 0;
    }
    if (a->parado) {
        log_texto(a, "Execucao encerrada. Use Reiniciar ou Recarregar.");
        return 0;
    }
    return 1;
}

static int dar_passo(App *a) {
    char desc[LOG_LINHA - 16] = "";

    guardar_registradores(a);
    memview_antes_do_passo(a->m);

    int r = sim_passo(a->m, desc, sizeof desc);
    a->passos++;
    if (r == SIM_ERRO) {
        char msg[LOG_LINHA];
        snprintf(msg, sizeof msg, "ERRO: %s", desc);
        log_texto(a, msg);
    } else if (desc[0] != '\0') {
        log_texto(a, desc);
    }
    if (r != SIM_OK) {
        a->executando = 0;
        a->parado = r == SIM_FIM ? 1 : -1;
    }
    return r;
}

static void registrar_detalhes_carga(App *a, const ResultadoCarga *info) {
    char linha[LOG_LINHA];
    snprintf(linha, sizeof linha,
             "Modo: %s | Base: %06X | Tam: %u B | Relocacoes: %u | PC: %06X",
             nome_modo_carga(info->modo), info->inicio, info->tamanho_total,
             info->nrelocacoes_total, info->entrada);
    log_texto(a, linha);

    for (unsigned i = 0; i < info->nsegmentos; ++i) {
        const SegmentoCarregado *seg = &info->segmentos[i];
        snprintf(linha, sizeof linha,
                 "  Seg %-6.6s: START=%06X -> BASE=%06X (TAM=%u, DELTA=%+" PRId64 ")",
                 seg->nome, seg->origem, seg->base, seg->tamanho, seg->delta);
        log_texto(a, linha);
    }
}

static void carregar_arquivos(App *a, const char *const *lista, unsigned qtd) {
    char erro[320] = "";
    char msg[LOG_LINHA];
    char copia_caminhos[MAX_ARQ_DROP][1024];
    const char *ptrs[MAX_ARQ_DROP];

    if (qtd == 0) return;
    if (qtd > MAX_ARQ_DROP) qtd = MAX_ARQ_DROP;

    for (unsigned i = 0; i < qtd; ++i) {
        if (strlen(lista[i]) >= sizeof copia_caminhos[i]) {
            log_texto(a, "ERRO: caminho muito longo.");
            return;
        }
        strcpy(copia_caminhos[i], lista[i]);
        ptrs[i] = copia_caminhos[i];
    }

    ResultadoCarga *info = calloc(1, sizeof *info);
    if (!info) {
        log_texto(a, "ERRO: memoria insuficiente.");
        return;
    }

    a->executando = 0;
    unsigned base_solicitada = obter_endereco_carga(a);
    int ok = programa_carregar_multiplos(a->m, ptrs, qtd, base_solicitada,
                                         info, erro, sizeof erro);
    if (ok == 0) {
        a->ncaminhos = qtd;
        for (unsigned i = 0; i < qtd; ++i) strcpy(a->caminhos[i], copia_caminhos[i]);

        memcpy(a->imagem_inicial, a->m->mem, a->m->mem_tam);
        a->entrada_inicial = a->m->PC;
        a->carregado = 1;
        a->parado = 0;
        a->passos = 0;
        a->acumulado = 0;
        a->log_n = 0;

        /* Posiciona a grade de memoria diretamente na base carregada */
        a->mem_inicio = info->inicio & ~(uint32_t)(MEMVIEW_COLUNAS - 1);
        snprintf(a->caixa, sizeof a->caixa, "%06X", (unsigned)(a->mem_inicio & MASK24));
        a->caixa_n = (int)strlen(a->caixa);
        memview_definir_regiao(info->ocupado, sizeof info->ocupado);

        if (qtd == 1) {
            snprintf(msg, sizeof msg, "Pronto: %s", GetFileName(copia_caminhos[0]));
            SetWindowTitle(TextFormat("Simulador SIC/XE - %s", GetFileName(copia_caminhos[0])));
        } else {
            snprintf(msg, sizeof msg, "Pronto: %u modulos ligados (%s + ...)",
                     qtd, GetFileName(copia_caminhos[0]));
            SetWindowTitle(TextFormat("Simulador SIC/XE - %u modulos (.rel)", qtd));
        }
        log_texto(a, msg);
        registrar_detalhes_carga(a, info);
        esquecer_mudancas(a);
    } else {
        snprintf(msg, sizeof msg, "ERRO ao carregar: %s", erro);
        log_texto(a, msg);
    }

    free(info);
}

static void recarregar_atual(App *a) {
    if (a->ncaminhos == 0) return;
    const char *ptrs[MAX_ARQ_DROP];
    for (unsigned i = 0; i < a->ncaminhos; ++i) ptrs[i] = a->caminhos[i];
    carregar_arquivos(a, ptrs, a->ncaminhos);
}

static void resetar(App *a) {
    char erro[128];
    a->executando = 0;
    if (!a->carregado) { log_texto(a, "Carregue um programa primeiro."); return; }
    if (sim_carregar_imagem(a->m, a->imagem_inicial, sizeof a->imagem_inicial,
                            a->entrada_inicial, erro, sizeof erro)) {
        log_texto(a, erro); return;
    }
    a->parado = 0;
    a->passos = 0;
    a->acumulado = 0;
    a->log_n = 0;
    esquecer_mudancas(a);
    log_texto(a, "-- programa restaurado: registradores e memoria --");
}

static void aplicar_endereco(App *a) {
    unsigned long v = a->caixa_n > 0 ? strtoul(a->caixa, NULL, 16) : 0;
    if (v >= a->m->mem_tam) {
        char msg[96];
        snprintf(msg, sizeof msg, "Endereco fora da memoria (maximo %06X).", (unsigned)(a->m->mem_tam - 1));
        log_texto(a, msg);
        return;
    }
    a->mem_inicio = (uint32_t)v & ~(uint32_t)(MEMVIEW_COLUNAS - 1);
}

static void aplicar_carga(App *a) {
    if (a->caixa_carga_n > 0) {
        unsigned long v = strtoul(a->caixa_carga, NULL, 16);
        if (v >= a->m->mem_tam) {
            char msg[96];
            snprintf(msg, sizeof msg, "Base de carga invalida (maximo %06X).", (unsigned)(a->m->mem_tam - 1));
            log_texto(a, msg);
            return;
        }
    }
    if (a->ncaminhos > 0) recarregar_atual(a);
}

/* ---------- entrada (teclado, mouse, arquivos) ---------- */

static void tratar_entrada(App *a) {
    Vector2 mouse = GetMousePosition();

    if (IsFileDropped()) {
        FilePathList arquivos = LoadDroppedFiles();
        if (arquivos.count > 0) {
            carregar_arquivos(a, (const char *const *)arquivos.paths, (unsigned)arquivos.count);
        }
        UnloadDroppedFiles(arquivos);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mouse, CAIXA_END)) a->caixa_ativa = 1;
        else if (CheckCollisionPointRec(mouse, CAIXA_CARGA)) a->caixa_ativa = 2;
        else a->caixa_ativa = 0;
    }

    if (a->caixa_ativa == 1) {
        int c;
        while ((c = GetCharPressed()) > 0) {
            if (c < 128 && isxdigit(c) && a->caixa_n < 6) {
                a->caixa[a->caixa_n++] = (char)toupper(c);
                a->caixa[a->caixa_n] = '\0';
            }
        }
    } else if (a->caixa_ativa == 2) {
        int c;
        while ((c = GetCharPressed()) > 0) {
            if (c < 128 && isxdigit(c) && a->caixa_carga_n < 6) {
                a->caixa_carga[a->caixa_carga_n++] = (char)toupper(c);
                a->caixa_carga[a->caixa_carga_n] = '\0';
            }
        }
    }

    int tecla;
    while ((tecla = GetKeyPressed()) != 0) {
        if (a->caixa_ativa == 1) {
            if (tecla == KEY_BACKSPACE && a->caixa_n > 0) a->caixa[--a->caixa_n] = '\0';
            if (tecla == KEY_ENTER || tecla == KEY_KP_ENTER) {
                aplicar_endereco(a);
                a->caixa_ativa = 0;
            }
        } else if (a->caixa_ativa == 2) {
            if (tecla == KEY_BACKSPACE && a->caixa_carga_n > 0) a->caixa_carga[--a->caixa_carga_n] = '\0';
            if (tecla == KEY_ENTER || tecla == KEY_KP_ENTER) {
                aplicar_carga(a);
                a->caixa_ativa = 0;
            }
        } else if (tecla == KEY_SPACE) {
            a->executando = 0;
            if (exige_programa(a)) dar_passo(a);
        }
        if (tecla == KEY_F5 && a->ncaminhos > 0) recarregar_atual(a);
    }

    float roda = GetMouseWheelMove();
    if (roda != 0.0f && CheckCollisionPointRec(mouse, AREA_MEM)) {
        long novo = (long)a->mem_inicio - (long)(roda * 3 * MEMVIEW_COLUNAS);
        long maximo = (long)a->m->mem_tam - MEMVIEW_COLUNAS;
        if (novo < 0) novo = 0;
        if (novo > maximo) novo = maximo;
        a->mem_inicio = (uint32_t)novo & ~(uint32_t)(MEMVIEW_COLUNAS - 1);
    }

    if (a->executando) {
        a->acumulado += GetFrameTime();
        if (a->acumulado >= INTERVALO_S) {
            a->acumulado = 0.0f;
            if (dar_passo(a) != SIM_OK) a->executando = 0;
        }
    }
}

/* ---------- desenho ---------- */

static int botao(Rectangle r, const char *texto, int destacado) {
    int sobre = CheckCollisionPointRec(GetMousePosition(), r);
    Color fundo = sobre ? (Color){70, 110, 190, 255} : (Color){55, 85, 150, 255};
    if (destacado) fundo = (Color){190, 110, 40, 255};

    DrawRectangleRec(r, fundo);
    DrawRectangleLinesEx(r, 1, LIGHTGRAY);
    int w = MeasureText(texto, 18);
    DrawText(texto, (int)(r.x + (r.width - (float)w) / 2), (int)(r.y + (r.height - 18) / 2), 18, WHITE);
    return sobre && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

static void desenhar_caixa_hex(Rectangle r, const char *texto, const char *placeholder, int ativa) {
    DrawRectangleRec(r, WHITE);
    DrawRectangleLinesEx(r, ativa ? 2 : 1, ativa ? ORANGE : GRAY);
    if (texto[0] != '\0') {
        DrawText(texto, (int)r.x + 8, (int)r.y + 9, 18, BLACK);
    } else if (placeholder) {
        DrawText(placeholder, (int)r.x + 8, (int)r.y + 9, 18, GRAY);
    }
    if (ativa && ((int)(GetTime() * 2) % 2 == 0)) {
        int w = MeasureText(texto, 18);
        DrawRectangle((int)r.x + 10 + w, (int)r.y + 8, 2, 20, BLACK);
    }
}

static void desenhar_barra(App *a) {
    if (botao((Rectangle){10, 10, 82, 36}, "Passo", 0)) {
        a->executando = 0;
        if (exige_programa(a)) dar_passo(a);
    }
    if (botao((Rectangle){100, 10, 104, 36}, a->executando ? "Pausar" : "Executar", a->executando)) {
        if (a->executando) {
            a->executando = 0;
        } else if (exige_programa(a)) {
            a->executando = 1;
            a->acumulado = INTERVALO_S;
        }
    }
    if (botao((Rectangle){212, 10, 96, 36}, "Reiniciar", 0)) resetar(a);

    DrawText("Carga (hex):", 322, 20, 15, LIGHTGRAY);
    desenhar_caixa_hex(CAIXA_CARGA, a->caixa_carga, "AUTO", a->caixa_ativa == 2);

    DrawText("Mem (hex):", 525, 20, 15, LIGHTGRAY);
    desenhar_caixa_hex(CAIXA_END, a->caixa, "000000", a->caixa_ativa == 1);

    if (botao((Rectangle){715, 10, 130, 36}, "Recarregar", 0) && a->ncaminhos > 0)
        recarregar_atual(a);

    DrawText("F5: recarregar", 855, 20, 14, GRAY);
}

static void desenhar_registradores(App *a) {
    DrawText("Registradores", 10, 60, 18, LIGHTGRAY);
    DrawRectangle(10, 82, 260, 326, (Color){24, 26, 33, 255});
    DrawRectangleLines(10, 82, 260, 326, GRAY);

    for (int i = 0; i < NUM_REGS; i++) {
        char atual[16];
        valor_reg(a->m, i, atual, sizeof atual);
        int mudou = a->tem_antes && strcmp(atual, a->antes[i]) != 0;

        int y = 82 + 14 + i * 34;
        Rectangle caixa = {80, (float)y, 175, 26};
        DrawText(NOMES[i], 24, y + 3, 20, WHITE);
        DrawRectangleRec(caixa, mudou ? (Color){255, 235, 130, 255} : (Color){245, 245, 245, 255});
        DrawRectangleLinesEx(caixa, 1, GRAY);
        DrawText(atual, (int)caixa.x + 8, y + 3, 20, BLACK);
    }
    const char *status = !a->carregado ? "Sem programa" : a->parado == 1 ? "Finalizado" :
        a->parado == -1 ? "Erro de execucao" : a->executando ? "Executando" : "Pausado / pronto";
    DrawText(status, 10, 422, 18, a->parado == -1 ? ORANGE : LIGHTGRAY);
    DrawText(TextFormat("Passos: %u", a->passos), 10, 447, 16, LIGHTGRAY);
    DrawText("Arraste .asm/.obj/.rel/.rbm", 10, 474, 13, GRAY);
}

static void desenhar_memoria(App *a) {
    int linhas = memview_linhas_visiveis(AREA_MEM);
    uint32_t fim = a->mem_inicio + (uint32_t)linhas * MEMVIEW_COLUNAS - 1;
    if (fim >= a->m->mem_tam) fim = (uint32_t)a->m->mem_tam - 1;

    char titulo[96];
    snprintf(titulo, sizeof titulo, "Memoria %06X - %06X  |  alocado: ciano, mudou: amarelo, PC: azul",
             (unsigned)a->mem_inicio, (unsigned)fim);
    DrawText(titulo, (int)AREA_MEM.x, 60, 17, LIGHTGRAY);
    memview_desenhar(a->m, AREA_MEM, a->mem_inicio);
}

static void desenhar_log(App *a) {
    DrawText("Execucao / Carga", 10, 500, 18, LIGHTGRAY);
    DrawRectangle(10, 522, 980, 148, (Color){24, 26, 33, 255});
    DrawRectangleLines(10, 522, 980, 148, GRAY);

    int primeira = a->log_n > LOG_VISIVEIS ? a->log_n - LOG_VISIVEIS : 0;
    BeginScissorMode(12, 524, 976, 144);
    for (int i = primeira; i < a->log_n; i++) {
        DrawText(a->log[i], 20, 530 + (i - primeira) * 22, 17, (Color){200, 210, 220, 255});
    }
    EndScissorMode();
}

int main(int argc, char **argv) {
    App a;
    memset(&a, 0, sizeof a);

    a.m = sim_criar();
    if (!a.m) {
        fprintf(stderr, "Falha ao criar a maquina (memoria insuficiente?)\n");
        return 1;
    }
    strcpy(a.caixa, "000000");
    a.caixa_n = 6;

    InitWindow(LARGURA, ALTURA, "Simulador SIC/XE");
    if (!IsWindowReady()) { sim_destruir(a.m); return 1; }
    SetTargetFPS(60);

    log_texto(&a, "Pronto. Defina Carga (hex) e arraste .asm, .obj, .rel (1 ou mais) ou .rbm.");
    if (argc > 1) {
        carregar_arquivos(&a, (const char *const *)(argv + 1), (unsigned)(argc - 1));
    } else {
        char exemplo[4096];
        snprintf(exemplo, sizeof exemplo, "%sexemplos/soma.asm", GetApplicationDirectory());
        const char *padrao[1] = {exemplo};
        carregar_arquivos(&a, padrao, 1);
    }

    while (!WindowShouldClose()) {
        tratar_entrada(&a);

        BeginDrawing();
        ClearBackground((Color){30, 32, 40, 255});
        desenhar_barra(&a);
        desenhar_registradores(&a);
        desenhar_memoria(&a);
        desenhar_log(&a);
        EndDrawing();
    }

    CloseWindow();
    memview_liberar();
    sim_destruir(a.m);
    return 0;
}
