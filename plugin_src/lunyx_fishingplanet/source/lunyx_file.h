#ifndef LUNYX_FILE_H
#define LUNYX_FILE_H

#include <stddef.h>
#include <stdint.h>

/* Arquivo de texto com buffer. Escrita incompleta marca falha; quem fecha
 * descobre pelo retorno de lunyx_file_close. */
typedef struct {
    int32_t fd;
    int open;
    int failed;
    size_t length;
    char buffer[8192];
} LunyxFile;

/* append = 1 continua o arquivo; 0 recria. Retorna 1 se abriu. */
int lunyx_file_open(LunyxFile *file, const char *path, int append);
void lunyx_file_write(LunyxFile *file, const char *text, size_t length);
void lunyx_file_printf(LunyxFile *file, const char *format, ...)
    __attribute__((format(printf, 2, 3)));
/* Retorna 1 se tudo foi gravado. */
int lunyx_file_close(LunyxFile *file);
int lunyx_file_exists(const char *path);

#endif
