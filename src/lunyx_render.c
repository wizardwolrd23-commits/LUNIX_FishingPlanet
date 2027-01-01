#include "lunyx_render.h"
#include <stdio.h>

#define C_BG          0xF00A0910
#define C_PANEL       0xF0141020
#define C_PANEL_ALT   0xF01D172B
#define C_PURPLE      0xFF873CFF
#define C_PURPLE_DARK 0xFF492477
#define C_WHITE       0xFFF4F0FA
#define C_MUTED       0xFF958BA5
#define C_ON          0xFFB77AFF
#define C_OFF         0xFF77717F

#define SCREEN_W 960.0f
#define SCREEN_H 540.0f

static void draw_text(const LunyxDrawAPI *api, float x, float y,
                      float size, uint32_t color, const char *value)
{
    if (api->text)
        api->text(x, y, size, color, value);
}

static void draw_rect(const LunyxDrawAPI *api, float x, float y,
                      float w, float h, uint32_t color)
{
    if (api->rect)
        api->rect(x, y, w, h, color);
}

void lunyx_render_menu(const LunyxMenu *menu, const LunyxDrawAPI *draw)
{
    if (!menu || !draw || !menu->visible || !draw->rect || !draw->text)
        return;

    size_t section_count = 0;
    const LunyxSection *sections = lunyx_menu_sections(&section_count);

    if (!sections || menu->selected_section >= section_count)
        return;

    const LunyxSection *selected = &sections[menu->selected_section];

    draw_rect(draw, 0, 0, SCREEN_W, SCREEN_H, 0x99000000);

    /* Main window */
    draw_rect(draw, 150, 65, 660, 410, C_PURPLE_DARK);
    draw_rect(draw, 154, 69, 652, 402, C_BG);
    draw_rect(draw, 150, 65, 660, 4, C_PURPLE);

    /* Header */
    draw_rect(draw, 154, 69, 652, 54, C_PANEL);
    draw_text(draw, 174, 88, 25, C_WHITE, "LUNYX MENU");
    draw_text(draw, 690, 91, 12, C_PURPLE, "FISHING PLANET");

    /* Sidebar */
    draw_rect(draw, 164, 132, 205, 294, C_PANEL);

    for (size_t i = 0; i < section_count; i++) {
        float y = 140.0f + (float)i * 31.0f;

        if (i == menu->selected_section) {
            draw_rect(draw, 170, y - 3, 193, 27, C_PURPLE_DARK);
            draw_rect(draw, 170, y - 3, 3, 27, C_PURPLE);
        }

        draw_text(draw, 183, y + 3, 14,
                  i == menu->selected_section ? C_WHITE : C_MUTED,
                  sections[i].name);
    }

    /* Options panel */
    draw_rect(draw, 380, 132, 416, 294, C_PANEL);

    draw_text(draw, 399, 148, 17, C_PURPLE, selected->name);
    draw_rect(draw, 399, 172, 378, 2, C_PURPLE_DARK);

    for (size_t i = 0; i < selected->option_count; i++) {
        float y = 185.0f + (float)i * 36.0f;

        if (i == menu->selected_option) {
            draw_rect(draw, 391, y - 5, 394, 31, C_PANEL_ALT);
            draw_rect(draw, 391, y - 5, 3, 31, C_PURPLE);
        }

        const LunyxOption *option = &selected->options[i];

        draw_text(draw, 405, y + 3, 14,
                  i == menu->selected_option ? C_WHITE : C_MUTED,
                  option->name);

        if (option->type == LUNYX_OPTION_TOGGLE) {
            draw_text(draw, 735, y + 3, 13,
                      option->enabled ? C_ON : C_OFF,
                      option->enabled ? "ON" : "OFF");
        } else if (option->type == LUNYX_OPTION_DISPLAY) {
            draw_text(draw, 745, y + 3, 12, C_MUTED, "--");
        }
    }

    /* Footer */
    draw_rect(draw, 154, 437, 652, 30, C_PANEL);
    draw_text(draw, 174, 446, 12, C_MUTED,
              "L1 + R1  MENU");
    draw_text(draw, 345, 446, 12, C_MUTED,
              "D-PAD  NAVIGATE");
    draw_text(draw, 535, 446, 12, C_MUTED,
              "X  SELECT");
    draw_text(draw, 680, 446, 12, C_MUTED,
              "O  BACK");
}
