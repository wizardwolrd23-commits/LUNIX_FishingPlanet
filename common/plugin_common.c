#include "plugin_common.h"
#include <Common.h>
#include <stdarg.h>
#include <stdio.h>

void NotifyStatic(const char *IconUri, const char *text)
{
    (void)IconUri;
    final_printf("[LUNYX NOTIFY] %s\n", text);
}

void Notify(const char *IconUri, const char *FMT, ...)
{
    (void)IconUri;

    char message[1024];

    va_list args;
    va_start(args, FMT);
    vsnprintf(message, sizeof(message), FMT, args);
    va_end(args);

    final_printf("[LUNYX NOTIFY] %s\n", message);
}
