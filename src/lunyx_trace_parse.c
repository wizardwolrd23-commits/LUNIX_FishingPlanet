#include <stdio.h>
#include <string.h>

#include "lunyx_trace_parse.h"

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static int copy_field(char *out, const char *begin, const char *end)
{
    while (begin < end && is_space(*begin))
        begin++;
    while (end > begin && is_space(end[-1]))
        end--;
    size_t length = (size_t)(end - begin);
    if (length >= LUNYX_TRACE_TEXT_MAX)
        return 0;
    memcpy(out, begin, length);
    out[length] = '\0';
    return 1;
}

int lunyx_trace_parse_line(const char *line, size_t length,
                           LunyxTraceEntry *out)
{
    if (!line || !out)
        return 0;

    const char *end = line + length;
    const char *fields[6];
    const char *ends[6];
    size_t count = 0;

    const char *start = line;
    while (start < end && is_space(*start))
        start++;
    if (start == end || *start == '#')
        return 0;

    fields[0] = start;
    for (const char *p = start; p <= end; p++) {
        if (p == end || *p == '|') {
            ends[count] = p;
            if (p == end) {
                count++;
                break;
            }
            if (++count == 6)
                break;
            fields[count] = p + 1;
        }
    }
    if ((count != 5 && count != 6) || ends[count - 1] != end)
        return 0;

    LunyxTraceEntry entry;
    memset(&entry, 0, sizeof(entry));
    if (!copy_field(entry.assembly, fields[0], ends[0]) ||
        !copy_field(entry.namespaze, fields[1], ends[1]) ||
        !copy_field(entry.class_name, fields[2], ends[2]) ||
        !copy_field(entry.method, fields[3], ends[3]))
        return 0;
    if (!entry.assembly[0] || !entry.class_name[0] || !entry.method[0])
        return 0;

    char number[16];
    if (!copy_field(number, fields[4], ends[4]) || number[0] == '\0')
        return 0;
    size_t i = number[0] == '-' ? 1 : 0;
    if (number[i] == '\0')
        return 0;
    int value = 0;
    for (size_t j = i; number[j]; j++) {
        if (number[j] < '0' || number[j] > '9' || j - i > 2)
            return 0;
        value = value * 10 + (number[j] - '0');
    }
    if (i)
        value = -value;
    if (value < -1 || value > 16)
        return 0;
    entry.argc = value;

    if (count == 6 && !copy_field(entry.sig, fields[5], ends[5]))
        return 0;

    *out = entry;
    return 1;
}

size_t lunyx_trace_parse_text(const char *text, size_t length,
                              LunyxTraceEntry *out, size_t max)
{
    size_t found = 0;
    size_t begin = 0;

    if (!text || !out)
        return 0;

    for (size_t i = 0; i <= length && found < max; i++) {
        if (i == length || text[i] == '\n') {
            if (lunyx_trace_parse_line(text + begin, i - begin, &out[found]))
                found++;
            begin = i + 1;
        }
    }
    return found;
}

int lunyx_trace_parse_delay(const char *text, size_t length, unsigned *seconds)
{
    size_t begin = 0;

    if (!text || !seconds)
        return 0;

    for (size_t i = 0; i <= length; i++) {
        if (i < length && text[i] != '\n')
            continue;

        const char *line = text + begin;
        const char *end = text + i;
        begin = i + 1;

        while (line < end && is_space(*line))
            line++;
        if (end - line < 6 || memcmp(line, "delay=", 6) != 0)
            continue;
        line += 6;

        unsigned value = 0;
        size_t digits = 0;
        while (line < end && *line >= '0' && *line <= '9' && digits < 4) {
            value = value * 10 + (unsigned)(*line - '0');
            line++;
            digits++;
        }
        while (line < end && is_space(*line))
            line++;
        if (digits == 0 || line != end || value > 600)
            return 0;
        *seconds = value;
        return 1;
    }
    return 0;
}

int lunyx_trace_parse_switch(const char *text, size_t length, const char *name,
                             int *value)
{
    size_t name_length = name ? strlen(name) : 0;
    size_t begin = 0;

    if (!text || !name || name_length == 0 || !value)
        return 0;

    for (size_t i = 0; i <= length; i++) {
        if (i < length && text[i] != '\n')
            continue;

        const char *line = text + begin;
        const char *end = text + i;
        begin = i + 1;

        while (line < end && is_space(*line))
            line++;
        if ((size_t)(end - line) < name_length + 2 ||
            memcmp(line, name, name_length) != 0 || line[name_length] != '=')
            continue;
        line += name_length + 1;
        if (*line != '0' && *line != '1')
            return 0;
        int parsed = *line - '0';
        line++;
        while (line < end && is_space(*line))
            line++;
        if (line != end)
            return 0;
        *value = parsed;
        return 1;
    }
    return 0;
}

