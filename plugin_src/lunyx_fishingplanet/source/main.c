#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>
#include <Utilities.h>

#include "plugin_common.h"
#include "lunyx_menu.h"
#include "lunyx_config.h"
#include "lunyx_il2cpp.h"
#include "lunyx_game.h"
#include "lunyx_unity_ui.h"
#include "lunyx_trace.h"

attr_public const char *g_pluginName = "LUNYX Fishing Planet";
attr_public const char *g_pluginDesc = "LUNYX Fishing Planet Plugin";
attr_public const char *g_pluginAuth = "Lunyx Developer";
attr_public uint32_t g_pluginVersion = 0x00000100;

static LunyxMenu g_menu;

/* Um estado por controle: o jogo consulta varios handles por frame, e a
 * leitura de um controle desconectado nao pode apagar o estado do outro. */
#define LUNYX_MAX_PADS 8
typedef struct {
    int used;
    int32_t handle;
    uint32_t previous;
} LunyxPadState;
static LunyxPadState g_pads[LUNYX_MAX_PADS];

static LunyxPadState *lunyx_pad_state(int32_t handle)
{
    for (int i = 0; i < LUNYX_MAX_PADS; i++) {
        if (g_pads[i].used && g_pads[i].handle == handle)
            return &g_pads[i];
        if (!g_pads[i].used) {
            g_pads[i].used = 1;
            g_pads[i].handle = handle;
            return &g_pads[i];
        }
    }
    return NULL;
}

/* Hook de ShowHudElements.Update pela tabela do IL2CPP: o Unity chama Update
 * por il2cpp_runtime_invoke, que le methodPointer do MethodInfo. Trocar esse
 * ponteiro nao altera nem copia nenhuma instrucao do jogo. */
typedef void (*LunyxHudUpdateFn)(void *instance, const void *method);
static LunyxHudUpdateFn g_hud_update_original;
static void **g_hud_update_slots;
static volatile int g_hud_update_hook_installed;
static volatile int g_hud_install_busy;
static int g_hud_enter_notice;
static int g_chord_notices;

static void lunyx_hud_update_hook(void *instance, const void *method)
{
    if (!g_hud_enter_notice) {
        g_hud_enter_notice = 1;
        NotifyStatic(TEX_ICON_SYSTEM, "LUNYX HUD UPDATE CALLED");
    }

    g_hud_update_original(instance, method);

    /* 'instance' e o proprio ShowHudElements que esta sendo atualizado. */
    lunyx_unity_ui_render(&g_menu, instance);

    /* A interface so nasce com o menu ou o HUD ligados; o log nao espera por ela. */
    lunyx_game_watch();

    if (lunyx_unity_ui_ready())
        lunyx_game_update(&g_menu);
}

static void lunyx_swap_hud_update(void *from, void *to)
{
    /* Campo 0: methodPointer. Campo 1: virtualMethodPointer nas versoes que
     * o possuem; nas outras o valor e diferente e nao e tocado. */
    if (g_hud_update_slots[1] == from)
        __atomic_store_n(&g_hud_update_slots[1], to, __ATOMIC_SEQ_CST);
    if (g_hud_update_slots[0] == from)
        __atomic_store_n(&g_hud_update_slots[0], to, __ATOMIC_SEQ_CST);
}

static void lunyx_try_install_hud_update_hook(void)
{
    if (g_hud_update_hook_installed)
        return;

    void **slots = (void **)lunyx_il2cpp_get_hud_update_info();
    if (!slots || !slots[0])
        return;

    if (__sync_lock_test_and_set(&g_hud_install_busy, 1))
        return;

    g_hud_update_slots = slots;
    g_hud_update_original = (LunyxHudUpdateFn)slots[0];
    lunyx_swap_hud_update((void *)g_hud_update_original,
                          (void *)lunyx_hud_update_hook);
    g_hud_update_hook_installed = 1;
    final_printf("[LUNYX] HUD UPDATE HOOK INSTALLED: %p\n",
                 (void *)g_hud_update_original);
    NotifyStatic(TEX_ICON_SYSTEM, "LUNYX UPDATE HOOK INSTALLED");
}


/* Envia a tecla ao menu. No fim da lista, BAIXO passa para a proxima aba; no
 * inicio, CIMA volta para a anterior. ESQUERDA/DIREITA trocam de aba direto. */
