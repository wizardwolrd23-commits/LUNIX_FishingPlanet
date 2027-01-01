
#include "plugin_common.h"
#include <Common.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int32_t type;
    int32_t reqId;
    int32_t priority;
    int32_t msgId;
    int32_t targetId;
    int32_t userId;
    int32_t unk1;
    int32_t unk2;
    int32_t appId;
    int32_t errorNum;
    int32_t unk3;
    unsigned char useIconImageUri;
    char message[1024];
    char iconUri[1024];
    char unk[1024];
} LunyxNotificationRequest;

extern void sceKernelSendNotificationRequest(
    int32_t device,
    LunyxNotificationRequest *request,
    size_t size,
    int32_t blocking
);

void NotifyStatic(const char *IconUri, const char *text)
{
    LunyxNotificationRequest request = {0};

    request.type = 0;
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
