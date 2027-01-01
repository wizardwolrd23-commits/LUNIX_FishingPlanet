#include <stdio.h>
#include <string.h>

#include "lunyx_render.h"

/* Cores (AARRGGBB). Formas arredondadas precisam de cor opaca (FF). */
#define C_OK          0xFF4ADE80
#define C_ERROR       0xFFF87171
#define C_BORDER      0xFF2C2C2E
#define C_WINDOW      0xFF0E0E0F
#define C_SIDEBAR     0xFF151516
#define C_TAB         0xFF232325
#define C_CARD        0xFF1A1A1C
#define C_ROW         0xFF1F4460
#define C_ACCENT      0xFF1976C5
#define C_ACCENT_TEXT 0xFFFFFFFF
#define C_TEXT        0xFFF2F2F3
#define C_TEXT_SOFT   0xFFDCDCDF
#define C_MUTED       0xFF85858B
#define C_HINT_ROW    0xFFA9C6DC
#define C_TRACK_OFF   0xFF343438
#define C_KNOB_OFF    0xFF8E8E94

#define SCREEN_W 960.0f
#define SCREEN_H 540.0f

/* Um pixel em 1080p, na escala 960x540. */
#define PX 0.5f

static void draw_text(const LunyxDrawAPI *api, float x, float y, float size,
                      uint32_t color, unsigned style, const char *value)
{
    if (api->text_ex) {
        api->text_ex(x, y, size, color, style, value);
        return;
    }

    float width = (float)strlen(value) * size * 0.55f;
    if (style & LUNYX_TEXT_RIGHT)
        x -= width;
    else if (style & LUNYX_TEXT_CENTER)
        x -= width * 0.5f;
    api->text(x, y, size, color, value);
}

/* Recuo, em pixels, da linha 'row' de um canto com raio 'radius'. */
static int corner_inset(int radius, int row)
{
    int dy = 2 * (radius - row) - 1;
    int inset = 0;

    while (inset < radius) {
        int dx = 2 * (radius - inset) - 1;
        if (dx * dx + dy * dy <= 4 * radius * radius)
            break;
        inset++;
    }
    return inset;
}

/* Retangulo de cantos arredondados; radius em pixels de 1080p. */
static void draw_round(const LunyxDrawAPI *api, float x, float y,
                       float w, float h, int radius, uint32_t color)
{
    int previous = -1;

    for (int row = 0; row <= radius; row++) {
        int inset = row < radius ? corner_inset(radius, row) : 0;
        if (inset == previous)
            continue;
        previous = inset;

        float dx = (float)inset * PX;
        float dy = (float)row * PX;
        api->rect(x + dx, y + dy, w - 2.0f * dx, h - 2.0f * dy, color);
        if (inset == 0)
            break;
    }
}

static void draw_switch(const LunyxDrawAPI *api, float right, float y,
                        bool enabled)
{
    const float w = 30.0f, h = 16.0f, knob = 11.0f, gap = 2.5f;
    float x = right - w;

    draw_round(api, x, y, w, h, 16, enabled ? C_ACCENT : C_TRACK_OFF);
    draw_round(api, enabled ? right - gap - knob : x + gap, y + gap,
               knob, knob, 11, enabled ? C_TEXT : C_KNOB_OFF);
}

/* Texto a direita de uma opcao DISPLAY ou ACTION, com a cor adequada. */
static const char *option_value(const LunyxMenu *menu,
                                const LunyxOption *option, bool selected,
                                uint32_t *color)
{
    *color = selected ? C_ACCENT_TEXT : C_TEXT;
    if (option->type == LUNYX_OPTION_DISPLAY) {
        const char *value = lunyx_menu_value(option->id);
        if (!value)
            *color = C_MUTED;
        return value ? value : "--";
    }
    if (!selected)
        return "";
    if (menu->status) {
        *color = strcmp(menu->status, "ERROR") == 0 ? C_ERROR : C_OK;
        return menu->status;
    }
    return "Press X";
}

