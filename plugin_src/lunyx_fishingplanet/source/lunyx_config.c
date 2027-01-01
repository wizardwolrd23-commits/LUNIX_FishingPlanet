#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "plugin_common.h"
#include "lunyx_config.h"

/* So guarda preferencias do plugin. Nenhum dado do jogo passa por aqui. */
#define CONFIG_PATH GOLDHEN_PATH "/lunyx.ini"

#define CONFIG_O_RDONLY 0x0000
#define CONFIG_O_WRONLY 0x0001
#define CONFIG_O_CREAT  0x0200
#define CONFIG_O_TRUNC  0x0400

/* Nenhuma chave pode ser o final de outra. */
static const struct {
    const char *key;
    LunyxOptionId id;
    bool initial;
} g_config[] = {
    { "notifications=", LUNYX_OPT_NOTIFICATIONS, true },
    { "bite_indicator=", LUNYX_OPT_BITE_INDICATOR, false },
    { "bite_timer=", LUNYX_OPT_BITE_TIMER, false },
    { "fish_distance=", LUNYX_OPT_FISH_DISTANCE, false },
    { "show_hud=", LUNYX_OPT_SHOW_HUD, false }
};

#define CONFIG_COUNT (sizeof(g_config) / sizeof(g_config[0]))

static void config_defaults(LunyxMenu *menu)
{
    for (size_t i = 0; i < CONFIG_COUNT; i++)
        lunyx_menu_set_enabled(menu, g_config[i].id, g_config[i].initial);
}

static int config_save(const LunyxMenu *menu)
{
    char text[256];
    int size = 0;

    for (size_t i = 0; i < CONFIG_COUNT; i++) {
        size += snprintf(text + size, sizeof(text) - (size_t)size, "%s%d\n",
                         g_config[i].key,
                         lunyx_menu_is_enabled(menu, g_config[i].id) ? 1 : 0);
        if (size >= (int)sizeof(text))
            return 0;
    }

    int32_t fd = sceKernelOpen(
        CONFIG_PATH, CONFIG_O_WRONLY | CONFIG_O_CREAT | CONFIG_O_TRUNC, 0666);
    if (fd < 0) {
        final_printf("[LUNYX][CONFIG] Open for write failed: 0x%08x\n",
                     (uint32_t)fd);
        return 0;
    }

    int64_t written = (int64_t)sceKernelWrite(fd, text, (size_t)size);
    int32_t closed = sceKernelClose(fd);
    return written == size && closed == 0;
}

void lunyx_config_load(LunyxMenu *menu)
{
    config_defaults(menu);

    int32_t fd = sceKernelOpen(CONFIG_PATH, CONFIG_O_RDONLY, 0);
    if (fd < 0)
        return;     /* ainda nao foi salvo */

    char text[256];
    int64_t size = (int64_t)sceKernelRead(fd, text, sizeof(text) - 1);
    sceKernelClose(fd);
    if (size <= 0 || size >= (int64_t)sizeof(text))
        return;
    text[size] = '\0';

    for (size_t i = 0; i < CONFIG_COUNT; i++) {
        const char *value = strstr(text, g_config[i].key);
        if (!value)
            continue;
        value += strlen(g_config[i].key);
        if (*value == '0' || *value == '1')
            lunyx_menu_set_enabled(menu, g_config[i].id, *value == '1');
    }
}

void lunyx_config_apply(const LunyxMenu *menu)
{
    g_lunyx_notifications =
        lunyx_menu_is_enabled(menu, LUNYX_OPT_NOTIFICATIONS) ? 1 : 0;
}

void lunyx_config_action(LunyxMenu *menu, LunyxOptionId id)
{
    const char *done;

    if (id == LUNYX_OPT_SAVE_CONFIG) {
        done = "SAVED";
    } else if (id == LUNYX_OPT_RESET_CONFIG) {
        config_defaults(menu);
        lunyx_config_apply(menu);
        done = "RESET";
    } else {
        return;
    }

    lunyx_menu_set_status(menu, config_save(menu) ? done : "ERROR");
}
