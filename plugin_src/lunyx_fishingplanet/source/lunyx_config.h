#ifndef LUNYX_CONFIG_H
#define LUNYX_CONFIG_H

#include "lunyx_menu.h"

/* Definida em plugin_common.c: 0 silencia NotifyStatic e Notify. */
extern volatile int g_lunyx_notifications;

/* Le as preferencias salvas para o menu; sem arquivo, usa os padroes. */
void lunyx_config_load(LunyxMenu *menu);

/* Aplica ao plugin as preferencias que estao no menu. */
void lunyx_config_apply(const LunyxMenu *menu);

/* Executa uma opcao ACTION de SETTINGS e mostra o resultado no menu. */
void lunyx_config_action(LunyxMenu *menu, LunyxOptionId id);

/* Valores das acoes Add Cash / Add XP. Escolha minha, sem base no jogo. */
#define LUNYX_EDIT_CASH_AMOUNT 100000.0
#define LUNYX_EDIT_XP_AMOUNT   10000LL
/* Teto aplicado depois da soma; tambem rejeita leituras absurdas. */
#define LUNYX_EDIT_CASH_LIMIT  1000000000.0
#define LUNYX_EDIT_XP_LIMIT    1000000000LL

#endif
