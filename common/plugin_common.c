#include "plugin_common.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Implementacao baseada no GoldHEN_Plugins_Repository.

void NotifyStatic(const char* IconUri, const char* text)
{
    OrbisNotificationRequest Buffer = {0};

    Buffer.type = NotificationRequest;
    Buffer.unk3 = 0;
    Buffer.useIconImageUri = 1;
    Buffer.targetId = -1;

    snprintf(Buffer.message, sizeof(Buffer.message), "%s",
             text ? text : "");

    snprintf(Buffer.iconUri, sizeof(Buffer.iconUri), "%s",
             IconUri ? IconUri : "");

    final_printf("Notify text:\n%s\n", Buffer.message);

    sceKernelSendNotificationRequest(0, &Buffer, sizeof(Buffer), 0);
}

void Notify(const char* IconUri, const char* FMT, ...)
{
    OrbisNotificationRequest Buffer = {0};
    va_list args;

    va_start(args, FMT);
    vsnprintf(Buffer.message, sizeof(Buffer.message), FMT, args);
    va_end(args);

    Buffer.type = NotificationRequest;
    Buffer.unk3 = 0;
    Buffer.useIconImageUri = 1;
    Buffer.targetId = -1;

    snprintf(Buffer.iconUri, sizeof(Buffer.iconUri), "%s",
             IconUri ? IconUri : "");

    final_printf("Notify message:\n%s\n", Buffer.message);

    sceKernelSendNotificationRequest(0, &Buffer, sizeof(Buffer), 0);
}
