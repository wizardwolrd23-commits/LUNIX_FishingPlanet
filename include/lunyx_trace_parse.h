#ifndef LUNYX_TRACE_PARSE_H
#define LUNYX_TRACE_PARSE_H

/* Partes puras do logger: sem IL2CPP e sem PS4, para testar no computador. */
#include <stddef.h>
#include <stdint.h>

#define LUNYX_TRACE_TEXT_MAX 64

/* Um metodo a registrar. Linha do arquivo:
 *   assembly|namespace|classe|metodo|argc[|sig]
 * namespace pode ficar vazio; argc -1 aceita qualquer quantidade. sig separa
 * sobrecargas: o metodo precisa ter um parametro cujo tipo contenha esse texto. */
typedef struct {
    char assembly[LUNYX_TRACE_TEXT_MAX];
    char namespaze[LUNYX_TRACE_TEXT_MAX];
    char class_name[LUNYX_TRACE_TEXT_MAX];
    char method[LUNYX_TRACE_TEXT_MAX];
    int argc;
    char sig[LUNYX_TRACE_TEXT_MAX];   /* opcional: texto que um tipo de parametro deve conter */
} LunyxTraceEntry;

/* Retorna 1 se a linha e uma entrada valida; 0 para vazia, comentario (#)
 * ou mal formada. */
int lunyx_trace_parse_line(const char *line, size_t length,
                           LunyxTraceEntry *out);

/* Le varias linhas; devolve quantas entradas validas (ate max). */
size_t lunyx_trace_parse_text(const char *text, size_t length,
                              LunyxTraceEntry *out, size_t max);

/* Procura uma linha "delay=N" (segundos, 0 a 600). Retorna 1 e grava em
 * *seconds se achou um valor valido; 0 se nao ha linha ou o valor e ruim. */
int lunyx_trace_parse_delay(const char *text, size_t length, unsigned *seconds);

/* Procura uma linha "nome=0" ou "nome=1" (net=, deep=, watch=). Retorna 1 e
 * grava em *value; 0 se nao ha a linha ou o valor nao e 0/1 (value fica). */
int lunyx_trace_parse_switch(const char *text, size_t length, const char *name,
                             int *value);

/* Tipo de um argumento, so o que importa para achar o valor nos registradores. */
typedef enum {
    LUNYX_KIND_UNKNOWN = 0,   /* nao da para decodificar com seguranca */
    LUNYX_KIND_VOID,
    LUNYX_KIND_BOOL,
    LUNYX_KIND_CHAR,
    LUNYX_KIND_I8, LUNYX_KIND_U8,     /* 8 bits */
    LUNYX_KIND_I16, LUNYX_KIND_U16,
    LUNYX_KIND_I32, LUNYX_KIND_U32,
    LUNYX_KIND_I64, LUNYX_KIND_U64,
    LUNYX_KIND_F32, LUNYX_KIND_F64,
    LUNYX_KIND_STRING,
    LUNYX_KIND_OBJECT,
    LUNYX_KIND_PTR
} LunyxKind;

/* Valores ECMA-335 de Il2CppTypeEnum (padrao, nao dependem do build). */
enum {
    LUNYX_ET_VOID = 0x01, LUNYX_ET_BOOLEAN = 0x02, LUNYX_ET_CHAR = 0x03,
    LUNYX_ET_I1 = 0x04, LUNYX_ET_U1 = 0x05, LUNYX_ET_I2 = 0x06,
    LUNYX_ET_U2 = 0x07, LUNYX_ET_I4 = 0x08, LUNYX_ET_U4 = 0x09,
    LUNYX_ET_I8 = 0x0a, LUNYX_ET_U8 = 0x0b, LUNYX_ET_R4 = 0x0c,
    LUNYX_ET_R8 = 0x0d, LUNYX_ET_STRING = 0x0e, LUNYX_ET_PTR = 0x0f,
    LUNYX_ET_BYREF = 0x10, LUNYX_ET_VALUETYPE = 0x11, LUNYX_ET_CLASS = 0x12,
    LUNYX_ET_VAR = 0x13, LUNYX_ET_ARRAY = 0x14, LUNYX_ET_GENERICINST = 0x15,
    LUNYX_ET_I = 0x18, LUNYX_ET_U = 0x19, LUNYX_ET_FNPTR = 0x1b,
    LUNYX_ET_OBJECT = 0x1c, LUNYX_ET_SZARRAY = 0x1d, LUNYX_ET_MVAR = 0x1e
};

/* Tipos que nao dependem de consultar a classe. VALUETYPE, GENERICINST, VAR e
 * MVAR voltam UNKNOWN: quem chama decide (enum, struct, generico). */
LunyxKind lunyx_kind_from_element_type(int element_type);
int lunyx_kind_is_sse(LunyxKind kind);
size_t lunyx_kind_size(LunyxKind kind);

/* Onde a convencao System V x86-64 coloca cada argumento. */
typedef enum {
    LUNYX_LOC_NONE = 0,
    LUNYX_LOC_GP,      /* rdi, rsi, rdx, rcx, r8, r9 */
    LUNYX_LOC_SSE,     /* xmm0..xmm7 */
    LUNYX_LOC_STACK    /* i-esima palavra de 8 bytes apos o endereco de retorno */
} LunyxLocKind;

typedef struct {
    LunyxLocKind where;
    unsigned index;
} LunyxArgLoc;

#define LUNYX_TRACE_GP_REGS 6
#define LUNYX_TRACE_SSE_REGS 8
#define LUNYX_TRACE_STACK_WORDS 8

/* Preenche locs[0..count). Em metodo de instancia, 'this' ocupa o primeiro
 * registrador. Para no primeiro UNKNOWN (nao da para saber o tamanho dele) e
 * em argumento que passaria da pilha capturada; o resto fica NONE.
 * Retorna quantos argumentos foram localizados. */
size_t lunyx_trace_assign(const LunyxKind *kinds, size_t count,
                          int is_instance, LunyxArgLoc *locs);

/* Escreve o valor em texto. raw tem os bytes baixos do registrador. */
size_t lunyx_trace_format_value(char *out, size_t capacity, LunyxKind kind,
                                uint64_t raw);

/* Ponteiro de objeto plausivel (nao prova que a memoria existe). */
int lunyx_ptr_plausible(uint64_t pointer);

/* UTF-16 para UTF-8; controle e par incompleto viram '?'. Sempre termina com
 * '\0'. Retorna o tamanho escrito. */
size_t lunyx_utf16_to_utf8(const uint16_t *source, size_t length,
                           char *out, size_t capacity);

/* 1 se 'name' contem algum dos textos, sem diferenciar maiusculas. */
int lunyx_name_matches_any(const char *name, const char *const *words,
                           size_t count);

#endif
