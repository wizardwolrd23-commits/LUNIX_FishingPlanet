#ifndef LUNYX_TRACE_STUB_H
#define LUNYX_TRACE_STUB_H

/* Entradas de codigo que servem para qualquer assinatura (System V x86-64).
 * Cada entrada guarda os registradores de argumento e as primeiras palavras da
 * pilha, chama 'enter' (que devolve a funcao original), chama a original com
 * os mesmos argumentos, guarda o retorno e chama 'leave'. Nada e alterado. */
#include <stddef.h>
#include <stdint.h>

#define LUNYX_TRACE_SLOTS 32

typedef struct {
    uint64_t gp[6];          /* rdi rsi rdx rcx r8 r9              off   0 */
    uint8_t xmm[8][16];      /* xmm0..xmm7                         off  48 */
    uint64_t stack[8];       /* copia das palavras da pilha        off 176 */
    uint64_t ret_gp[2];      /* rax rdx apos a original            off 240 */
    uint8_t ret_xmm[2][16];  /* xmm0 xmm1 apos a original          off 256 */
    uint64_t slot;           /* indice da entrada                  off 288 */
    uint64_t seq;            /* livre para o 'enter' marcar a chamada off 296 */
} LunyxTraceFrame;

typedef void *(*LunyxTraceEnterFn)(LunyxTraceFrame *frame);
typedef void (*LunyxTraceLeaveFn)(LunyxTraceFrame *frame);

/* Definir antes de usar qualquer entrada. */
void lunyx_trace_stub_set_handlers(LunyxTraceEnterFn enter,
                                   LunyxTraceLeaveFn leave);

/* Endereco da entrada 'slot' (para gravar no MethodInfo); NULL fora da faixa. */
void *lunyx_trace_stub_entry(unsigned slot);

#endif