LunyxKind lunyx_kind_from_element_type(int element_type)
{
    switch (element_type) {
    case LUNYX_ET_VOID: return LUNYX_KIND_VOID;
    case LUNYX_ET_BOOLEAN: return LUNYX_KIND_BOOL;
    case LUNYX_ET_CHAR: return LUNYX_KIND_CHAR;
    case LUNYX_ET_I1: return LUNYX_KIND_I8;
    case LUNYX_ET_U1: return LUNYX_KIND_U8;
    case LUNYX_ET_I2: return LUNYX_KIND_I16;
    case LUNYX_ET_U2: return LUNYX_KIND_U16;
    case LUNYX_ET_I4: return LUNYX_KIND_I32;
    case LUNYX_ET_U4: return LUNYX_KIND_U32;
    case LUNYX_ET_I8:
    case LUNYX_ET_I: return LUNYX_KIND_I64;
    case LUNYX_ET_U8:
    case LUNYX_ET_U: return LUNYX_KIND_U64;
    case LUNYX_ET_R4: return LUNYX_KIND_F32;
    case LUNYX_ET_R8: return LUNYX_KIND_F64;
    case LUNYX_ET_STRING: return LUNYX_KIND_STRING;
    case LUNYX_ET_CLASS:
    case LUNYX_ET_OBJECT:
    case LUNYX_ET_SZARRAY:
    case LUNYX_ET_ARRAY: return LUNYX_KIND_OBJECT;
    case LUNYX_ET_PTR:
    case LUNYX_ET_BYREF:
    case LUNYX_ET_FNPTR: return LUNYX_KIND_PTR;
    default: return LUNYX_KIND_UNKNOWN;
    }
}

int lunyx_kind_is_sse(LunyxKind kind)
{
    return kind == LUNYX_KIND_F32 || kind == LUNYX_KIND_F64;
}

size_t lunyx_kind_size(LunyxKind kind)
{
    switch (kind) {
    case LUNYX_KIND_BOOL:
    case LUNYX_KIND_I8:
    case LUNYX_KIND_U8: return 1;
    case LUNYX_KIND_CHAR:
    case LUNYX_KIND_I16:
    case LUNYX_KIND_U16: return 2;
    case LUNYX_KIND_I32:
    case LUNYX_KIND_U32:
    case LUNYX_KIND_F32: return 4;
    case LUNYX_KIND_I64:
    case LUNYX_KIND_U64:
    case LUNYX_KIND_F64:
    case LUNYX_KIND_STRING:
    case LUNYX_KIND_OBJECT:
    case LUNYX_KIND_PTR: return 8;
    default: return 0;
    }
}

size_t lunyx_trace_assign(const LunyxKind *kinds, size_t count,
                          int is_instance, LunyxArgLoc *locs)
{
    unsigned gp = 0, sse = 0, stack = 0;
    size_t located = 0;
    int stopped = 0;

    for (size_t i = 0; i < count; i++) {
        locs[i].where = LUNYX_LOC_NONE;
        locs[i].index = 0;
    }

    if (is_instance)
        gp = 1;

    for (size_t i = 0; i < count && !stopped; i++) {
        LunyxKind kind = kinds[i];
        if (kind == LUNYX_KIND_UNKNOWN || kind == LUNYX_KIND_VOID) {
            stopped = 1;
        } else if (lunyx_kind_is_sse(kind) && sse < LUNYX_TRACE_SSE_REGS) {
            locs[i].where = LUNYX_LOC_SSE;
            locs[i].index = sse++;
            located++;
        } else if (!lunyx_kind_is_sse(kind) && gp < LUNYX_TRACE_GP_REGS) {
            locs[i].where = LUNYX_LOC_GP;
            locs[i].index = gp++;
            located++;
        } else if (stack < LUNYX_TRACE_STACK_WORDS) {
            locs[i].where = LUNYX_LOC_STACK;
            locs[i].index = stack++;
            located++;
        } else {
            stopped = 1;
        }
    }
    return located;
}