static void lunyx_navigate(LunyxInput input)
{
    if (!g_menu.visible)
        return;

    size_t section = g_menu.selected_section;
    size_t option = g_menu.selected_option;
    const char *name = "LEFT";

    lunyx_menu_input(&g_menu, input);

    int stuck = g_menu.selected_section == section &&
                g_menu.selected_option == option;

    if (input == LUNYX_INPUT_DOWN) {
        name = "DOWN";
        if (stuck)
            lunyx_menu_input(&g_menu, LUNYX_INPUT_RIGHT);
    } else if (input == LUNYX_INPUT_UP) {
        name = "UP";
        if (stuck && section > 0) {
            lunyx_menu_input(&g_menu, LUNYX_INPUT_LEFT);
            /* Entra pela ultima opcao da aba anterior. */
            for (int i = 0; i < LUNYX_MENU_MAX_OPTIONS; i++)
                lunyx_menu_input(&g_menu, LUNYX_INPUT_DOWN);
        }
    } else if (input == LUNYX_INPUT_RIGHT) {
        name = "RIGHT";
    }

    static int notices;
    if (notices < 8) {
        notices++;
        Notify(TEX_ICON_SYSTEM, "LUNYX %s: TAB %u ITEM %u", name,
               (unsigned)g_menu.selected_section + 1,
               (unsigned)g_menu.selected_option + 1);
    }
}

/* X: liga/desliga a opcao ou executa a acao selecionada. */
static void lunyx_confirm(void)
{
    if (!g_menu.visible)
        return;

    const LunyxOption *option = lunyx_menu_selected_option(&g_menu);

    lunyx_menu_input(&g_menu, LUNYX_INPUT_CONFIRM);
    if (!option)
        return;

    if (option->type == LUNYX_OPTION_ACTION) {
        if (lunyx_game_request_edit(option->id))
            lunyx_menu_set_status(&g_menu, "QUEUED");
        else
            lunyx_config_action(&g_menu, option->id);
    }
    else
        lunyx_config_apply(&g_menu);
}

static void dispatch_input(uint32_t buttons, uint32_t previous)
{
    const uint32_t chord =
        ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1;

    int chord_pressed = (buttons & chord) == chord;
    int chord_was_pressed = (previous & chord) == chord;

    if (chord_pressed && !chord_was_pressed) {
        lunyx_menu_input(&g_menu, LUNYX_INPUT_TOGGLE_MENU);
        if (g_chord_notices < 6) {
            g_chord_notices++;
            char message[96];
            snprintf(message, sizeof(message), "LUNYX MENU %s | HUD %u",
                     g_menu.visible ? "OPEN" : "CLOSED",
                     lunyx_unity_ui_frames());
            final_printf("[LUNYX] %s\n", message);
            NotifyStatic(TEX_ICON_SYSTEM, message);
        }
        return;
    }

    if (chord_pressed)
        return;

    if ((buttons & ORBIS_PAD_BUTTON_UP) &&
        !(previous & ORBIS_PAD_BUTTON_UP)) {
        lunyx_navigate(LUNYX_INPUT_UP);
    } else if ((buttons & ORBIS_PAD_BUTTON_DOWN) &&
               !(previous & ORBIS_PAD_BUTTON_DOWN)) {
        lunyx_navigate(LUNYX_INPUT_DOWN);
    } else if ((buttons & ORBIS_PAD_BUTTON_LEFT) &&
               !(previous & ORBIS_PAD_BUTTON_LEFT)) {
        lunyx_navigate(LUNYX_INPUT_LEFT);
    } else if ((buttons & ORBIS_PAD_BUTTON_RIGHT) &&
               !(previous & ORBIS_PAD_BUTTON_RIGHT)) {
        lunyx_navigate(LUNYX_INPUT_RIGHT);
    } else if ((buttons & ORBIS_PAD_BUTTON_CROSS) &&
               !(previous & ORBIS_PAD_BUTTON_CROSS)) {
        lunyx_confirm();
    } else if ((buttons & ORBIS_PAD_BUTTON_CIRCLE) &&
               !(previous & ORBIS_PAD_BUTTON_CIRCLE)) {
        lunyx_menu_input(&g_menu, LUNYX_INPUT_BACK);
    }
}

