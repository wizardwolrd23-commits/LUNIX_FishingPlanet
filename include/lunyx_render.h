#ifndef LUNYX_RENDER_H
#define LUNYX_RENDER_H

#include "lunyx_menu.h"
#include <stdint.h>

typedef struct {
    void (*rect)(float x, float y, float w, float h, uint32_t color);
    void (*text)(float x, float y, float size, uint32_t color,
                 const char *value);
} LunyxDrawAPI;

void lunyx_render_menu(const LunyxMenu *menu, const LunyxDrawAPI *draw);

#endif
