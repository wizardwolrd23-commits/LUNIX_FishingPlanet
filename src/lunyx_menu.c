#include "lunyx_menu.h"

#include <stdio.h>

/* Ainda nao ligadas ao jogo: ficam fora do menu. */
#define TOGGLE(name) { name, LUNYX_OPTION_TOGGLE, LUNYX_OPT_NONE }
#define DISPLAY(name) { name, LUNYX_OPTION_DISPLAY, LUNYX_OPT_NONE }
#define ACTION(name) { name, LUNYX_OPTION_ACTION, LUNYX_OPT_NONE }

/* Ligadas: aparecem no menu. */
#define TOGGLE_ID(name, id) { name, LUNYX_OPTION_TOGGLE, id }
#define DISPLAY_ID(name, id) { name, LUNYX_OPTION_DISPLAY, id }
#define ACTION_ID(name, id) { name, LUNYX_OPTION_ACTION, id }

static const LunyxOption player[] = {
    DISPLAY_ID("Player Name", LUNYX_OPT_PLAYER_NAME),
    DISPLAY_ID("Player Level", LUNYX_OPT_PLAYER_LEVEL),
    DISPLAY_ID("Player Status", LUNYX_OPT_PLAYER_STATUS),
    DISPLAY_ID("Current Location", LUNYX_OPT_LOCATION)
};

static const LunyxOption money_xp[] = {
    DISPLAY_ID("Current Cash", LUNYX_OPT_CASH),
    DISPLAY_ID("Current Credits", LUNYX_OPT_CREDITS),
    DISPLAY_ID("XP Progress", LUNYX_OPT_XP_PROGRESS),
    DISPLAY_ID("XP To Next Level", LUNYX_OPT_XP_NEXT),
    ACTION_ID("Add Cash", LUNYX_OPT_ADD_CASH),
    ACTION_ID("Add XP", LUNYX_OPT_ADD_XP),
    DISPLAY_ID("Last Edit", LUNYX_OPT_EDIT_RESULT),
    TOGGLE("Catch Reward Monitor"),
    TOGGLE("Earnings Tracker")
};

static const LunyxOption fish_control[] = {
    DISPLAY("Fish Stamina"),
    DISPLAY_ID("Fish Force", LUNYX_OPT_FISH_FORCE),
    DISPLAY_ID("Fish Speed", LUNYX_OPT_FISH_SPEED),
    DISPLAY_ID("Fish Mass", LUNYX_OPT_FISH_MASS),
    DISPLAY_ID("Fish Length", LUNYX_OPT_FISH_LENGTH),
    DISPLAY("Fish AI State"),
    DISPLAY_ID("Fish Hook State", LUNYX_OPT_FISH_HOOK)
};

static const LunyxOption fishing_assistance[] = {
    TOGGLE_ID("Bite Indicator", LUNYX_OPT_BITE_INDICATOR),
    TOGGLE_ID("Bite Timer", LUNYX_OPT_BITE_TIMER),
    TOGGLE_ID("Fish Distance", LUNYX_OPT_FISH_DISTANCE),
    TOGGLE("Fish Direction"),
    TOGGLE("Water Depth Display"),
    TOGGLE("Landing Net Distance")
};

static const LunyxOption rod_reel[] = {
    DISPLAY_ID("Line Tension", LUNYX_OPT_LINE_TENSION),
    DISPLAY_ID("Drag Setting", LUNYX_OPT_DRAG),
    DISPLAY_ID("Reel Speed", LUNYX_OPT_REEL_SPEED),
    DISPLAY_ID("Rod Load", LUNYX_OPT_ROD_LOAD),
    DISPLAY_ID("Line Strength", LUNYX_OPT_LINE_STRENGTH),
    DISPLAY_ID("Equipment Durability", LUNYX_OPT_DURABILITY)
};

static const LunyxOption inventory[] = {
    DISPLAY_ID("Selected Bait", LUNYX_OPT_BAIT),
    DISPLAY_ID("Bait Quantity", LUNYX_OPT_BAIT_COUNT),
    DISPLAY_ID("Hook / Lure", LUNYX_OPT_HOOK),
    DISPLAY_ID("Rod", LUNYX_OPT_ROD_NAME),
    DISPLAY_ID("Reel", LUNYX_OPT_REEL_NAME),
    DISPLAY_ID("Keepnet", LUNYX_OPT_KEEPNET)
};

