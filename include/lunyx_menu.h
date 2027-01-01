#ifndef LUNYX_MENU_H
#define LUNYX_MENU_H

#include <stdbool.h>
#include <stddef.h>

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

typedef struct {
    const char *name;
    LunyxOptionType type;
    bool enabled;
} LunyxOption;

typedef struct {
    const char *name;
    LunyxOption *options;
    size_t option_count;
} LunyxSection;

typedef struct {
    bool visible;
    size_t selected_section;
    size_t selected_option;
} LunyxMenu;

void lunyx_menu_init(LunyxMenu *menu);
void lunyx_menu_input(LunyxMenu *menu, LunyxInput input);
const LunyxSection *lunyx_menu_sections(size_t *count);
const LunyxOption *lunyx_menu_selected_option(const LunyxMenu *menu);

#endif