size_t lunyx_trace_format_value(char *out, size_t capacity, LunyxKind kind,
                                uint64_t raw)
{
    int n;

    if (!out || capacity == 0)
        return 0;

    switch (kind) {
    case LUNYX_KIND_BOOL:
        n = snprintf(out, capacity, "%s", (raw & 0xff) ? "true" : "false");
        break;
    case LUNYX_KIND_CHAR:
        n = snprintf(out, capacity, "U+%04X", (unsigned)(raw & 0xffff));
        break;
    case LUNYX_KIND_I8:
        n = snprintf(out, capacity, "%d", (int)(int8_t)(raw & 0xff));
        break;
    case LUNYX_KIND_U8:
        n = snprintf(out, capacity, "%u", (unsigned)(raw & 0xff));
        break;
    case LUNYX_KIND_I16:
        n = snprintf(out, capacity, "%d", (int)(int16_t)(raw & 0xffff));
        break;
    case LUNYX_KIND_U16:
        n = snprintf(out, capacity, "%u", (unsigned)(raw & 0xffff));
        break;
    case LUNYX_KIND_I32:
        n = snprintf(out, capacity, "%d", (int)(int32_t)(raw & 0xffffffffu));
        break;
    case LUNYX_KIND_U32:
        n = snprintf(out, capacity, "%u", (unsigned)(raw & 0xffffffffu));
        break;
    case LUNYX_KIND_I64:
        n = snprintf(out, capacity, "%lld", (long long)(int64_t)raw);
        break;
    case LUNYX_KIND_U64:
        n = snprintf(out, capacity, "%llu", (unsigned long long)raw);
        break;
    case LUNYX_KIND_F32: {
        uint32_t bits = (uint32_t)(raw & 0xffffffffu);
        float value;
        memcpy(&value, &bits, sizeof(value));
        n = ((bits & 0x7f800000u) != 0x7f800000u) ? snprintf(out, capacity, "%.6g", (double)value)
                            : snprintf(out, capacity, "nonfinite");
        break;
    }
    case LUNYX_KIND_F64: {
        double value;
        memcpy(&value, &raw, sizeof(value));
        n = ((raw & 0x7ff0000000000000ull) != 0x7ff0000000000000ull) ? snprintf(out, capacity, "%.10g", value)
                            : snprintf(out, capacity, "nonfinite");
        break;
    }
    case LUNYX_KIND_STRING:
    case LUNYX_KIND_OBJECT:
    case LUNYX_KIND_PTR:
        n = snprintf(out, capacity, "0x%llx", (unsigned long long)raw);
        break;
    default:
        n = snprintf(out, capacity, "?");
        break;
    }

    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n >= capacity ? capacity - 1 : (size_t)n;
}

int lunyx_ptr_plausible(uint64_t pointer)
{
    return pointer >= 0x10000u && pointer < 0x0000800000000000ull &&
           (pointer & 7u) == 0;
}

size_t lunyx_utf16_to_utf8(const uint16_t *source, size_t length,
                           char *out, size_t capacity)
{
    size_t used = 0;

    if (!out || capacity == 0)
        return 0;
    out[0] = '\0';
    if (!source)
        return 0;

    for (size_t i = 0; i < length; i++) {
        uint32_t cp = source[i];
        if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < length &&
            source[i + 1] >= 0xdc00 && source[i + 1] <= 0xdfff) {
            cp = 0x10000u + ((cp - 0xd800u) << 10) + (source[i + 1] - 0xdc00u);
            i++;
        } else if (cp >= 0xd800 && cp <= 0xdfff) {
            cp = '?';
        } else if (cp < 0x20 || cp == 0x7f) {
            cp = '?';
        }

        char bytes[4];
        size_t size;
        if (cp < 0x80) {
            bytes[0] = (char)cp; size = 1;
        } else if (cp < 0x800) {
            bytes[0] = (char)(0xc0 | (cp >> 6));
            bytes[1] = (char)(0x80 | (cp & 0x3f)); size = 2;
        } else if (cp < 0x10000) {
            bytes[0] = (char)(0xe0 | (cp >> 12));
            bytes[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
            bytes[2] = (char)(0x80 | (cp & 0x3f)); size = 3;
        } else {
            bytes[0] = (char)(0xf0 | (cp >> 18));
            bytes[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
            bytes[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
            bytes[3] = (char)(0x80 | (cp & 0x3f)); size = 4;
        }
        if (used + size + 1 > capacity)
            break;
        memcpy(out + used, bytes, size);
        used += size;
    }
    out[used] = '\0';
    return used;
}

static int contains_nocase(const char *text, const char *word)
{
    size_t length = strlen(word);
    if (length == 0)
        return 0;
    for (; *text; text++) {
        size_t i = 0;
        while (i < length && text[i] &&
               lower(text[i]) == lower(word[i]))
            i++;
        if (i == length)
            return 1;
    }
    return 0;
}

int lunyx_name_matches_any(const char *name, const char *const *words,
                           size_t count)
{
    if (!name || !words)
        return 0;
    for (size_t i = 0; i < count; i++)
        if (words[i] && contains_nocase(name, words[i]))
            return 1;
    return 0;
}