/* Descricao curta de cada opcao. Sem entrada aqui, o nome fica sozinho,
 * centralizado no cartao. */
static const char *option_hint(const char *name)
{
    static const char *const hints[][2] = {
        { "Player Name", "Your profile name" },
        { "Player Level", "Your current level" },
        { "Player Status", "Premium or standard" },
        { "Current Location", "Where you are fishing" },
        { "Current Cash", "Money available" },
        { "Current Credits", "Premium currency" },
        { "XP Progress", "Progress in this level" },
        { "XP To Next Level", "Experience left to level up" },
        { "Water Temperature", "At your current location" },
        { "Weather", "Current conditions" },
        { "Wind Speed", "Current wind strength" },
        { "Wind Direction", "Where the wind blows" },
        { "Time of Day", "Clock inside the game" },
        { "Fish Force", "How hard the fish pulls" },
        { "Fish Speed", "While it is hooked" },
        { "Fish Mass", "While it is hooked" },
        { "Fish Length", "While it is hooked" },
        { "Fish Hook State", "Biting or hooked" },
        { "Bite Indicator", "Notice when a fish bites" },
        { "Bite Timer", "Time since the bite began" },
        { "Fish Distance", "From rod tip to hooked fish" },
        { "Line Tension", "Load on the line" },
        { "Drag Setting", "Current drag position" },
        { "Reel Speed", "Current speed position" },
        { "Rod Load", "Load on the rod" },
        { "Line Strength", "Maximum load of the line" },
        { "Equipment Durability", "Condition left" },
        { "Selected Bait", "On the rod in your hands" },
        { "Bait Quantity", "Units left" },
        { "Hook / Lure", "On the rod in your hands" },
        { "Rod", "In your hands" },
        { "Reel", "On this rod" },
        { "Keepnet", "Fish kept and weight" },
        { "Show HUD", "Line, rod, drag and reel" },
        { "Show Notifications", "LUNYX messages on screen" },
        { "Save Configuration", "Keep these settings" },
        { "Reset Configuration", "Back to the defaults" }
    };

    for (size_t i = 0; i < sizeof(hints) / sizeof(hints[0]); i++)
        if (strcmp(hints[i][0], name) == 0)
            return hints[i][1];
    return NULL;
}

/* "MONEY & XP" vira "Money & XP": palavras de ate duas letras nao mudam. */
static void title_case(char *out, size_t size, const char *in)
{
    size_t start = 0, i = 0;

    for (; in[i] && i + 1 < size; i++) {
        out[i] = in[i];
        if (in[i] == ' ')
            start = i + 1;
        if (i == start + 2)
            for (size_t k = start + 1; k <= i; k++)
                if (out[k] >= 'A' && out[k] <= 'Z')
                    out[k] = (char)(out[k] + 32);
        if (i > start + 2 && out[i] >= 'A' && out[i] <= 'Z')
            out[i] = (char)(out[i] + 32);
    }
    out[i] = '\0';
}

/* Posicao e tamanho, em 960x540: canto superior esquerdo. */
#define WIN_X  18.0f
#define WIN_Y  16.0f
#define WIN_W  500.0f
#define SIDE_W 148.0f
#define TAB_H  29.0f
#define CARD_H 42.0f

