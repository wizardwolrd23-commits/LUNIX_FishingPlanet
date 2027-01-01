#ifndef LUNYX_OVERLAY_H
#define LUNYX_OVERLAY_H

#include "lunyx_render.h"

/* Avisos desenhados com o menu fechado. So mostram dados: nao apertam
 * botoes nem mudam a mordida. */
bool lunyx_overlay_enabled(const LunyxMenu *menu);
void lunyx_render_overlay(const LunyxMenu *menu, const LunyxDrawAPI *draw);

#endif
