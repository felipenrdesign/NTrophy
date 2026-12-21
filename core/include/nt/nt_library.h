/*
 * nt_library.h - Modelo do gerenciador (M4): jogos encontrados, conjuntos e
 * troféus obtidos, num formato pronto para as telas.
 *
 * Portável: o gerenciador (PSP) e o simulador de host enchem o modelo com o
 * que leram do Memory Stick e chamam as funções daqui. Sem E/S.
 */
#ifndef NT_LIBRARY_H
#define NT_LIBRARY_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_set.h"
#include "nt/nt_trophy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_LIB_MAX_GAMES 128
#define NT_LIB_DESC_MAX  128

/* De onde o jogo veio. */
enum {
    NT_GF_SAVE  = 1u << 0,   /* tem pasta em PSP/SAVEDATA */
    NT_GF_INDEX = 1u << 1,   /* está no index.dat */
    NT_GF_SET   = 1u << 2    /* o .set foi lido */
};

typedef struct {
    char serial[NT_SERIAL_MAX];
    char title[NT_SET_TITLE_MAX];
    uint32_t game_id;        /* 0 = sem associação com o RA */
    uint32_t flags;          /* NT_GF_* */
    uint32_t total;          /* conquistas no .set */
    uint32_t earned;
    uint32_t points_total;
    uint32_t points_earned;
    uint32_t pending;        /* obtidos e ainda não enviados ao RA */
    uint8_t by_tier[4];      /* obtidos por tier: bronze, prata, ouro, platina */
    uint64_t last_unlock;    /* RTC do último desbloqueio (0 = nenhum) */
    int platinum;
} nt_lib_game_t;

typedef struct {
    nt_lib_game_t games[NT_LIB_MAX_GAMES];
    uint32_t count;
    uint32_t saves_seen;     /* pastas de save lidas */
} nt_library_t;

void nt_lib_init(nt_library_t *lib);

/*
 * Pasta de save: o nome começa com o serial (9 caracteres, como
 * "ULUS10160DATA00"). title vem do PARAM.SFO da pasta (pode ser NULL).
 * Pastas que não parecem de jogo (nome sem 4 letras + 5 dígitos) e a do
 * próprio NTrophy são ignoradas. Retorna o índice do jogo, ou -1.
 */
int nt_lib_add_save(nt_library_t *lib, const char *dir_name, const char *title);

/* Linhas "I" do index.dat: liga serial a game_id. */
void nt_lib_apply_index(nt_library_t *lib, const char *index, size_t len);

/*
 * Conjunto lido: total de conquistas e pontos, e o título do jogo no RA se
 * o jogo ainda não tinha nome. set_buf tem len + 1 bytes e é alterado.
 */
void nt_lib_apply_set(nt_library_t *lib, uint32_t game_id, char *set_buf, size_t len);

/* Troféus do TROPHY.BIN já carregados: progresso, tiers, pendentes e datas. */
void nt_lib_apply_trophies(nt_library_t *lib, const nt_trophy_rec_t *recs, uint32_t count);

/* Ordem da tela inicial: com conjunto primeiro, depois último desbloqueio, depois nome. */
void nt_lib_sort(nt_library_t *lib);

/* Índice do jogo com o game_id, ou -1. */
int nt_lib_find_game(const nt_library_t *lib, uint32_t game_id);

/* Totais para o cabeçalho (estilo "nível" do PS3). */
typedef struct {
    uint32_t games_with_set;
    uint32_t trophies;
    uint32_t by_tier[4];
    uint32_t points;
    uint32_t pending;
} nt_lib_totals_t;

nt_lib_totals_t nt_lib_totals(const nt_library_t *lib);

/* Detalhe de um jogo: as conquistas do .set com o estado de cada uma. */
typedef struct {
    uint32_t id;
    uint16_t points;
    uint8_t tier;
    uint8_t flags;           /* NT_TF_* do registro, se obtido */
    int earned;
    uint64_t unlock_rtc;
    char title[NT_SET_TITLE_MAX];
    char desc[NT_LIB_DESC_MAX];
    char badge[NT_SET_BADGE_MAX];
} nt_lib_ach_t;

enum { NT_FILTER_ALL = 0, NT_FILTER_EARNED = 1, NT_FILTER_LOCKED = 2 };

/*
 * Preenche out com as conquistas do .set (set_buf com len + 1 bytes, é
 * alterado), cruzadas com os troféus, na ordem do arquivo e segundo o
 * filtro. Retorna quantas foram escritas.
 */
uint32_t nt_lib_game_detail(char *set_buf, size_t len, const nt_trophy_rec_t *recs, uint32_t count,
                            int filter, nt_lib_ach_t *out, uint32_t cap);

/* Os n troféus mais recentes (Platina incluída), do mais novo para o mais velho. */
uint32_t nt_lib_recent(const nt_trophy_rec_t *recs, uint32_t count, uint32_t *out_idx, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif /* NT_LIBRARY_H */
