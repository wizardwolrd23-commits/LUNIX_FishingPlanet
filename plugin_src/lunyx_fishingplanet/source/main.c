#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#include "plugin_common.h"

attr_public const char *g_pluginName = "LUNYX Fishing Planet";
attr_public const char *g_pluginDesc = "LUNYX Fishing Planet Plugin";
attr_public const char *g_pluginAuth = "Lunyx Developer";
attr_public uint32_t g_pluginVersion = 0x00000100;

int32_t attr_public plugin_load(int32_t argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    final_printf("[LUNYX] Plugin started.\n");
    NotifyStatic(TEX_ICON_SYSTEM, "LUNYX Fishing Planet loaded!");

    return 0;
}

int32_t attr_public plugin_unload(int32_t argc, const char *argv[])
{
    (void)argc;
    (void)argv;

    final_printf("[LUNYX] Plugin unloaded.\n");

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