static const LunyxOption statistics[] = {
    DISPLAY("Total Catches"),
    DISPLAY("Biggest Fish"),
    DISPLAY("Longest Fish"),
    DISPLAY("Heaviest Fish"),
    DISPLAY("Total Earnings"),
    DISPLAY("Total XP Earned"),
    ACTION("Reset Session Statistics")
};

static const LunyxOption environment[] = {
    DISPLAY_ID("Water Temperature", LUNYX_OPT_WATER_TEMP),
    DISPLAY_ID("Weather", LUNYX_OPT_WEATHER),
    DISPLAY_ID("Wind Speed", LUNYX_OPT_WIND_SPEED),
    DISPLAY_ID("Wind Direction", LUNYX_OPT_WIND_DIRECTION),
    DISPLAY_ID("Time of Day", LUNYX_OPT_TIME_OF_DAY),
    DISPLAY("Water Depth")
};

static const LunyxOption settings[] = {
    TOGGLE_ID("Show HUD", LUNYX_OPT_SHOW_HUD),
    TOGGLE_ID("Show Notifications", LUNYX_OPT_NOTIFICATIONS),
    ACTION_ID("Save Configuration", LUNYX_OPT_SAVE_CONFIG),
    ACTION_ID("Reset Configuration", LUNYX_OPT_RESET_CONFIG)
};

static const LunyxSection catalog[] = {
    { "PLAYER", player, sizeof(player) / sizeof(player[0]) },
    { "MONEY & XP", money_xp, sizeof(money_xp) / sizeof(money_xp[0]) },
    { "FISH CONTROL", fish_control, sizeof(fish_control) / sizeof(fish_control[0]) },
    { "FISHING ASSISTANCE", fishing_assistance, sizeof(fishing_assistance) / sizeof(fishing_assistance[0]) },
    { "ROD & REEL", rod_reel, sizeof(rod_reel) / sizeof(rod_reel[0]) },
    { "INVENTORY", inventory, sizeof(inventory) / sizeof(inventory[0]) },
    { "STATISTICS", statistics, sizeof(statistics) / sizeof(statistics[0]) },
    { "ENVIRONMENT", environment, sizeof(environment) / sizeof(environment[0]) },
    { "SETTINGS", settings, sizeof(settings) / sizeof(settings[0]) }
};

#define CATALOG_COUNT (sizeof(catalog) / sizeof(catalog[0]))
_Static_assert(CATALOG_COUNT <= LUNYX_MENU_MAX_SECTIONS, "Too many sections");

/* O que o menu mostra: so opcoes ligadas e secoes com ao menos uma delas.
 * Montado uma vez em lunyx_menu_init. */
static LunyxOption visible_options[LUNYX_MENU_MAX_SECTIONS]
                                  [LUNYX_MENU_MAX_OPTIONS];
static LunyxSection sections[LUNYX_MENU_MAX_SECTIONS];
static size_t section_count;

static void build_sections(void)
{
    section_count = 0;

    for (size_t i = 0; i < CATALOG_COUNT; i++) {
        LunyxOption *options = visible_options[section_count];
        size_t count = 0;

        for (size_t o = 0; o < catalog[i].option_count &&
                           count < LUNYX_MENU_MAX_OPTIONS; o++)
            if (catalog[i].options[o].id != LUNYX_OPT_NONE)
                options[count++] = catalog[i].options[o];

        if (count > 0) {
            sections[section_count].name = catalog[i].name;
            sections[section_count].options = options;
            sections[section_count].option_count = count;
            section_count++;
        }
    }
}

void lunyx_menu_init(LunyxMenu *menu)
{
    if (!menu)
        return;

    build_sections();

    menu->visible = false;
    menu->status = NULL;
    menu->selected_section = 0;
    menu->selected_option = 0;

    for (size_t section = 0; section < LUNYX_MENU_MAX_SECTIONS; section++) {
        for (size_t option = 0; option < LUNYX_MENU_MAX_OPTIONS; option++) {
            menu->option_enabled[section][option] = false;
        }
    }
}

