#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "plugin_common.h"
#include "lunyx_file.h"
#include "lunyx_il2cpp.h"
#include "lunyx_reflect.h"
#include "lunyx_trace.h"
#include "lunyx_trace_config.h"
#include "lunyx_trace_parse.h"
#include "lunyx_trace_stub.h"

#define TRACE_CONFIG_PATH GOLDHEN_PATH "/lunyx_trace.txt"
#define TRACE_LOG_PATH GOLDHEN_PATH "/lunyx_trace_log.txt"
#define TRACE_MAX_ENTRIES 48
#define TRACE_LINE_MAX 1400
#define TRACE_DRAIN_TRIES 200

#define TRACE_O_WRONLY 0x0001
#define TRACE_O_APPEND 0x0008
#define TRACE_O_CREAT  0x0200

static const char g_template[] =
    "# LUNYX trace list. One method per line, no spaces needed:\n"
    "#   assembly|namespace|class|method|argc\n"
    "# namespace may be empty. argc -1 means any argument count.\n"
    "# Fill this from lunyx_candidates.txt. Example (NOT a real name):\n"
    "# Assembly-CSharp.dll||SomeClass|SomeMethod|-1\n";

/* Campo 0 do MethodInfo e methodPointer; campo 1, virtualMethodPointer nas
 * versoes que o tem. Mesma premissa de main.c. */
typedef struct {
    int used;
    void **slots;              /* MethodInfo* */
    void *original;
    char label[96];
    LunyxKind kinds[LUNYX_TRACE_MAX_PARAMS];
    size_t argc;
    int is_instance;
    LunyxKind ret_kind;
    const char *param_names[LUNYX_TRACE_MAX_PARAMS];
    const void *method;
    volatile unsigned calls;
} TraceSlot;

static TraceSlot g_slots[LUNYX_TRACE_SLOTS];
static unsigned g_slot_count;
static LunyxReflect g_reflect;
static int32_t g_log_fd = -1;
static volatile int g_installed;
static volatile unsigned g_inflight;
static volatile uint64_t g_sequence;
static LunyxTraceEntry g_entries[TRACE_MAX_ENTRIES];

static void log_line(const char *text, size_t length)
{
    if (g_log_fd >= 0 && length > 0)
        sceKernelWrite(g_log_fd, text, length);
}

static void log_printf(const char *format, ...)
    __attribute__((format(printf, 1, 2)));
static void log_printf(const char *format, ...)
{
    char line[TRACE_LINE_MAX];
    va_list args;

    va_start(args, format);
    int n = vsnprintf(line, sizeof(line) - 1, format, args);
    va_end(args);
    if (n < 0)
        return;
    if ((size_t)n > sizeof(line) - 2)
        n = (int)sizeof(line) - 2;
    line[n++] = '\n';
    log_line(line, (size_t)n);
}

static void append(char *line, size_t *used, const char *format, ...)
    __attribute__((format(printf, 3, 4)));
static void append(char *line, size_t *used, const char *format, ...)
{
    va_list args;

    if (*used >= TRACE_LINE_MAX - 1)
        return;
    va_start(args, format);
    int n = vsnprintf(line + *used, TRACE_LINE_MAX - *used, format, args);
    va_end(args);
    if (n < 0)
        return;
    *used += (size_t)n < TRACE_LINE_MAX - *used ? (size_t)n
                                                : TRACE_LINE_MAX - *used - 1;
}

/* Valor bruto do argumento conforme a convencao System V. */
static uint64_t arg_raw(const LunyxTraceFrame *frame, LunyxArgLoc loc)
{
    uint64_t value = 0;

    switch (loc.where) {
    case LUNYX_LOC_GP:
        value = frame->gp[loc.index];
        break;
    case LUNYX_LOC_SSE:
        memcpy(&value, frame->xmm[loc.index], sizeof(value));
        break;
    case LUNYX_LOC_STACK:
        value = frame->stack[loc.index];
        break;
    default:
        break;
    }
    return value;
}

