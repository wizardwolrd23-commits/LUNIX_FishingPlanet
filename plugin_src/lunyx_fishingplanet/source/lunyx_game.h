#ifndef LUNYX_GAME_H
#define LUNYX_GAME_H

/* Le do jogo os valores mostrados no menu e aplica as edicoes de perfil
 * pedidas (Add Cash / Add XP). Usar somente na thread principal do Unity. */
#include "lunyx_menu.h"

/* Chamar a cada frame do HUD. Com o menu fechado, so le o que os avisos
 * ligados precisam; sem avisos ligados, nao le nada. */
void lunyx_game_update(const LunyxMenu *menu);

/* Pode ser chamada de qualquer thread: so marca o pedido. A edicao roda no
 * proximo lunyx_game_update. Retorna 1 se o id e uma acao de edicao. */
int lunyx_game_request_edit(LunyxOptionId id);

/* Observadores de leitura para o log do diagnostico (mordida, dinheiro, XP).
 * Chamar a cada quadro do HUD, com ou sem menu; nao depende da interface. */
void lunyx_game_watch(void);

#endif
