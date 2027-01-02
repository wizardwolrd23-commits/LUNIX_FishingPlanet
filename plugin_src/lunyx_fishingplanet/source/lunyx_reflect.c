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
                            char *out, size_t capacity)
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
                                  out + used, capacity - used - 2);
            out[used++] = '}';
            out[used] = '\0';
        }
        return used;
    }

    return lunyx_trace_format_value(out, capacity, kind, raw);
}
