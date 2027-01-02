#ifndef LUNYX_TRACE_H
#define LUNYX_TRACE_H

#include <stddef.h>
#include <stdint.h>

/* Passo 2 do diagnostico: registra chamadas de metodos escolhidos em
 * /data/GoldHEN/lunyx_trace_log.txt (nome, argumentos e retorno que da para
 * ler com seguranca). So grava; nunca muda argumento, retorno ou estado.
 *
 * Limite do metodo usado (troca do ponteiro no MethodInfo): so aparecem as
 * chamadas que passam por MethodInfo (il2cpp_runtime_invoke, mensagens do
 * Unity). Chamada direta de codigo gerenciado para gerenciado nao passa por
 * ali. Metodo instalado com 0 chamadas no SUMMARY e sinal disso. */

/* Espera inicial em segundos: delay=N de lunyx_trace.txt, ou o padrao. */
uint32_t lunyx_trace_start_delay_seconds(uint32_t default_seconds);

/* Chamar na thread do worker do IL2CPP, depois do dump. */
void lunyx_trace_install(void);

/* 1 enquanto o log esta aberto. */
int lunyx_trace_active(void);

/* Uma linha com hora (mesmo relogio das chamadas) em lunyx_trace_log.txt.
 * Pode ser chamada de qualquer thread. Sem log aberto, nao faz nada. */
void lunyx_trace_note(const char *format, ...)
    __attribute__((format(printf, 1, 2)));

/* Texto "Classe@ptr {campo=valor, ...}" de um objeto gerenciado (so campos
 * simples da propria classe). Vazio se o log nao esta ativo. */
size_t lunyx_trace_describe_object(void *object, char *out, size_t capacity,
                                   int skip_floats);

/* Campo de referencia pelo nome (ex.: o "<AttackingFish>k__BackingField" do
 * anzol); NULL sem log ativo ou sem o campo. */
void *lunyx_trace_read_ref_field(void *object, const char *name);

/* 1 se watch=1 em lunyx_trace.txt (observador do peixe que ataca a isca). */
int lunyx_trace_watch_enabled(void);

/* Escreve as linhas curtas da rede guardadas num anel. Chamar fora dos
 * metodos do jogo (o HUD chama a cada quadro). Sem log ativo, nao faz nada. */
void lunyx_trace_flush(void);

/* Restaura os ponteiros e fecha o log. Seguro chamar sem install. */
void lunyx_trace_stop(void);

#endif