static int g_pad_notice_sent;

static void handle_pad_data(int32_t handle, uint32_t buttons,
                            const char *source)
{
    LunyxPadState *pad = lunyx_pad_state(handle);
    if (!pad)
        return;

    if (!g_pad_notice_sent && buttons) {
        g_pad_notice_sent = 1;
        Notify(TEX_ICON_SYSTEM, "LUNYX PAD OK: %s", source);
    }

    uint32_t previous = pad->previous;
    pad->previous = buttons;
    dispatch_input(buttons, previous);
}

/* Nenhuma funcao do PS4 e modificada. O plugin so comeca a ler o controle
 * depois que o hook do HUD existe, ou seja, longe do carregamento do jogo. */
#define LUNYX_INPUT_PERIOD_US 8000
#define LUNYX_WAIT_PERIOD_US 250000
#define LUNYX_PAD_ERROR_TICKS 3750

static OrbisPthread g_input_thread;
static volatile int g_input_stop;
static int g_input_thread_created;

static int32_t lunyx_poll_pad(void)
{
    int32_t user = -1;
    int32_t result = sceUserServiceGetInitialUser(&user);
    if (result != 0)
        return result;

    int32_t handle = scePadGetHandle(user, 0, 0);
    if (handle < 0)
        return handle;

    OrbisPadData data = {0};
    result = scePadReadState(handle, &data);
    if (result == 0)
        handle_pad_data(handle, data.buttons, "PLUGIN");
    return result;
}

static void *lunyx_input_worker(void *args)
{
    (void)args;
    unsigned errors = 0;

    while (!g_input_stop && !g_hud_update_hook_installed) {
        sceKernelUsleep(LUNYX_WAIT_PERIOD_US);
        lunyx_try_install_hud_update_hook();
    }

    while (!g_input_stop) {
        sceKernelUsleep(LUNYX_INPUT_PERIOD_US);

        int32_t result = lunyx_poll_pad();
        if (result == 0)
            errors = 0;
        else if (++errors == LUNYX_PAD_ERROR_TICKS)
            Notify(TEX_ICON_SYSTEM, "LUNYX PAD ERROR 0x%08x",
                   (unsigned)result);
    }

    return NULL;
}

s32 attr_public plugin_load(s32 argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    lunyx_menu_init(&g_menu);
    lunyx_config_load(&g_menu);
    lunyx_unity_ui_init();

    final_printf("[LUNYX] %s loading.\n", g_pluginName);
    boot_ver();
    if (lunyx_il2cpp_start() != 0)
        final_printf("[LUNYX][IL2CPP] Could not start worker.\n");

    g_input_stop = 0;
    if (scePthreadCreate(&g_input_thread, NULL, lunyx_input_worker, NULL,
                         "lunyx_input") == 0)
        g_input_thread_created = 1;
    else
        NotifyStatic(TEX_ICON_SYSTEM, "LUNYX INPUT THREAD FAILED");

    NotifyStatic(TEX_ICON_SYSTEM, "LUNYX v10 loaded!");

    /* So depois do aviso de versao, que aparece sempre. */
    lunyx_config_apply(&g_menu);

    return 0;
}

s32 attr_public plugin_unload(s32 argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    final_printf("[LUNYX] Unloading.\n");
    if (g_input_thread_created) {
        g_input_stop = 1;
        scePthreadJoin(g_input_thread, NULL);
        g_input_thread_created = 0;
    }
    lunyx_unity_ui_shutdown();
    lunyx_il2cpp_stop();
    lunyx_trace_stop();
    if (g_hud_update_hook_installed) {
        lunyx_swap_hud_update((void *)lunyx_hud_update_hook,
                              (void *)g_hud_update_original);
        g_hud_update_hook_installed = 0;
        g_hud_install_busy = 0;
    }

    final_printf("[LUNYX] Unloaded.\n");
    return 0;
}

s32 attr_module_hidden module_start(s64 argc, const void *args)
{
    (void)argc;
    (void)args;
    return 0;
}

s32 attr_module_hidden module_stop(s64 argc, const void *args)
{
    (void)argc;
    (void)args;
    return 0;
}