const LunyxSection *lunyx_menu_sections(size_t *count)
{
    if (count)
        *count = section_count;

    return sections;
}

const LunyxOption *lunyx_menu_selected_option(const LunyxMenu *menu)
{
    if (!menu || menu->selected_section >= section_count)
        return NULL;

    const LunyxSection *section = &sections[menu->selected_section];

    if (menu->selected_option >= section->option_count)
        return NULL;

    return &section->options[menu->selected_option];
}

bool lunyx_menu_option_enabled(
    const LunyxMenu *menu,
    size_t section,
    size_t option
)
{
    if (!menu || section >= section_count)
        return false;

    if (option >= sections[section].option_count)
        return false;

    if (sections[section].options[option].type != LUNYX_OPTION_TOGGLE)
        return false;

    return menu->option_enabled[section][option];
}

static bool find_option(LunyxOptionId id, size_t *section, size_t *option)
{
    if (id == LUNYX_OPT_NONE)
        return false;

    for (size_t s = 0; s < section_count; s++) {
        for (size_t o = 0; o < sections[s].option_count; o++) {
            if (sections[s].options[o].id == id) {
                *section = s;
                *option = o;
                return true;
            }
        }
    }

    return false;
}

bool lunyx_menu_is_enabled(const LunyxMenu *menu, LunyxOptionId id)
{
    size_t section, option;

    return find_option(id, &section, &option) &&
           lunyx_menu_option_enabled(menu, section, option);
}

void lunyx_menu_set_enabled(LunyxMenu *menu, LunyxOptionId id, bool enabled)
{
    size_t section, option;

    if (menu && find_option(id, &section, &option))
        menu->option_enabled[section][option] = enabled;
}

static char option_values[LUNYX_OPT_COUNT][LUNYX_MENU_VALUE_SIZE];

void lunyx_menu_set_value(LunyxOptionId id, const char *value)
{
    if (id > LUNYX_OPT_NONE && id < LUNYX_OPT_COUNT)
        snprintf(option_values[id], sizeof(option_values[id]), "%s",
                 value ? value : "");
}

const char *lunyx_menu_value(LunyxOptionId id)
{
    if (id <= LUNYX_OPT_NONE || id >= LUNYX_OPT_COUNT || !option_values[id][0])
        return NULL;

    return option_values[id];
}

void lunyx_menu_set_status(LunyxMenu *menu, const char *status)
{
    if (menu)
        menu->status = status;
}

void lunyx_menu_input(LunyxMenu *menu, LunyxInput input)
{
    if (!menu)
        return;

    menu->status = NULL;

    if (input == LUNYX_INPUT_TOGGLE_MENU) {
        menu->visible = !menu->visible;
        return;
    }

    if (!menu->visible)
        return;

    if (menu->selected_section >= section_count) {
        menu->selected_section = 0;
        menu->selected_option = 0;
        return;
    }

    const LunyxSection *section = &sections[menu->selected_section];

    if (menu->selected_option >= section->option_count) {
        menu->selected_option = 0;
        return;
    }

    switch (input) {
        case LUNYX_INPUT_UP:
            if (menu->selected_option > 0)
                menu->selected_option--;
            break;

        case LUNYX_INPUT_DOWN:
            if (menu->selected_option + 1 < section->option_count)
                menu->selected_option++;
            break;

        case LUNYX_INPUT_LEFT:
            if (menu->selected_section > 0) {
                menu->selected_section--;
                menu->selected_option = 0;
            }
            break;

        case LUNYX_INPUT_RIGHT:
            if (menu->selected_section + 1 < section_count) {
                menu->selected_section++;
                menu->selected_option = 0;
            }
            break;

        case LUNYX_INPUT_CONFIRM:
            if (section->options[menu->selected_option].type ==
                LUNYX_OPTION_TOGGLE) {
                menu->option_enabled[menu->selected_section]
                                   [menu->selected_option] =
                    !menu->option_enabled[menu->selected_section]
                                         [menu->selected_option];
            }
            break;

        case LUNYX_INPUT_BACK:
            menu->selected_option = 0;
            break;

        default:
            break;
    }
}
