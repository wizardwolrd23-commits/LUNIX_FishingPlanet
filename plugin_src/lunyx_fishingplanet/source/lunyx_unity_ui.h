#ifndef LUNYX_UNITY_UI_H
#define LUNYX_UNITY_UI_H

#include <stdint.h>
#include "lunyx_render.h"

int lunyx_unity_ui_init(void);
void lunyx_unity_ui_shutdown(void);

/* Chamar somente na thread principal do Unity; hud = instancia ShowHudElements. */
void lunyx_unity_ui_render(const LunyxMenu *menu, void *hud);

int lunyx_unity_ui_ready(void);

/* Quantas vezes o Update do HUD chamou o desenho. */
unsigned lunyx_unity_ui_frames(void);

#endif