static void draw_layout(const LunyxMenu *menu, const LunyxDrawAPI *api,
                        const LunyxSection *sections, size_t count,
                        const LunyxSection *section)
{
    char title[32];

    /* A altura serve para a maior aba, para a janela nao mudar de tamanho. */
    size_t rows = 0;
    for (size_t i = 0; i < count; i++)
        if (sections[i].option_count > rows)
            rows = sections[i].option_count;

    float cards_h = 44.0f + (float)rows * CARD_H + 24.0f;
    float tabs_h = 66.0f + (float)count * TAB_H;
    float h = cards_h > tabs_h ? cards_h : tabs_h;

    draw_round(api, WIN_X - 1.0f, WIN_Y - 1.0f, WIN_W + 2.0f, h + 2.0f, 26,
               C_BORDER);
    draw_round(api, WIN_X, WIN_Y, WIN_W, h, 24, C_WINDOW);

    /* Coluna das abas */
    draw_round(api, WIN_X + 6.0f, WIN_Y + 6.0f, SIDE_W, h - 12.0f, 18,
               C_SIDEBAR);
    draw_text(api, WIN_X + 20.0f, WIN_Y + 14.0f, 15, C_TEXT, LUNYX_TEXT_BOLD,
              "LUNYX");
    draw_text(api, WIN_X + 20.0f, WIN_Y + 33.0f, 9.5f, C_MUTED, 0,
              "Fishing Planet");

    for (size_t i = 0; i < count; i++) {
        bool selected = i == menu->selected_section;
        float y = WIN_Y + 54.0f + (float)i * TAB_H;

        if (selected) {
            draw_round(api, WIN_X + 12.0f, y, SIDE_W - 12.0f, TAB_H - 2.0f,
                       12, C_TAB);
            api->rect(WIN_X + 16.0f, y + 8.0f, 2.0f, TAB_H - 18.0f, C_ACCENT);
        }
        title_case(title, sizeof(title), sections[i].name);
        draw_text(api, WIN_X + 24.0f, y + 6.5f, 12,
                  selected ? C_TEXT : C_MUTED, 0, title);
    }

    /* Cartoes das opcoes */
    const float x = WIN_X + SIDE_W + 16.0f;
    const float w = WIN_X + WIN_W - 10.0f - x;
    const float right = x + w - 12.0f;

    title_case(title, sizeof(title), section->name);
    draw_text(api, x + 4.0f, WIN_Y + 14.0f, 15, C_TEXT, LUNYX_TEXT_BOLD,
              title);

    for (size_t i = 0; i < section->option_count; i++) {
        const LunyxOption *option = &section->options[i];
        const char *hint = option_hint(option->name);
        bool selected = i == menu->selected_option;
        float y = WIN_Y + 42.0f + (float)i * CARD_H;

        draw_round(api, x, y, w, CARD_H - 4.0f, 14,
                   selected ? C_ROW : C_CARD);
        draw_text(api, x + 12.0f, y + (hint ? 5.0f : 11.0f), 13,
                  selected ? C_TEXT : C_TEXT_SOFT, 0, option->name);
        if (hint)
            draw_text(api, x + 12.0f, y + 21.5f, 9.5f,
                      selected ? C_HINT_ROW : C_MUTED, 0, hint);

        if (option->type == LUNYX_OPTION_TOGGLE) {
            draw_switch(api, right, y + 11.0f,
                        lunyx_menu_option_enabled(
                            menu, menu->selected_section, i));
        } else {
            uint32_t color;
            const char *value = option_value(menu, option, selected, &color);
            bool small = strlen(value) > 16;    /* cabem 24 letras */
            draw_text(api, right, y + (small ? 12.5f : 11.0f),
                      small ? 11 : 13, color, LUNYX_TEXT_RIGHT, value);
        }
    }

    draw_text(api, x + 4.0f, WIN_Y + h - 20.0f, 9.5f, C_MUTED, 0,
              "D-PAD Navigate     X Select     L1+R1 Close");
}

void lunyx_render_menu(const LunyxMenu *menu, const LunyxDrawAPI *draw)
{
    if (!menu || !draw || !menu->visible || !draw->rect || !draw->text)
        return;

    size_t count = 0;
    const LunyxSection *sections = lunyx_menu_sections(&count);

    if (!sections || menu->selected_section >= count)
        return;

    const LunyxSection *selected = &sections[menu->selected_section];
    if (selected->option_count > LUNYX_MENU_MAX_OPTIONS)
        return;

    draw_layout(menu, draw, sections, count, selected);
}
