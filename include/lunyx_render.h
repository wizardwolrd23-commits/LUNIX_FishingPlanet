#ifndef LUNYX_RENDER_H
#define LUNYX_RENDER_H

#include "lunyx_menu.h"
#include <stdint.h>

/* Estilos de text_ex. Com RIGHT, x e a borda direita do texto; com CENTER,
 * x e o centro. */
#define LUNYX_TEXT_BOLD   1u
#define LUNYX_TEXT_RIGHT  2u
#define LUNYX_TEXT_CENTER 4u

typedef struct {
    void (*rect)(float x, float y, float w, float h, uint32_t color);
    void (*text)(float x, float y, float size, uint32_t color,
                 const char *value);
    /* Opcional: sem ele, o menu usa text e perde negrito e alinhamento. */
    void (*text_ex)(float x, float y, float size, uint32_t color,
                    unsigned style, const char *value);
} LunyxDrawAPI;

void lunyx_render_menu(const LunyxMenu *menu, const LunyxDrawAPI *draw);

#endif
