
#include "plugin_common.h"
#include <Common.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void NotifyStatic(const char *IconUri, const char *text)
{
    OrbisNotificationRequest request = {0};

    request.type = NotificationRequest;
    request.unk3 = 0;
    request.targetId = -1;
    request.useIconImageUri = 1;

    snprintf(request.message, sizeof(request.message),
             "%s", text ? text : "LUNYX loaded!");

    snprintf(request.iconUri, sizeof(request.iconUri),
             "%s", IconUri ? IconUri : TEX_ICON_SYSTEM);

    int result = sceKernelSendNotificationRequest(
        0, &request, sizeof(request), 0
    );

    final_printf("[LUNYX] Notification result: %d\n", result);
}

void Notify(const char *IconUri, const char *FMT, ...)
{
    char message[1024];

    va_list args;
    va_start(args, FMT);
    vsnprintf(message, sizeof(message), FMT, args);
    va_end(args);

    NotifyStatic(IconUri, message);
}
