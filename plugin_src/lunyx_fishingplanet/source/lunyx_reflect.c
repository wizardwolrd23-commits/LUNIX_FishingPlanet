#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "lunyx_il2cpp.h"
#include "lunyx_reflect.h"

#define REFLECT_MAX_STRING 160
#define REFLECT_MAX_FIELDS 40
#define REFLECT_MAX_TYPE_NAME 160

static const struct {
    const char *name;
    size_t offset;
    unsigned groups;
} g_fields[] = {
#define F(sym, member, groups) { sym, offsetof(LunyxReflect, member), groups }
    F("il2cpp_domain_get", domain_get, LUNYX_GROUP_DUMP),
    F("il2cpp_domain_get_assemblies", domain_get_assemblies, LUNYX_GROUP_DUMP),
    F("il2cpp_assembly_get_image", assembly_get_image, LUNYX_GROUP_DUMP),
    F("il2cpp_image_get_name", image_get_name, LUNYX_GROUP_DUMP),
    F("il2cpp_image_get_class_count", image_class_count, LUNYX_GROUP_DUMP),
    F("il2cpp_image_get_class", image_class, LUNYX_GROUP_DUMP),
    F("il2cpp_class_get_name", class_name, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_class_get_namespace", class_namespace, LUNYX_GROUP_DUMP),
    F("il2cpp_class_get_parent", class_parent, LUNYX_GROUP_DUMP),
    F("il2cpp_class_get_declaring_type", class_declaring_type, 0),
    F("il2cpp_class_get_methods", class_methods, LUNYX_GROUP_DUMP),
    F("il2cpp_class_get_fields", class_fields, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_method_get_name", method_name, LUNYX_GROUP_DUMP),
    F("il2cpp_method_get_param_count", method_param_count, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_method_get_param", method_param, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_method_get_param_name", method_param_name, LUNYX_GROUP_DUMP),
    F("il2cpp_method_get_return_type", method_return_type, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_method_get_flags", method_flags, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_field_get_name", field_name, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_field_get_type", field_type, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_field_get_offset", field_offset, LUNYX_GROUP_DUMP),
    F("il2cpp_field_get_flags", field_flags, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_type_get_type", type_type, LUNYX_GROUP_DUMP | LUNYX_GROUP_TRACE),
    F("il2cpp_object_get_class", object_class, LUNYX_GROUP_TRACE),
    F("il2cpp_class_from_type", class_from_type, LUNYX_GROUP_TRACE),
    F("il2cpp_class_is_enum", class_is_enum, LUNYX_GROUP_TRACE),
    F("il2cpp_class_is_valuetype", class_is_valuetype, LUNYX_GROUP_TRACE),
    F("il2cpp_class_enum_basetype", class_enum_basetype, LUNYX_GROUP_TRACE),
    F("il2cpp_field_get_value", field_get_value, LUNYX_GROUP_TRACE),
    F("il2cpp_type_is_byref", type_is_byref, LUNYX_GROUP_TRACE),
    F("il2cpp_string_length", string_length, LUNYX_GROUP_TRACE),
    F("il2cpp_string_chars", string_chars, LUNYX_GROUP_TRACE),
    /* Opcionais de verdade: sem eles os nomes de tipo viram codigos. */
    F("il2cpp_object_unbox", object_unbox, 0),
    F("il2cpp_array_length", array_length, 0),
    F("il2cpp_array_object_header_size", array_header_size, 0),
    F("il2cpp_class_get_element_class", class_element_class, 0),
    F("il2cpp_class_array_element_size", class_array_element_size, 0),
    F("il2cpp_type_get_name", type_name, 0),
    F("il2cpp_free", free_mem, 0)
#undef F
};

#define REFLECT_FIELD_COUNT (sizeof(g_fields) / sizeof(g_fields[0]))

int lunyx_reflect_load(LunyxReflect *r, unsigned groups, const char **missing)
{
    int complete = 1;

    memset(r, 0, sizeof(*r));
    if (missing)
        *missing = NULL;

    for (size_t i = 0; i < REFLECT_FIELD_COUNT; i++) {
        void *address = lunyx_il2cpp_symbol(g_fields[i].name);
        memcpy((char *)r + g_fields[i].offset, &address, sizeof(address));
        if (!address && (g_fields[i].groups & groups) && complete) {
            complete = 0;
            if (missing)
                *missing = g_fields[i].name;
        }
    }
    return complete;
}

const void *lunyx_reflect_find_image(const LunyxReflect *r, const char *name)
{
    if (!r->domain_get || !r->domain_get_assemblies ||
        !r->assembly_get_image || !r->image_get_name || !name)
        return NULL;

    void *domain = r->domain_get();
    size_t count = 0;
    const void **assemblies = domain ? r->domain_get_assemblies(domain, &count)
                                     : NULL;
    if (!assemblies)
        return NULL;

    for (size_t i = 0; i < count && i < 4096; i++) {
        const void *image = assemblies[i] ? r->assembly_get_image(assemblies[i])
                                          : NULL;
        const char *image_name = image ? r->image_get_name(image) : NULL;
        if (image_name && strcmp(image_name, name) == 0)
            return image;
    }
    return NULL;
}

size_t lunyx_reflect_type_name(const LunyxReflect *r, const void *type,
                               char *out, size_t capacity)
{
    if (!out || capacity == 0)
        return 0;
    out[0] = '\0';

    if (type && r->type_name && r->free_mem) {
        char *name = r->type_name(type);
        if (name) {
            snprintf(out, capacity, "%.*s", REFLECT_MAX_TYPE_NAME, name);
            r->free_mem(name);
            return strlen(out);
        }
    }
    if (type && r->type_type)
        return (size_t)snprintf(out, capacity, "type0x%02x",
                                (unsigned)r->type_type(type));
    return (size_t)snprintf(out, capacity, "?");
}

LunyxKind lunyx_reflect_classify(const LunyxReflect *r, const void *type)
{
    if (!type || !r->type_type)
        return LUNYX_KIND_UNKNOWN;

    if (r->type_is_byref && r->type_is_byref(type))
        return LUNYX_KIND_PTR;

    int element = r->type_type(type);
    LunyxKind kind = lunyx_kind_from_element_type(element);
    if (kind != LUNYX_KIND_UNKNOWN)
        return kind;

    if ((element != LUNYX_ET_VALUETYPE && element != LUNYX_ET_GENERICINST) ||
        !r->class_from_type)
        return LUNYX_KIND_UNKNOWN;

    const void *klass = r->class_from_type(type);
    if (!klass)
        return LUNYX_KIND_UNKNOWN;

    if (element == LUNYX_ET_VALUETYPE) {
        if (r->class_is_enum && r->class_enum_basetype &&
            r->class_is_enum(klass)) {
            const void *base = r->class_enum_basetype(klass);
            int base_element = base && r->type_type ? r->type_type(base) : 0;
            return lunyx_kind_from_element_type(base_element);
        }
        return LUNYX_KIND_UNKNOWN;
    }

    /* Generico: referencia (List<T>) ou valor (Nullable<T>). */
    if (r->class_is_valuetype && !r->class_is_valuetype(klass))
        return LUNYX_KIND_OBJECT;
    return LUNYX_KIND_UNKNOWN;
}

static size_t format_string(const LunyxReflect *r, uint64_t raw, char *out,
                            size_t capacity)
{
    if (raw == 0)
        return (size_t)snprintf(out, capacity, "null");
    if (!lunyx_ptr_plausible(raw) || !r->string_length || !r->string_chars)
        return (size_t)snprintf(out, capacity, "string@0x%llx",
                                (unsigned long long)raw);

    int32_t length = r->string_length((void *)(uintptr_t)raw);
    const uint16_t *chars = r->string_chars((void *)(uintptr_t)raw);
    if (length < 0 || length > 100000 || !chars)
        return (size_t)snprintf(out, capacity, "string@0x%llx(bad)",
                                (unsigned long long)raw);

    char text[REFLECT_MAX_STRING * 4 + 1];
    size_t shown = (size_t)length > REFLECT_MAX_STRING ? REFLECT_MAX_STRING
                                                       : (size_t)length;
    lunyx_utf16_to_utf8(chars, shown, text, sizeof(text));
    return (size_t)snprintf(out, capacity, "\"%s\"%s", text,
                            (size_t)length > shown ? "..." : "");
}

static size_t format_fields(const LunyxReflect *r, void *object, const void *klass,
                            char *out, size_t capacity, int skip_floats)
{
    size_t used = 0;
    void *iter = NULL;

    if (!r->class_fields || !r->field_name || !r->field_type ||
        !r->field_flags || !r->field_get_value || !r->type_type)
        return 0;

    for (int i = 0; i < REFLECT_MAX_FIELDS; i++) {
        const void *field = r->class_fields(klass, &iter);
        if (!field)
            break;
        if ((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC)
            continue;

        LunyxKind kind = lunyx_reflect_classify(r, r->field_type(field));
        if (kind == LUNYX_KIND_UNKNOWN || kind == LUNYX_KIND_VOID)
            continue;
        if (skip_floats && lunyx_kind_is_sse(kind))
            continue;           /* mudam todo quadro; atrapalham comparar */

        uint64_t value = 0;     /* field_get_value grava so o tamanho do tipo */
        r->field_get_value(object, field, &value);

        char text[REFLECT_MAX_STRING * 4 + 32];
        if (kind == LUNYX_KIND_STRING)
            format_string(r, value, text, sizeof(text));
        else
            lunyx_trace_format_value(text, sizeof(text), kind, value);

        const char *name = r->field_name(field);
        int n = snprintf(out + used, capacity - used, "%s%s=%s",
                         used ? ", " : "", name ? name : "?", text);
        if (n < 0 || (size_t)n >= capacity - used)
            break;
        used += (size_t)n;
    }
    return used;
}

size_t lunyx_reflect_format(const LunyxReflect *r, LunyxKind kind,
                            uint64_t raw, int expand, char *out,
                            size_t capacity)
{
    if (!out || capacity == 0)
        return 0;
    out[0] = '\0';

    if (kind == LUNYX_KIND_STRING)
        return format_string(r, raw, out, capacity);

    if (kind == LUNYX_KIND_OBJECT) {
        if (raw == 0)
            return (size_t)snprintf(out, capacity, "null");
        if (!lunyx_ptr_plausible(raw) || !r->object_class || !r->class_name)
            return (size_t)snprintf(out, capacity, "object@0x%llx",
                                    (unsigned long long)raw);

        const void *klass = r->object_class((void *)(uintptr_t)raw);
        const char *name = klass ? r->class_name(klass) : NULL;
        size_t used = (size_t)snprintf(out, capacity, "%s@0x%llx",
                                       name ? name : "?",
                                       (unsigned long long)raw);
        if (expand && klass && used + 8 < capacity) {
            out[used++] = ' ';
            out[used++] = '{';
            used += format_fields(r, (void *)(uintptr_t)raw, klass,
                                  out + used, capacity - used - 2, expand == 2);
            out[used++] = '}';
            out[used] = '\0';
        }
        return used;
    }

    return lunyx_trace_format_value(out, capacity, kind, raw);
}

/* ------------------------------------------------------------------ */
/* Leitura profunda de objetos gerenciados (so leitura). */

#define DEEP_MAX_ITEMS 24
#define DEEP_MAX_CHAIN 8
#define DEEP_MAX_NODES 60      /* teto de objetos por leitura; escolha minha */

typedef struct {
    char *text;
    size_t capacity;
    size_t length;
    int nodes;                  /* objetos visitados nesta leitura */
} DeepBuf;

static void deep_add(DeepBuf *b, const char *format, ...)
    __attribute__((format(printf, 2, 3)));
static void deep_add(DeepBuf *b, const char *format, ...)
{
    va_list args;

    if (b->length + 1 >= b->capacity)
        return;
    va_start(args, format);
    int n = vsnprintf(b->text + b->length, b->capacity - b->length, format, args);
    va_end(args);
    if (n < 0)
        return;
    b->length += (size_t)n < b->capacity - b->length ? (size_t)n
                                                     : b->capacity - b->length - 1;
}

static const void *find_field(const LunyxReflect *r, const void *klass,
                              const char *a, const char *b)
{
    for (int level = 0; klass && level < DEEP_MAX_CHAIN; level++) {
        void *iter = NULL;
        for (int i = 0; i < 200; i++) {
            const void *field = r->class_fields(klass, &iter);
            if (!field)
                break;
            if ((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC)
                continue;
            const char *name = r->field_name(field);
            if (name && (strcmp(name, a) == 0 || (b && strcmp(name, b) == 0)))
                return field;
        }
        klass = r->class_parent ? r->class_parent(klass) : NULL;
    }
    return NULL;
}

/* Primeira classe da cadeia de heranca cujo nome comeca com 'prefix'. */
static const void *chain_find(const LunyxReflect *r, const void *klass,
                              const char *prefix)
{
    size_t length = strlen(prefix);

    for (int level = 0; klass && level < DEEP_MAX_CHAIN; level++) {
        const char *name = r->class_name(klass);
        if (name && strncmp(name, prefix, length) == 0)
            return klass;
        klass = r->class_parent ? r->class_parent(klass) : NULL;
    }
    return NULL;
}

static uint64_t read_kind_bytes(const void *where, LunyxKind kind)
{
    uint64_t value = 0;
    size_t size = lunyx_kind_size(kind);

    if (size > 8)
        size = 8;
    memcpy(&value, where, size);
    return value;
}

static void deep_value(const LunyxReflect *r, DeepBuf *b, LunyxKind kind,
                       uint64_t raw, int depth);

/* Objeto em caixa ou string pelo nome da classe; 1 = tratado. */
static int deep_boxed(const LunyxReflect *r, DeepBuf *b, void *object,
                      const char *name)
{
    static const struct { const char *name; LunyxKind kind; } boxed[] = {
        { "Boolean", LUNYX_KIND_BOOL }, { "Byte", LUNYX_KIND_U8 },
        { "SByte", LUNYX_KIND_I8 }, { "Int16", LUNYX_KIND_I16 },
        { "UInt16", LUNYX_KIND_U16 }, { "Int32", LUNYX_KIND_I32 },
        { "UInt32", LUNYX_KIND_U32 }, { "Int64", LUNYX_KIND_I64 },
        { "UInt64", LUNYX_KIND_U64 }, { "Single", LUNYX_KIND_F32 },
        { "Double", LUNYX_KIND_F64 }, { "Char", LUNYX_KIND_CHAR }
    };

    if (strcmp(name, "String") == 0) {
        char text[REFLECT_MAX_STRING * 4 + 32];
        format_string(r, (uint64_t)(uintptr_t)object, text, sizeof(text));
        deep_add(b, "%s", text);
        return 1;
    }
    for (size_t i = 0; i < sizeof(boxed) / sizeof(boxed[0]); i++) {
        if (strcmp(name, boxed[i].name) != 0)
            continue;
        if (!r->object_unbox)
            return 0;
        const void *value = r->object_unbox(object);
        if (!value || !lunyx_ptr_plausible((uint64_t)(uintptr_t)value & ~7ull))
            return 0;
        char text[48];
        lunyx_trace_format_value(text, sizeof(text), boxed[i].kind,
                                 read_kind_bytes(value, boxed[i].kind));
        deep_add(b, "%s(%s)", name, text);
        return 1;
    }
    return 0;
}

static void deep_object(const LunyxReflect *r, DeepBuf *b, void *object, int depth);

/* Elemento de array (tipo de referencia ou valor simples). */
static void deep_element(const LunyxReflect *r, DeepBuf *b, const void *where,
                         LunyxKind kind, int depth)
{
    deep_value(r, b, kind, read_kind_bytes(where, kind), depth);
}

static void deep_value(const LunyxReflect *r, DeepBuf *b, LunyxKind kind,
                       uint64_t raw, int depth)
{
    char text[REFLECT_MAX_STRING * 4 + 48];

    if (kind == LUNYX_KIND_STRING) {
        format_string(r, raw, text, sizeof(text));
        deep_add(b, "%s", text);
    } else if (kind == LUNYX_KIND_OBJECT) {
        if (raw == 0)
            deep_add(b, "null");
        else if (!lunyx_ptr_plausible(raw))
            deep_add(b, "object@0x%llx(?)", (unsigned long long)raw);
        else if (depth <= 0)
            deep_add(b, "object@0x%llx", (unsigned long long)raw);
        else
            deep_object(r, b, (void *)(uintptr_t)raw, depth - 1);
    } else if (kind == LUNYX_KIND_UNKNOWN) {
        deep_add(b, "?");
    } else {
        lunyx_trace_format_value(text, sizeof(text), kind, raw);
        deep_add(b, "%s", text);
    }
}

/* Dictionary<K,V>: vetor de entradas + contagem; nomes e offsets por reflexao. */
static int deep_dictionary(const LunyxReflect *r, DeepBuf *b, void *object,
                           const void *dict_class, int depth)
{
    const void *f_entries = find_field(r, dict_class, "_entries", "entries");
    const void *f_count = find_field(r, dict_class, "_count", "count");

    if (!f_entries || !f_count || !r->array_length || !r->array_header_size ||
        !r->class_element_class || !r->class_array_element_size ||
        !r->object_class)
        return 0;

    void *entries = NULL;
    int32_t count = 0;
    r->field_get_value(object, f_entries, &entries);
    r->field_get_value(object, f_count, &count);
    if (!entries || !lunyx_ptr_plausible((uint64_t)(uintptr_t)entries)) {
        deep_add(b, "empty");
        return 1;
    }

    const void *array_class = r->object_class(entries);
    const void *entry_class = array_class ? r->class_element_class(array_class) : NULL;
    int stride = array_class ? r->class_array_element_size(array_class) : 0;
    uint32_t length = r->array_length(entries);
    uint32_t header = r->array_header_size();
    if (!entry_class || stride <= 0 || stride > 256 || header > 64 ||
        length > 100000 || count < 0 || (uint32_t)count > length) {
        deep_add(b, "count=%d (layout not readable)", (int)count);
        return 1;
    }

    /* Campos do struct Entry: o menor offset e o inicio dele (0, ou o tamanho
     * do cabecalho de objeto, conforme a versao do IL2CPP). */
    const void *f_key = find_field(r, entry_class, "key", NULL);
    const void *f_value = find_field(r, entry_class, "value", NULL);
    const void *f_next = find_field(r, entry_class, "next", NULL);
    if (!f_key || !f_value) {
        deep_add(b, "count=%d (no key/value fields)", (int)count);
        return 1;
    }
    size_t base = (size_t)-1;
    void *iter = NULL;
    for (int i = 0; i < 16; i++) {
        const void *field = r->class_fields(entry_class, &iter);
        if (!field)
            break;
        if (((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC) == 0 &&
            r->field_offset(field) < base)
            base = r->field_offset(field);
    }
    if (base == (size_t)-1 || base > 32)
        return 0;

    LunyxKind key_kind = lunyx_reflect_classify(r, r->field_type(f_key));
    LunyxKind value_kind = lunyx_reflect_classify(r, r->field_type(f_value));

    /* O passo entre entradas vem do IL2CPP; confere com o que os campos pedem
     * (maior fim de campo, alinhado). Se o calculo for maior, vale o maior. */
    size_t max_end = 0, align = 1;
    int sizes_known = 1;
    iter = NULL;
    for (int i = 0; i < 16; i++) {
        const void *field = r->class_fields(entry_class, &iter);
        if (!field)
            break;
        if ((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC)
            continue;
        LunyxKind kind = lunyx_reflect_classify(r, r->field_type(field));
        size_t size = kind == LUNYX_KIND_OBJECT ? 8 : lunyx_kind_size(kind);
        if (kind == LUNYX_KIND_UNKNOWN || kind == LUNYX_KIND_VOID || size == 0) {
            sizes_known = 0;
            break;
        }
        size_t end = r->field_offset(field) - base + size;
        if (end > max_end)
            max_end = end;
        if (size > align)
            align = size;
    }
    size_t computed = sizes_known ? (max_end + align - 1) / align * align : 0;
    static int layout_noted;
    if (!layout_noted) {
        layout_noted = 1;
        deep_add(b, "(layout stride=%d computed=%d base=%d key@%d value@%d) ",
                 stride, (int)computed, (int)base,
                 (int)(r->field_offset(f_key) - base),
                 (int)(r->field_offset(f_value) - base));
    }
    if (computed > (size_t)stride && computed <= 256)
        stride = (int)computed;

    deep_add(b, "count=%d [", (int)count);
    int shown = 0, cut = 0;
    for (int32_t i = 0; i < count; i++) {
        if (shown >= DEEP_MAX_ITEMS) {
            cut = 1;
            break;
        }
        const char *entry = (const char *)entries + header + (size_t)i * (size_t)stride;
        if (f_next) {
            int32_t next = 0;
            memcpy(&next, entry + (r->field_offset(f_next) - base), sizeof(next));
            if (next < -1)
                continue;           /* entrada livre */
        }
        deep_add(b, "%s", shown ? ", " : "");
        deep_element(r, b, entry + (r->field_offset(f_key) - base), key_kind, 1);
        deep_add(b, "=");
        deep_element(r, b, entry + (r->field_offset(f_value) - base), value_kind,
                     depth);
        shown++;
    }
    deep_add(b, "%s]", cut ? ", ..." : "");
    return 1;
}

static int deep_list(const LunyxReflect *r, DeepBuf *b, void *object,
                     const void *list_class, int depth)
{
    const void *f_items = find_field(r, list_class, "_items", "items");
    const void *f_size = find_field(r, list_class, "_size", "size");

    if (!f_items || !f_size || !r->array_length || !r->array_header_size ||
        !r->class_element_class || !r->object_class)
        return 0;

    void *items = NULL;
    int32_t size = 0;
    r->field_get_value(object, f_items, &items);
    r->field_get_value(object, f_size, &size);
    if (!items || !lunyx_ptr_plausible((uint64_t)(uintptr_t)items) || size < 0) {
        deep_add(b, "size=%d", (int)size);
        return 1;
    }

    const void *array_class = r->object_class(items);
    const void *element_class = array_class ? r->class_element_class(array_class) : NULL;
    uint32_t length = r->array_length(items);
    uint32_t header = r->array_header_size ? r->array_header_size() : 0;
    LunyxKind kind = LUNYX_KIND_UNKNOWN;
    if (element_class && r->class_is_valuetype && r->class_is_valuetype(element_class)) {
        /* Lista de valores simples: so tipos em caixa conhecidos pelo nome. */
        const char *name = r->class_name(element_class);
        static const struct { const char *name; LunyxKind kind; } simple[] = {
            { "Int32", LUNYX_KIND_I32 }, { "Int64", LUNYX_KIND_I64 },
            { "Single", LUNYX_KIND_F32 }, { "Double", LUNYX_KIND_F64 },
            { "Byte", LUNYX_KIND_U8 }, { "Boolean", LUNYX_KIND_BOOL }
        };
        for (size_t i = 0; name && i < sizeof(simple) / sizeof(simple[0]); i++)
            if (strcmp(name, simple[i].name) == 0)
                kind = simple[i].kind;
    } else if (element_class) {
        kind = LUNYX_KIND_OBJECT;
    }
    if (kind == LUNYX_KIND_UNKNOWN || length > 1000000 || (uint32_t)size > length) {
        deep_add(b, "size=%d (items not readable)", (int)size);
        return 1;
    }

    size_t stride = lunyx_kind_size(kind);
    deep_add(b, "size=%d [", (int)size);
    int shown = 0;
    for (int32_t i = 0; i < size && shown < DEEP_MAX_ITEMS; i++, shown++) {
        deep_add(b, "%s", shown ? ", " : "");
        deep_element(r, b, (const char *)items + header + (size_t)i * stride, kind,
                     depth);
    }
    deep_add(b, "%s]", shown < size ? ", ..." : "");
    return 1;
}

static void deep_fields(const LunyxReflect *r, DeepBuf *b, void *object,
                        const void *klass, int depth)
{
    void *iter = NULL;
    int shown = 0;

    for (int i = 0; i < REFLECT_MAX_FIELDS; i++) {
        const void *field = r->class_fields(klass, &iter);
        if (!field)
            break;
        if ((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC)
            continue;

        LunyxKind kind = lunyx_reflect_classify(r, r->field_type(field));
        if (kind == LUNYX_KIND_UNKNOWN || kind == LUNYX_KIND_VOID)
            continue;

        uint64_t value = 0;
        r->field_get_value(object, field, &value);
        if (kind == LUNYX_KIND_OBJECT && (value == 0 || depth <= 0))
            continue;           /* ref nula ou fundo demais: nao poluir */

        const char *name = r->field_name(field);
        deep_add(b, "%s%s=", shown ? ", " : "", name ? name : "?");
        deep_value(r, b, kind, value, depth);
        shown++;
    }
}

static void deep_object(const LunyxReflect *r, DeepBuf *b, void *object, int depth)
{
    if (!lunyx_ptr_plausible((uint64_t)(uintptr_t)object) || !r->object_class ||
        !r->class_name) {
        deep_add(b, "?");
        return;
    }
    const void *klass = r->object_class(object);
    const char *name = klass ? r->class_name(klass) : NULL;
    if (!name) {
        deep_add(b, "?");
        return;
    }

    if (deep_boxed(r, b, object, name))
        return;

    if (++b->nodes > DEEP_MAX_NODES) {
        deep_add(b, "%s{...}", name);
        return;
    }
    deep_add(b, "%s{", name);
    const void *dict = chain_find(r, klass, "Dictionary`");
    const void *list = dict ? NULL : chain_find(r, klass, "List`");
    if (!(dict && deep_dictionary(r, b, object, dict, depth)) &&
        !(list && deep_list(r, b, object, list, depth)))
        deep_fields(r, b, object, klass, depth);
    deep_add(b, "}");
}

size_t lunyx_reflect_format_deep(const LunyxReflect *r, uint64_t object,
                                 int depth, char *out, size_t capacity)
{
    DeepBuf b = { out, capacity, 0, 0 };

    if (!out || capacity == 0)
        return 0;
    out[0] = '\0';
    if (object == 0) {
        deep_add(&b, "null");
        return b.length;
    }
    deep_object(r, &b, (void *)(uintptr_t)object, depth);
    return b.length;
}

void *lunyx_reflect_field_ref(const LunyxReflect *r, void *object, const char *name)
{
    if (!object || !name || !r->object_class || !r->class_fields ||
        !r->field_name || !r->field_flags || !r->field_get_value ||
        !r->class_parent || !r->field_type)
        return NULL;
    if (!lunyx_ptr_plausible((uint64_t)(uintptr_t)object))
        return NULL;

    const void *klass = r->object_class(object);
    const void *field = klass ? find_field(r, klass, name, NULL) : NULL;
    if (!field || lunyx_reflect_classify(r, r->field_type(field)) != LUNYX_KIND_OBJECT)
        return NULL;

    void *value = NULL;
    r->field_get_value(object, field, &value);
    return lunyx_ptr_plausible((uint64_t)(uintptr_t)value) ? value : NULL;
}

int lunyx_reflect_field_scalar(const LunyxReflect *r, void *object, const char *a,
                               const char *b, LunyxFieldCache *cache,
                               uint64_t *out)
{
    if (!object || !a || !out || !r->object_class || !r->class_fields ||
        !r->field_name || !r->field_flags || !r->field_get_value ||
        !r->class_parent || !r->field_type)
        return 0;
    if (!lunyx_ptr_plausible((uint64_t)(uintptr_t)object))
        return 0;

    const void *klass = r->object_class(object);
    if (!klass)
        return 0;

    const void *field;
    LunyxKind kind;
    if (cache && cache->klass == klass && cache->field) {
        field = cache->field;
        kind = cache->kind;
    } else {
        field = find_field(r, klass, a, b);
        if (!field)
            return 0;
        kind = lunyx_reflect_classify(r, r->field_type(field));
        if (cache) {
            cache->klass = klass;
            cache->field = field;
            cache->kind = kind;
        }
    }
    if (kind == LUNYX_KIND_OBJECT || kind == LUNYX_KIND_STRING ||
        kind == LUNYX_KIND_UNKNOWN || kind == LUNYX_KIND_VOID ||
        kind == LUNYX_KIND_F32 || kind == LUNYX_KIND_F64)
        return 0;

    uint64_t value = 0;
    r->field_get_value(object, field, &value);
    *out = value;
    return 1;
}