static void *trace_enter(LunyxTraceFrame *frame)
{
    TraceSlot *slot = &g_slots[frame->slot % LUNYX_TRACE_SLOTS];

    __atomic_add_fetch(&g_inflight, 1, __ATOMIC_SEQ_CST);
    unsigned call = __atomic_add_fetch(&slot->calls, 1, __ATOMIC_SEQ_CST);

    if (call > LUNYX_TRACE_LOG_LIMIT) {
        /* Metodo chamado o tempo todo: so marca marcos redondos. */
        if (call == 1000 || call == 10000 || call == 100000 || call == 1000000)
            log_printf("[t=%llu] COUNT %s calls=%u (per-call lines stopped after %u)",
                       (unsigned long long)sceKernelGetProcessTime(),
                       slot->label, call, (unsigned)LUNYX_TRACE_LOG_LIMIT);
        frame->seq = 0;
        return slot->original;
    }

    uint64_t sequence = __atomic_add_fetch(&g_sequence, 1, __ATOMIC_SEQ_CST);
    frame->seq = sequence;

    char line[TRACE_LINE_MAX];
    size_t used = 0;
    append(line, &used, "[t=%llu #%llu] CALL %s",
           (unsigned long long)sceKernelGetProcessTime(),
           (unsigned long long)sequence, slot->label);

    LunyxArgLoc locs[LUNYX_TRACE_MAX_PARAMS];
    size_t located = lunyx_trace_assign(slot->kinds, slot->argc,
                                        slot->is_instance, locs);
    char text[TRACE_LINE_MAX / 2];

    if (slot->is_instance) {
        lunyx_reflect_format(&g_reflect, LUNYX_KIND_OBJECT, frame->gp[0], 1,
                             text, sizeof(text));
        append(line, &used, " this=%s", text);
    }
    for (size_t i = 0; i < slot->argc; i++) {
        if (i >= located) {
            append(line, &used, " arg%u=<not decoded>", (unsigned)i);
            break;
        }
        lunyx_reflect_format(&g_reflect, slot->kinds[i], arg_raw(frame, locs[i]),
                             1, text, sizeof(text));
        append(line, &used, " %s=%s",
               slot->param_names[i] ? slot->param_names[i] : "arg", text);
    }
    append(line, &used, " | raw rdi=%llx rsi=%llx rdx=%llx rcx=%llx r8=%llx r9=%llx",
           (unsigned long long)frame->gp[0], (unsigned long long)frame->gp[1],
           (unsigned long long)frame->gp[2], (unsigned long long)frame->gp[3],
           (unsigned long long)frame->gp[4], (unsigned long long)frame->gp[5]);
    line[used++] = '\n';
    log_line(line, used);

    return slot->original;
}

static void trace_leave(LunyxTraceFrame *frame)
{
    TraceSlot *slot = &g_slots[frame->slot % LUNYX_TRACE_SLOTS];

    if (frame->seq != 0) {
        char value[TRACE_LINE_MAX / 2];
        uint64_t raw = frame->ret_gp[0];

        if (lunyx_kind_is_sse(slot->ret_kind))
            memcpy(&raw, frame->ret_xmm[0], sizeof(raw));

        if (slot->ret_kind == LUNYX_KIND_VOID)
            snprintf(value, sizeof(value), "void");
        else if (slot->ret_kind == LUNYX_KIND_UNKNOWN)
            snprintf(value, sizeof(value), "<not decoded> raw rax=%llx",
                     (unsigned long long)frame->ret_gp[0]);
        else
            lunyx_reflect_format(&g_reflect, slot->ret_kind, raw, 1, value,
                                 sizeof(value));

        log_printf("[t=%llu #%llu] RET  %s -> %s",
                   (unsigned long long)sceKernelGetProcessTime(),
                   (unsigned long long)frame->seq, slot->label, value);
    }
    __atomic_sub_fetch(&g_inflight, 1, __ATOMIC_SEQ_CST);
}

