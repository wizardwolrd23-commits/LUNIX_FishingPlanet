#include "plugin_common.h"

#include <Common.h>
#include <orbis/libkernel.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

_Static_assert(
    offsetof(OrbisNotificationRequest, useIconImageUri) == 44,
    "Invalid notification ABI: useIconImageUri"
);

_Static_assert(
    offsetof(OrbisNotificationRequest, message) == 45,
    "Invalid notification ABI: message"
);

_Static_assert(
    offsetof(OrbisNotificationRequest, iconUri) == 1069,
    "Invalid notification ABI: iconUri"
);

_Static_assert(
    offsetof(OrbisNotificationRequest, unk) == 2093,
    "Invalid notification ABI: unk"
);

_Static_assert(
    sizeof(OrbisNotificationRequest) == 3120,
    "Invalid notification ABI: size"
);

/* 0 silencia todos os avisos (opcao Show Notifications do menu). */
volatile int g_lunyx_notifications = 1;

void NotifyStatic(const char *IconUri, const char *text)
{
    if (!g_lunyx_notifications)
        return;

    OrbisNotificationRequest request = {0};

    request.type = NotificationRequest;
    request.targetId = -1;
    request.useIconImageUri = 1;

    snprintf(request.message, sizeof(request.message),
             "%s", text ? text : "LUNYX loaded!");

    snprintf(request.iconUri, sizeof(request.iconUri),
             "%s", IconUri ? IconUri : TEX_ICON_SYSTEM);

    sceKernelSendNotificationRequest(
        0, &request, sizeof(request), 0
    );

    final_printf("[LUNYX] Notification requested.\n");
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
