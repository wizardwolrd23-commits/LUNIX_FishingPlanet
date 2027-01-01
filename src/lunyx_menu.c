#include "lunyx_menu.h"

#define TOGGLE(name) { name, LUNYX_OPTION_TOGGLE, false }
#define DISPLAY(name) { name, LUNYX_OPTION_DISPLAY, false }
#define ACTION(name) { name, LUNYX_OPTION_ACTION, false }

static LunyxOption player[] = {
    DISPLAY("Player Name"),
    DISPLAY("Player Level"),
    DISPLAY("Player Status"),
    DISPLAY("Current Location")
};

static LunyxOption money_xp[] = {
    DISPLAY("Current Cash"),
    DISPLAY("Current Credits"),
    DISPLAY("XP Progress"),
    DISPLAY("XP To Next Level"),
    TOGGLE("Catch Reward Monitor"),
    TOGGLE("Earnings Tracker")
};

static LunyxOption fish_control[] = {
    DISPLAY("Fish Stamina"),
    DISPLAY("Fish Force"),
    DISPLAY("Fish Speed"),
    DISPLAY("Fish Mass"),
    DISPLAY("Fish Length"),
    DISPLAY("Fish AI State"),
    DISPLAY("Fish Hook State")
};

static LunyxOption fishing_assistance[] = {
    TOGGLE("Bite Indicator"),
    TOGGLE("Bite Timer"),
    TOGGLE("Fish Distance"),
    TOGGLE("Fish Direction"),
    TOGGLE("Water Depth Display"),
    TOGGLE("Landing Net Distance")
};

static LunyxOption rod_reel[] = {
    DISPLAY("Line Tension"),
    DISPLAY("Drag Setting"),
    DISPLAY("Reel Speed"),
    DISPLAY("Rod Load"),
    DISPLAY("Line Strength"),
    DISPLAY("Equipment Durability")
};

static LunyxOption inventory[] = {
    DISPLAY("Selected Bait"),
    DISPLAY("Bait Quantity"),
    DISPLAY("Selected Hook"),
    DISPLAY("Rod Information"),
    DISPLAY("Reel Information"),
    DISPLAY("Keepnet Capacity")
};

static LunyxOption statistics[] = {
    DISPLAY("Total Catches"),
    DISPLAY("Biggest Fish"),
    DISPLAY("Longest Fish"),
    DISPLAY("Heaviest Fish"),
    DISPLAY("Total Earnings"),
    DISPLAY("Total XP Earned"),
    ACTION("Reset Session Statistics")
};

static LunyxOption environment[] = {
    DISPLAY("Water Temperature"),
    DISPLAY("Weather"),
    DISPLAY("Wind Speed"),
    DISPLAY("Wind Direction"),
    DISPLAY("Time of Day"),
    DISPLAY("Water Depth")
};

static LunyxOption settings[] = {
    TOGGLE("Show HUD"),
    TOGGLE("Show Notifications"),
    ACTION("Save Configuration"),
    ACTION("Reset Configuration")
};

static LunyxSection sections[] = {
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

#define SECTION_COUNT (sizeof(sections) / sizeof(sections[0]))

void lunyx_menu_init(LunyxMenu *menu)
{
    if (!menu) return;

    menu->visible = false;
    menu->selected_section = 0;
    menu->selected_option = 0;
}

const LunyxSection *lunyx_menu_sections(size_t *count)
{
    if (count) *count = SECTION_COUNT;
    return sections;
}

const LunyxOption *lunyx_menu_selected_option(const LunyxMenu *menu)
{
    if (!menu || menu->selected_section >= SECTION_COUNT)
        return NULL;

    const LunyxSection *section = &sections[menu->selected_section];

    if (menu->selected_option >= section->option_count)
        return NULL;

    return &section->options[menu->selected_option];
}

void lunyx_menu_input(LunyxMenu *menu, LunyxInput input)
{
    if (!menu) return;

    if (input == LUNYX_INPUT_TOGGLE_MENU) {
        menu->visible = !menu->visible;
        return;
    }

    if (!menu->visible) return;

    LunyxSection *section = &sections[menu->selected_section];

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
            if (menu->selected_section + 1 < SECTION_COUNT) {
                menu->selected_section++;
                menu->selected_option = 0;
            }
            break;

        case LUNYX_INPUT_CONFIRM: {
            LunyxOption *option =
                &section->options[menu->selected_option];

            if (option->type == LUNYX_OPTION_TOGGLE)
                option->enabled = !option->enabled;
            break;
        }

        case LUNYX_INPUT_BACK:
            menu->selected_option = 0;
            break;

        default:
            break;
    }
}