/* Le assinatura do MethodInfo e prepara a entrada. 0 = nao registrar. */
static int describe(TraceSlot *slot, const void *method, const char *klass_name,
                    const char *method_name)
{
    uint32_t count = g_reflect.method_param_count(method);
    uint32_t iflags = 0;

    if (count > LUNYX_TRACE_MAX_PARAMS) {
        log_printf("SKIP %s.%s: %u parameters (limit %u)", klass_name,
                   method_name, (unsigned)count, (unsigned)LUNYX_TRACE_MAX_PARAMS);
        return 0;
    }

    slot->argc = count;
    slot->method = method;
    slot->is_instance =
        !(g_reflect.method_flags(method, &iflags) & LUNYX_METHOD_STATIC);
    for (uint32_t i = 0; i < count; i++) {
        slot->kinds[i] = lunyx_reflect_classify(
            &g_reflect, g_reflect.method_param(method, i));
        slot->param_names[i] =
            g_reflect.method_param_name
                ? g_reflect.method_param_name(method, i) : NULL;
    }
    slot->ret_kind = lunyx_reflect_classify(
        &g_reflect, g_reflect.method_return_type(method));
    snprintf(slot->label, sizeof(slot->label), "%s.%s", klass_name, method_name);
    return 1;
}

static void install_one(const char *assembly, const char *namespaze,
                        const char *class_name, const char *method_name,
                        int argc)
{
    if (g_slot_count >= LUNYX_TRACE_SLOTS) {
        log_printf("SKIP %s.%s: all %u entries used", class_name, method_name,
                   (unsigned)LUNYX_TRACE_SLOTS);
        return;
    }

    void *klass = lunyx_il2cpp_find_class(assembly, namespaze, class_name);
    if (!klass) {
        log_printf("NOT FOUND class %s in %s", class_name, assembly);
        return;
    }

    const void *method = lunyx_il2cpp_find_method(klass, method_name, argc);
    void **slots = (void **)(uintptr_t)method;
    if (!method || !lunyx_ptr_plausible((uint64_t)(uintptr_t)method) ||
        !slots[0]) {
        log_printf("NOT FOUND method %s.%s (argc %d)", class_name, method_name,
                   argc);
        return;
    }

    for (unsigned i = 0; i < g_slot_count; i++)
        if (g_slots[i].slots == slots) {
            log_printf("SKIP %s.%s: already traced", class_name, method_name);
            return;
        }

    TraceSlot *slot = &g_slots[g_slot_count];
    memset(slot, 0, sizeof(*slot));
    if (!describe(slot, method, class_name, method_name))
        return;

    slot->slots = slots;
    slot->original = slots[0];
    slot->used = 1;

    void *entry = lunyx_trace_stub_entry(g_slot_count);
    if (!entry)
        return;

    /* Tudo pronto antes de publicar o ponteiro novo. */
    ++g_slot_count;
    if (slots[1] == slot->original)
        __atomic_store_n(&slots[1], entry, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slots[0], entry, __ATOMIC_SEQ_CST);

    log_printf("HOOKED %s argc=%u instance=%d ret_kind=%d original=%p",
               slot->label, (unsigned)slot->argc, slot->is_instance,
               (int)slot->ret_kind, slot->original);
}

static size_t read_config_file(LunyxTraceEntry *out, size_t max)
{
    static char text[4096];
    int32_t fd = sceKernelOpen(TRACE_CONFIG_PATH, 0, 0);

    if (fd < 0) {
        LunyxFile file;
        if (lunyx_file_open(&file, TRACE_CONFIG_PATH, 0)) {
            lunyx_file_write(&file, g_template, sizeof(g_template) - 1);
            lunyx_file_close(&file);
        }
        return 0;
    }

    int64_t size = (int64_t)sceKernelRead(fd, text, sizeof(text) - 1);
    sceKernelClose(fd);
    if (size <= 0)
        return 0;
    return lunyx_trace_parse_text(text, (size_t)size, out, max);
}

