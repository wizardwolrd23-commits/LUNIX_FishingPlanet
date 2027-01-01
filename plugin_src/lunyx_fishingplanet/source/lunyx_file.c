#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "plugin_common.h"
#include "lunyx_file.h"

#define FILE_O_RDONLY 0x0000
#define FILE_O_WRONLY 0x0001
#define FILE_O_APPEND 0x0008
#define FILE_O_CREAT  0x0200
#define FILE_O_TRUNC  0x0400

int lunyx_file_open(LunyxFile *file, const char *path, int append)
{
    memset(file, 0, sizeof(*file));
    file->fd = sceKernelOpen(
        path,
        FILE_O_WRONLY | FILE_O_CREAT | (append ? FILE_O_APPEND : FILE_O_TRUNC),
        0666);
    if (file->fd < 0) {
        final_printf("[LUNYX][FILE] Open failed %s: 0x%08x\n", path,
                     (uint32_t)file->fd);
        file->failed = 1;
        return 0;
    }
    file->open = 1;
    return 1;
}

static void flush(LunyxFile *file)
{
    if (!file->open || file->length == 0)
        return;

    int64_t written = (int64_t)sceKernelWrite(file->fd, file->buffer,
                                              file->length);
    if (written != (int64_t)file->length)
        file->failed = 1;
    file->length = 0;
}

void lunyx_file_write(LunyxFile *file, const char *text, size_t length)
{
    if (!file->open)
        return;

    while (length > 0) {
        size_t room = sizeof(file->buffer) - file->length;
        size_t chunk = length < room ? length : room;
        memcpy(file->buffer + file->length, text, chunk);
        file->length += chunk;
        text += chunk;
        length -= chunk;
        if (file->length == sizeof(file->buffer))
            flush(file);
    }
}

void lunyx_file_printf(LunyxFile *file, const char *format, ...)
{
    char line[1024];
    va_list args;

    va_start(args, format);
    int n = vsnprintf(line, sizeof(line), format, args);
    va_end(args);

    if (n < 0)
        return;
    lunyx_file_write(file, line,
                     (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1);
}

int lunyx_file_close(LunyxFile *file)
{
    if (!file->open)
        return 0;

    flush(file);
    int32_t closed = sceKernelClose(file->fd);
    file->open = 0;
    return !file->failed && closed == 0;
}

int lunyx_file_exists(const char *path)
{
    int32_t fd = sceKernelOpen(path, FILE_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    sceKernelClose(fd);
    return 1;
}
