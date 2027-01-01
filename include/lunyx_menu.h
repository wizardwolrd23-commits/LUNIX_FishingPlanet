#ifndef LUNYX_MENU_H
#define LUNYX_MENU_H

#include <stdbool.h>
#include <stddef.h>

#define LUNYX_MENU_MAX_SECTIONS 9
#define LUNYX_MENU_MAX_OPTIONS  7

typedef enum {
    LUNYX_INPUT_NONE,
    LUNYX_INPUT_UP,
    LUNYX_INPUT_DOWN,
    LUNYX_INPUT_LEFT,
    LUNYX_INPUT_RIGHT,
    LUNYX_INPUT_CONFIRM,
    LUNYX_INPUT_BACK,
    LUNYX_INPUT_TOGGLE_MENU
} LunyxInput;

typedef enum {
    LUNYX_OPTION_TOGGLE,
    LUNYX_OPTION_DISPLAY,
    LUNYX_OPTION_ACTION
} LunyxOptionType;

/* Opcoes ja ligadas a algo real. As que ficam em LUNYX_OPT_NONE ainda nao
 * funcionam e nao aparecem no menu. */
typedef enum {
    LUNYX_OPT_NONE = 0,
    LUNYX_OPT_NOTIFICATIONS,
    LUNYX_OPT_SAVE_CONFIG,
    LUNYX_OPT_RESET_CONFIG,

    /* Dados do perfil; lunyx_game.c depende desta ordem. */
    LUNYX_OPT_PLAYER_NAME,
    LUNYX_OPT_PLAYER_LEVEL,
    LUNYX_OPT_PLAYER_STATUS,
    LUNYX_OPT_LOCATION,
    LUNYX_OPT_CASH,
    LUNYX_OPT_CREDITS,
    LUNYX_OPT_XP_PROGRESS,
    LUNYX_OPT_XP_NEXT,

    /* Dados do clima; lunyx_game.c depende desta ordem. */
    LUNYX_OPT_WATER_TEMP,
    LUNYX_OPT_WEATHER,
    LUNYX_OPT_WIND_SPEED,
    LUNYX_OPT_WIND_DIRECTION,

    LUNYX_OPT_TIME_OF_DAY,

    /* Aviso e ajudas mostrados com o menu fechado. O valor de cada uma
     * (lunyx_menu_set_value) existe so enquanto ha algo a mostrar. */
    LUNYX_OPT_BITE_INDICATOR,
    LUNYX_OPT_BITE_TIMER,
    LUNYX_OPT_FISH_DISTANCE,
    LUNYX_OPT_SHOW_HUD,

    /* Vara, linha e carretilha; lunyx_game.c depende desta ordem. */
    LUNYX_OPT_LINE_TENSION,
    LUNYX_OPT_DRAG,
    LUNYX_OPT_REEL_SPEED,
    LUNYX_OPT_ROD_LOAD,

    /* Peixe; lunyx_game.c depende desta ordem. */
    LUNYX_OPT_FISH_FORCE,
    LUNYX_OPT_FISH_SPEED,
    LUNYX_OPT_FISH_MASS,
    LUNYX_OPT_FISH_LENGTH,
    LUNYX_OPT_FISH_HOOK,

    /* Equipamento montado; lunyx_game.c depende desta ordem. */
    LUNYX_OPT_LINE_STRENGTH,
    LUNYX_OPT_DURABILITY,
    LUNYX_OPT_BAIT,
    LUNYX_OPT_BAIT_COUNT,
    LUNYX_OPT_HOOK,
    LUNYX_OPT_ROD_NAME,
    LUNYX_OPT_REEL_NAME,

    LUNYX_OPT_KEEPNET,

    /* Edicao de perfil: acoes e resultado da ultima edicao. */
    LUNYX_OPT_ADD_CASH,
    LUNYX_OPT_ADD_XP,
    LUNYX_OPT_EDIT_RESULT,
    LUNYX_OPT_COUNT
} LunyxOptionId;

#define LUNYX_MENU_VALUE_SIZE 48

typedef struct {
    const char *name;
    LunyxOptionType type;
    LunyxOptionId id;
} LunyxOption;

typedef struct {
    const char *name;
    const LunyxOption *options;
    size_t option_count;
} LunyxSection;

typedef struct {
    bool visible;
    size_t selected_section;
    size_t selected_option;

    bool option_enabled[LUNYX_MENU_MAX_SECTIONS]
                       [LUNYX_MENU_MAX_OPTIONS];

    /* Resultado da ultima ACTION, mostrado ao lado da opcao selecionada. */
    const char *status;
} LunyxMenu;

void lunyx_menu_init(LunyxMenu *menu);
void lunyx_menu_input(LunyxMenu *menu, LunyxInput input);

const LunyxSection *lunyx_menu_sections(size_t *count);
const LunyxOption *lunyx_menu_selected_option(const LunyxMenu *menu);

bool lunyx_menu_option_enabled(
    const LunyxMenu *menu,
    size_t section,
    size_t option
);

/* Acesso a uma opcao TOGGLE pelo id, onde quer que ela esteja no menu. */
bool lunyx_menu_is_enabled(const LunyxMenu *menu, LunyxOptionId id);
void lunyx_menu_set_enabled(LunyxMenu *menu, LunyxOptionId id, bool enabled);

/* Texto de uma opcao DISPLAY; NULL quando o jogo ainda nao tem o dado. */
void lunyx_menu_set_value(LunyxOptionId id, const char *value);
const char *lunyx_menu_value(LunyxOptionId id);

/* 'status' precisa ser um texto constante; some quando a selecao muda. */
void lunyx_menu_set_status(LunyxMenu *menu, const char *status);

#endif
