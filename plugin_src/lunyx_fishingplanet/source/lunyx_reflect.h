#ifndef LUNYX_REFLECT_H
#define LUNYX_REFLECT_H

/* Leitura de metadados do IL2CPP para o dump e para o logger. Tudo vem das
 * funcoes il2cpp_* achadas em tempo de execucao; nenhum offset ou layout fixo.
 * Usar so em thread anexada ao IL2CPP. */
#include <stddef.h>
#include <stdint.h>

#include "lunyx_trace_parse.h"

enum {
    LUNYX_GROUP_DUMP = 1u,
    LUNYX_GROUP_TRACE = 2u
};

typedef struct {
    /* dump */
    void *(*domain_get)(void);
    const void **(*domain_get_assemblies)(const void *domain, size_t *count);
    const void *(*assembly_get_image)(const void *assembly);
    const char *(*image_get_name)(const void *image);
    size_t (*image_class_count)(const void *image);
    const void *(*image_class)(const void *image, size_t index);
    const char *(*class_name)(const void *klass);
    const char *(*class_namespace)(const void *klass);
    const void *(*class_parent)(const void *klass);
    const void *(*class_declaring_type)(const void *klass);
    const void *(*class_methods)(const void *klass, void **iter);
    const void *(*class_fields)(const void *klass, void **iter);
    const char *(*method_name)(const void *method);
    uint32_t (*method_param_count)(const void *method);
    const void *(*method_param)(const void *method, uint32_t index);
    const char *(*method_param_name)(const void *method, uint32_t index);
    const void *(*method_return_type)(const void *method);
    uint32_t (*method_flags)(const void *method, uint32_t *iflags);
    const char *(*field_name)(const void *field);
    const void *(*field_type)(const void *field);
    size_t (*field_offset)(const void *field);
    int (*field_flags)(const void *field);
    int (*type_type)(const void *type);
    char *(*type_name)(const void *type);
    void (*free_mem)(void *pointer);
    /* logger (alem dos acima) */
    void *(*object_class)(void *object);
    const void *(*class_from_type)(const void *type);
    uint8_t (*class_is_enum)(const void *klass);
    uint8_t (*class_is_valuetype)(const void *klass);
    const void *(*class_enum_basetype)(const void *klass);
    void (*field_get_value)(void *object, const void *field, void *out);
    uint8_t (*type_is_byref)(const void *type);
    int32_t (*string_length)(void *string);
    const uint16_t *(*string_chars)(void *string);
    /* leitura de colecoes (opcionais: sem eles, so os campos simples) */
    void *(*object_unbox)(void *object);
    uint32_t (*array_length)(void *array);
    uint32_t (*array_header_size)(void);
    const void *(*class_element_class)(const void *klass);
    int (*class_array_element_size)(const void *klass);
} LunyxReflect;

#define LUNYX_FIELD_STATIC 0x0010u   /* FieldAttributes.Static, ECMA-335 */
#define LUNYX_METHOD_STATIC 0x0010u  /* MethodAttributes.Static, ECMA-335 */

/* Resolve os ponteiros. Retorna 1 se todos do grupo existem; senao 0 e
 * *missing aponta para o nome do primeiro simbolo que falta. */
int lunyx_reflect_load(LunyxReflect *r, unsigned groups, const char **missing);

const void *lunyx_reflect_find_image(const LunyxReflect *r, const char *name);

/* Nome do tipo (ex.: System.Int32). Sem memoria gerenciada. */
size_t lunyx_reflect_type_name(const LunyxReflect *r, const void *type,
                               char *out, size_t capacity);

/* Tipo do parametro/retorno como o logger entende. UNKNOWN para struct
 * comum, generico de valor e qualquer caso que nao de para garantir. */
LunyxKind lunyx_reflect_classify(const LunyxReflect *r, const void *type);

/* Texto de um valor. Strings saem entre aspas; objetos saem como
 * Classe@ptr e, com expand, com os campos simples entre chaves.
 * expand 2 = igual a 1, sem os campos float (para comparar estados). */
size_t lunyx_reflect_format(const LunyxReflect *r, LunyxKind kind,
                            uint64_t raw, int expand, char *out,
                            size_t capacity);

/* Igual a lunyx_reflect_format com expand, mas entra em Dictionary, List,
 * arrays e objetos aninhados ate 'depth' niveis. Tudo por reflexao em tempo de
 * execucao (nomes de campo e offsets vem do IL2CPP). Limitado em itens e em
 * tamanho de texto. */
size_t lunyx_reflect_format_deep(const LunyxReflect *r, uint64_t object,
                                 int depth, char *out, size_t capacity);

/* Valor (ponteiro) de um campo de referencia pelo nome, procurando tambem nas
 * classes base. NULL se nao existe, se nao e referencia ou se e nulo. */
void *lunyx_reflect_field_ref(const LunyxReflect *r, void *object, const char *name);

/* Cache do campo achado (classe -> campo), para nao varrer os campos em cada
 * chamada de um metodo quente. */
typedef struct {
    const void *klass;
    const void *field;
    LunyxKind kind;
} LunyxFieldCache;

/* Le um campo simples (inteiro/byte/enum) de um objeto pelo nome 'a' ou 'b'.
 * 1 = leu; 0 = objeto, classe ou campo nao serve. Nao anda pelo objeto alem
 * desse campo. */
int lunyx_reflect_field_scalar(const LunyxReflect *r, void *object, const char *a,
                               const char *b, LunyxFieldCache *cache,
                               uint64_t *out);

#endif
