#include "lunyx_overlay.h"

/* Mesma tela de 960x540 do menu. */
#define C_PANEL  0xD00E0E0F
#define C_ALERT  0xFFF59E0B
#define C_ACCENT 0xFF1976C5
#define C_TEXT   0xFFF4F4FA
#define C_SOFT   0xFFB4B5C8
#define C_DARK   0xFF0E0E0F

#define BITE_W 240.0f
#define BITE_H 34.0f
#define BITE_X ((960.0f - BITE_W) * 0.5f)
#define BITE_Y 96.0f

#define HUD_W 164.0f
#define HUD_X (960.0f - HUD_W - 16.0f)
#define HUD_Y 190.0f
#define HUD_ROW 18.0f

bool lunyx_overlay_enabled(const LunyxMenu *menu)
{
    return lunyx_menu_is_enabled(menu, LUNYX_OPT_BITE_INDICATOR) ||
           lunyx_menu_is_enabled(menu, LUNYX_OPT_BITE_TIMER) ||
           lunyx_menu_is_enabled(menu, LUNYX_OPT_FISH_DISTANCE) ||
           lunyx_menu_is_enabled(menu, LUNYX_OPT_SHOW_HUD);
}

static void draw_text(const LunyxDrawAPI *api, float x, float y, float size,
                      uint32_t color, unsigned style, const char *value)
{
    if (api->text_ex)
        api->text_ex(x, y, size, color, style, value);
    else
        api->text(x, y, size, color, value);
}

static void draw_bite(const LunyxMenu *menu, const LunyxDrawAPI *api)
{
    bool notice = lunyx_menu_is_enabled(menu, LUNYX_OPT_BITE_INDICATOR) &&
                  lunyx_menu_value(LUNYX_OPT_BITE_INDICATOR);
    const char *time = lunyx_menu_is_enabled(menu, LUNYX_OPT_BITE_TIMER)
                           ? lunyx_menu_value(LUNYX_OPT_BITE_TIMER) : NULL;

    if (!notice && !time)
        return;

    api->rect(BITE_X, BITE_Y, BITE_W, BITE_H, C_ALERT);
    draw_text(api, BITE_X + 14.0f, BITE_Y + 7.0f, 17, C_DARK,
              LUNYX_TEXT_BOLD, notice ? "FISH BITING!" : "BITE TIME");
    if (time)
        draw_text(api, BITE_X + BITE_W - 14.0f, BITE_Y + 7.0f, 17, C_DARK,
                  LUNYX_TEXT_BOLD | LUNYX_TEXT_RIGHT, time);
}

static void draw_hud(const LunyxMenu *menu, const LunyxDrawAPI *api)
{
    static const struct {
        const char *name;
        LunyxOptionId id, toggle;
    } rows[] = {
        { "Line", LUNYX_OPT_LINE_TENSION, LUNYX_OPT_SHOW_HUD },
        { "Rod", LUNYX_OPT_ROD_LOAD, LUNYX_OPT_SHOW_HUD },
        { "Drag", LUNYX_OPT_DRAG, LUNYX_OPT_SHOW_HUD },
        { "Reel speed", LUNYX_OPT_REEL_SPEED, LUNYX_OPT_SHOW_HUD },
        { "Fish", LUNYX_OPT_FISH_DISTANCE, LUNYX_OPT_FISH_DISTANCE }
    };
    const size_t total = sizeof(rows) / sizeof(rows[0]);
    size_t used = 0;

    for (size_t i = 0; i < total; i++)
        used += lunyx_menu_is_enabled(menu, rows[i].toggle) &&
                lunyx_menu_value(rows[i].id);
    if (used == 0)
        return;

    api->rect(HUD_X, HUD_Y, HUD_W, (float)used * HUD_ROW + 12.0f, C_PANEL);
    api->rect(HUD_X, HUD_Y, 2.0f, (float)used * HUD_ROW + 12.0f, C_ACCENT);

    float y = HUD_Y + 7.0f;
    for (size_t i = 0; i < total; i++) {
        const char *value = lunyx_menu_value(rows[i].id);
        if (!value || !lunyx_menu_is_enabled(menu, rows[i].toggle))
            continue;
        draw_text(api, HUD_X + 12.0f, y, 12, C_SOFT, 0, rows[i].name);
        draw_text(api, HUD_X + HUD_W - 10.0f, y, 12, C_TEXT,
                  LUNYX_TEXT_BOLD | LUNYX_TEXT_RIGHT, value);
        y += HUD_ROW;
    }
}

void lunyx_render_overlay(const LunyxMenu *menu, const LunyxDrawAPI *draw)
{
    if (!menu || !draw || !draw->rect || !draw->text)
        return;

    draw_bite(menu, draw);
    draw_hud(menu, draw);
}