void lunyx_trace_install(void)
{
    const char *missing = NULL;

    if (g_installed)
        return;

    if (!lunyx_reflect_load(&g_reflect, LUNYX_GROUP_TRACE, &missing)) {
        char message[96];
        snprintf(message, sizeof(message), "TRACE OFF, MISSING: %s", missing);
        NotifyStatic(TEX_ICON_SYSTEM, message);
        final_printf("[LUNYX][TRACE] Disabled, symbol missing: %s\n", missing);
        return;
    }

    size_t file_count = read_config_file(g_entries, TRACE_MAX_ENTRIES);

    unsigned set = 0;
    for (size_t i = 0; i < LUNYX_TRACE_DEFAULT_COUNT; i++)
        set += g_trace_defaults[i].class_name != LUNYX_UNSET;
    if (set == 0 && file_count == 0) {
        final_printf("[LUNYX][TRACE] Nothing to trace: table is UNSET and %s "
                     "has no entries.\n", TRACE_CONFIG_PATH);
        return;
    }

    g_log_fd = sceKernelOpen(TRACE_LOG_PATH,
                             TRACE_O_WRONLY | TRACE_O_CREAT | TRACE_O_APPEND,
                             0666);
    if (g_log_fd < 0) {
        final_printf("[LUNYX][TRACE] Cannot open %s: 0x%08x\n", TRACE_LOG_PATH,
                     (uint32_t)g_log_fd);
        g_log_fd = -1;
        return;
    }

    log_printf("=== LUNYX trace session (t=%llu) ===",
               (unsigned long long)sceKernelGetProcessTime());

    lunyx_trace_stub_set_handlers(trace_enter, trace_leave);

    for (size_t i = 0; i < LUNYX_TRACE_DEFAULT_COUNT; i++) {
        const LunyxTraceDefault *d = &g_trace_defaults[i];
        if (d->class_name == LUNYX_UNSET)
            log_printf("UNSET %s: class not known yet, not hooked", d->method);
        else
            install_one(d->assembly, d->namespaze ? d->namespaze : "",
                        d->class_name, d->method, d->argc);
    }
    for (size_t i = 0; i < file_count; i++)
        install_one(g_entries[i].assembly, g_entries[i].namespaze,
                    g_entries[i].class_name, g_entries[i].method,
                    g_entries[i].argc);

    g_installed = 1;

    char message[96];
    snprintf(message, sizeof(message), "LUNYX TRACE: %u METHODS HOOKED",
             g_slot_count);
    NotifyStatic(TEX_ICON_SYSTEM, message);
}

void lunyx_trace_stop(void)
{
    if (!g_installed)
        return;
    g_installed = 0;

    for (unsigned i = 0; i < g_slot_count; i++) {
        TraceSlot *slot = &g_slots[i];
        void *entry = lunyx_trace_stub_entry(i);

        if (slot->slots[1] == entry)
            __atomic_store_n(&slot->slots[1], slot->original, __ATOMIC_SEQ_CST);
        if (slot->slots[0] == entry)
            __atomic_store_n(&slot->slots[0], slot->original, __ATOMIC_SEQ_CST);
    }

    /* Espera chamadas que ja entraram nas entradas terminarem. Uma excecao
     * gerenciada que atravessa a entrada nao chega em trace_leave; nesse caso
     * o limite de tempo encerra a espera. */
    for (unsigned tries = 0; tries < TRACE_DRAIN_TRIES && g_inflight; tries++)
        sceKernelUsleep(10000);
    if (g_inflight)
        final_printf("[LUNYX][TRACE] %u call(s) still inside at unload.\n",
                     g_inflight);

    for (unsigned i = 0; i < g_slot_count; i++)
        log_printf("SUMMARY %s calls=%u", g_slots[i].label, g_slots[i].calls);

    if (g_log_fd >= 0) {
        sceKernelClose(g_log_fd);
        g_log_fd = -1;
    }
}
