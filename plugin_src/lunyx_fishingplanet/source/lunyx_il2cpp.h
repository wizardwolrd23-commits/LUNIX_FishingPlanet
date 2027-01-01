#ifndef LUNYX_IL2CPP_H
#define LUNYX_IL2CPP_H

#include <stdint.h>

int lunyx_il2cpp_start(void);
void lunyx_il2cpp_stop(void);
/* MethodInfo* de get_Instance, para uso com lunyx_il2cpp_invoke. */
const void *lunyx_il2cpp_get_hud_getter(void);
/* Endereco de codigo de Update, para uso com Detour. */
void *lunyx_il2cpp_get_hud_update(void);
/* MethodInfo* de Update; o primeiro campo e o methodPointer. */
void *lunyx_il2cpp_get_hud_update_info(void);


int lunyx_il2cpp_attach_current_thread(void);
void *lunyx_il2cpp_find_class(const char *assembly_name,
                              const char *namespaze,
                              const char *class_name);
const void *lunyx_il2cpp_find_method(void *, const char *, int);

/* args: tipo valor = endereco do valor; tipo referencia = o proprio objeto. */
void *lunyx_il2cpp_invoke(const void *, void *, void **);
/* Igual, mas retorna 1 em sucesso e 0 em erro; result pode ser NULL. */
int lunyx_il2cpp_invoke_ex(const void *, void *, void **, void **result);
/* Nome da classe da ultima excecao gerenciada ("" se nao houve). */
const char *lunyx_il2cpp_last_exception(void);

/* Classe de um objeto gerenciado e o nome dela; NULL se nao der para saber. */
void *lunyx_il2cpp_object_class(void *object);
const char *lunyx_il2cpp_object_class_name(void *object);

void *lunyx_il2cpp_type_object(void *);
void *lunyx_il2cpp_new_string(const char *);

/* Impede que o GC colete um objeto guardado em memoria do plugin. */
uintptr_t lunyx_il2cpp_gchandle_new(void *object);
void lunyx_il2cpp_gchandle_free(uintptr_t handle);

/* Endereco de um simbolo il2cpp_* ja resolvido; NULL se nao foi achado ou se o
 * nome nao esta na lista do resolvedor. */
void *lunyx_il2cpp_symbol(const char *name);

#endif
