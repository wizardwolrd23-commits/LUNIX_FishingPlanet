#include <assert.h>
#include <stdio.h>
#include "lunyx_menu.h"

int main(void)
{
    LunyxMenu menu;
    size_t count = 0;

    lunyx_menu_init(&menu);

    const LunyxSection *sections = lunyx_menu_sections(&count);

    assert(count == 9);
    assert(!menu.visible);
    assert(menu.selected_section == 0);

    lunyx_menu_input(&menu, LUNYX_INPUT_TOGGLE_MENU);
    assert(menu.visible);

    lunyx_menu_input(&menu, LUNYX_INPUT_RIGHT);
    assert(menu.selected_section == 1);

    const LunyxOption *option = lunyx_menu_selected_option(&menu);
    assert(option != NULL);

    lunyx_menu_input(&menu, LUNYX_INPUT_DOWN);
    lunyx_menu_input(&menu, LUNYX_INPUT_DOWN);
    lunyx_menu_input(&menu, LUNYX_INPUT_DOWN);
    lunyx_menu_input(&menu, LUNYX_INPUT_DOWN);

    option = lunyx_menu_selected_option(&menu);
    assert(option != NULL);

    lunyx_menu_input(&menu, LUNYX_INPUT_TOGGLE_MENU);
    assert(!menu.visible);

    printf("PASS: %zu sections; menu navigation and visibility work.\n",
           count);

    for (size_t i = 0; i < count; i++)
        printf("%zu. %s (%zu options)\n",
               i + 1, sections[i].name, sections[i].option_count);

    return 0;
}
