#ifndef LUNYX_TRACE_H
#define LUNYX_TRACE_H

/* Passo 2 do diagnostico: registra chamadas de metodos escolhidos em
 * /data/GoldHEN/lunyx_trace_log.txt (nome, argumentos e retorno que da para
 * ler com seguranca). So grava; nunca muda argumento, retorno ou estado.
 *
 * Limite do metodo usado (troca do ponteiro no MethodInfo): so aparecem as
 * chamadas que passam por MethodInfo (il2cpp_runtime_invoke, mensagens do
 * Unity). Chamada direta de codigo gerenciado para gerenciado nao passa por
 * ali. Metodo instalado com 0 chamadas no SUMMARY e sinal disso. */

/* Chamar na thread do worker do IL2CPP, depois do dump. */
void lunyx_trace_install(void);

/* 1 enquanto o log esta aberto. */
int lunyx_trace_active(void);

/* Uma linha com hora (mesmo relogio das chamadas) em lunyx_trace_log.txt.
 * Pode ser chamada de qualquer thread. Sem log aberto, nao faz nada. */
void lunyx_trace_note(const char *format, ...)
    __attribute__((format(printf, 1, 2)));

/* Restaura os ponteiros e fecha o log. Seguro chamar sem install. */
void lunyx_trace_stop(void);

#endif
