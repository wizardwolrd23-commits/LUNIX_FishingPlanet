#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "plugin_common.h"
#include <orbis/libkernel.h>
#include "lunyx_il2cpp.h"
#include "lunyx_diag.h"
#include "lunyx_trace.h"

#define LUNYX_MAX_MODULES 256
#define LUNYX_RETRIES 12
/* Nada do jogo e consultado enquanto ele carrega. */
#define LUNYX_INITIAL_DELAY_US 90000000
#define LUNYX_RETRY_DELAY_US 5000000
#define LUNYX_SLEEP_SLICE_US 100000

typedef struct {
    const char *name;
} LunyxSymbol;

static const LunyxSymbol g_symbols[] = {
    {"il2cpp_domain_get"},
    {"il2cpp_domain_get_assemblies"},
    {"il2cpp_thread_attach"},
    {"il2cpp_class_from_name"},
    {"il2cpp_class_get_method_from_name"},
    {"il2cpp_runtime_invoke"},
    {"il2cpp_object_new"},
    {"il2cpp_assembly_get_image"},
    {"il2cpp_image_get_name"},
    {"il2cpp_class_get_type"},
    {"il2cpp_type_get_object"},
    {"il2cpp_string_new"},
    /* Opcionais: a UI funciona sem eles, com menos protecao/diagnostico. */
    {"il2cpp_gchandle_new"},
    {"il2cpp_gchandle_free"},
    {"il2cpp_object_get_class"},
    {"il2cpp_class_get_name"},
    {"il2cpp_thread_detach"},
    /* Opcionais do diagnostico (dump e logger). Nomes da API publica do
     * IL2CPP; a lista bate com il2cpp-dumper/il2cpp_dump.js do projeto. Sem
     * algum deles o recurso correspondente fica desligado e avisa qual falta. */
    {"il2cpp_image_get_class_count"},
    {"il2cpp_image_get_class"},
    {"il2cpp_class_get_namespace"},
    {"il2cpp_class_get_parent"},
    {"il2cpp_class_get_declaring_type"},
    {"il2cpp_class_get_methods"},
    {"il2cpp_class_get_fields"},
    {"il2cpp_class_from_type"},
    {"il2cpp_class_is_enum"},
    {"il2cpp_class_is_valuetype"},
    {"il2cpp_class_enum_basetype"},
    {"il2cpp_method_get_name"},
    {"il2cpp_method_get_param_count"},
    {"il2cpp_method_get_param"},
    {"il2cpp_method_get_param_name"},
    {"il2cpp_method_get_return_type"},
    {"il2cpp_method_get_flags"},
    {"il2cpp_field_get_name"},
    {"il2cpp_field_get_type"},
    {"il2cpp_field_get_offset"},
    {"il2cpp_field_get_flags"},
    {"il2cpp_field_get_value"},
    {"il2cpp_type_get_type"},
    {"il2cpp_type_get_name"},
    {"il2cpp_type_is_byref"},
    {"il2cpp_free"},
    {"il2cpp_string_length"},
    {"il2cpp_string_chars"},
    {"il2cpp_object_unbox"},
    {"il2cpp_array_length"},
    {"il2cpp_array_object_header_size"},
    {"il2cpp_class_get_element_class"},
    {"il2cpp_class_array_element_size"}
};

#define LUNYX_SYMBOL_COUNT (sizeof(g_symbols) / sizeof(g_symbols[0]))
#define LUNYX_REQUIRED_SYMBOLS 12

static void *g_il2cpp_api[LUNYX_SYMBOL_COUNT];

static const void *g_hud_instance_getter; /* MethodInfo* */
static void *g_hud_update_method;
static void *volatile g_hud_update_info;  /* MethodInfo* */

static OrbisPthread g_thread;
static volatile int g_stop_thread;
static int g_thread_created;

static int g_module_map_logged;

enum {
    LUNYX_API_DOMAIN_GET = 0,
    LUNYX_API_DOMAIN_GET_ASSEMBLIES,
    LUNYX_API_THREAD_ATTACH,
    LUNYX_API_CLASS_FROM_NAME,
    LUNYX_API_CLASS_GET_METHOD_FROM_NAME,
    LUNYX_API_RUNTIME_INVOKE,
    LUNYX_API_OBJECT_NEW,
    LUNYX_API_ASSEMBLY_GET_IMAGE,
    LUNYX_API_IMAGE_GET_NAME,
    LUNYX_API_CLASS_GET_TYPE,
    LUNYX_API_TYPE_GET_OBJECT,
    LUNYX_API_STRING_NEW,
    LUNYX_API_GCHANDLE_NEW,
    LUNYX_API_GCHANDLE_FREE,
    LUNYX_API_OBJECT_GET_CLASS,
    LUNYX_API_CLASS_GET_NAME,
    LUNYX_API_THREAD_DETACH
};

typedef struct {
    void *methodPointer;
    void *virtualMethodPointer;
} LunyxMethodInfo;

typedef void *(*LunyxDomainGetFn)(void);
typedef void *(*LunyxThreadAttachFn)(void *domain);
typedef void (*LunyxThreadDetachFn)(void *thread);
static void *g_worker_il2cpp_thread;
typedef const void **(*LunyxDomainGetAssembliesFn)(
    const void *domain, size_t *count
);

typedef const void *(*LunyxAssemblyGetImageFn)(const void *assembly);
typedef const char *(*LunyxImageGetNameFn)(const void *image);
typedef void *(*LunyxClassFromNameFn)(const void *image, const char *namespaze, const char *name);
typedef const void *(*LunyxClassGetMethodFn)(void *klass, const char *name, int args_count);

static void inspect_il2cpp_runtime(void)
{
    LunyxDomainGetFn domain_get =
        (LunyxDomainGetFn)g_il2cpp_api[LUNYX_API_DOMAIN_GET];

    LunyxThreadAttachFn thread_attach =
        (LunyxThreadAttachFn)g_il2cpp_api[LUNYX_API_THREAD_ATTACH];

    LunyxDomainGetAssembliesFn get_assemblies =
        (LunyxDomainGetAssembliesFn)
        g_il2cpp_api[LUNYX_API_DOMAIN_GET_ASSEMBLIES];

    LunyxAssemblyGetImageFn assembly_get_image =
        (LunyxAssemblyGetImageFn)
        g_il2cpp_api[LUNYX_API_ASSEMBLY_GET_IMAGE];

    LunyxImageGetNameFn image_get_name =
        (LunyxImageGetNameFn)
        g_il2cpp_api[LUNYX_API_IMAGE_GET_NAME];
    LunyxClassFromNameFn class_from_name = (LunyxClassFromNameFn)g_il2cpp_api[LUNYX_API_CLASS_FROM_NAME];
    LunyxClassGetMethodFn class_get_method = (LunyxClassGetMethodFn)g_il2cpp_api[LUNYX_API_CLASS_GET_METHOD_FROM_NAME];

    if (!domain_get || !thread_attach || !get_assemblies ||
        !assembly_get_image || !image_get_name || !class_from_name || !class_get_method) {
        final_printf("[LUNYX][IL2CPP] Required API pointer missing.\n");
        NotifyStatic(TEX_ICON_SYSTEM, "IL2CPP API POINTER MISSING");
        return;
    }

    void *domain = domain_get();

    if (!domain) {
        final_printf("[LUNYX][IL2CPP] Domain is NULL.\n");
        NotifyStatic(TEX_ICON_SYSTEM, "IL2CPP DOMAIN NULL");
        return;
    }

    final_printf("[LUNYX][IL2CPP] Domain: %p\n", domain);
    NotifyStatic(TEX_ICON_SYSTEM, "IL2CPP DOMAIN OK");

    void *thread = thread_attach(domain);
    g_worker_il2cpp_thread = thread;

    if (!thread) {
        final_printf("[LUNYX][IL2CPP] Thread attach failed.\n");
        NotifyStatic(TEX_ICON_SYSTEM, "IL2CPP THREAD ATTACH FAILED");
        return;
    }

    size_t assembly_count = 0;
    const void **assemblies =
        get_assemblies(domain, &assembly_count);

    final_printf(
        "[LUNYX][IL2CPP] Thread attached: %p | Assemblies: %u | List: %p\n",
        thread, (unsigned)assembly_count, assemblies
    );
    char message[96];
    snprintf(message, sizeof(message), "IL2CPP ASSEMBLIES: %u",
             (unsigned)assembly_count);
    NotifyStatic(TEX_ICON_SYSTEM, message);

    if (!assemblies || assembly_count == 0) {
        NotifyStatic(TEX_ICON_SYSTEM, "IL2CPP ASSEMBLY LIST NULL");
        return;
    }

    for (size_t i = 0; i < assembly_count; ++i) {
        if (!assemblies[i])
            continue;

        const void *image = assembly_get_image(assemblies[i]);
        if (!image)
            continue;

        const char *name = image_get_name(image);
        if (name && strcmp(name, "Assembly-CSharp.dll") == 0) {
            final_printf("[LUNYX][IL2CPP] GAME IMAGE FOUND: %s\n", name);
            NotifyStatic(TEX_ICON_SYSTEM, "GAME ASSEMBLY FOUND");

            void *hud_class = class_from_name(image, "", "ShowHudElements");
            if (!hud_class) {
                NotifyStatic(TEX_ICON_SYSTEM, "HUD CLASS NOT FOUND");
                return;
            }

            NotifyStatic(TEX_ICON_SYSTEM, "HUD CLASS FOUND");
            const LunyxMethodInfo *instance_method =
                (const LunyxMethodInfo *)class_get_method(
                    hud_class, "get_Instance", 0
                );
            const LunyxMethodInfo *update_method =
                (const LunyxMethodInfo *)class_get_method(
                    hud_class, "Update", 0
                );

            if (instance_method && instance_method->methodPointer) {
                g_hud_instance_getter = instance_method;
                final_printf(
                    "[LUNYX][IL2CPP] get_Instance method: %p\\n",
                    instance_method->methodPointer
                );
                NotifyStatic(TEX_ICON_SYSTEM, "HUD GETTER POINTER FOUND");
            } else {
                NotifyStatic(TEX_ICON_SYSTEM, "HUD GETTER POINTER MISSING");
            }

            if (update_method && update_method->methodPointer) {
                g_hud_update_method = update_method->methodPointer;
                g_hud_update_info = (void *)update_method;
                final_printf(
                    "[LUNYX][IL2CPP] Update method: %p\\n",
                    update_method->methodPointer
                );
                NotifyStatic(TEX_ICON_SYSTEM, "HUD UPDATE POINTER FOUND");
            } else {
                NotifyStatic(TEX_ICON_SYSTEM, "HUD UPDATE POINTER MISSING");
            }
            return;
        }
    }

    NotifyStatic(TEX_ICON_SYSTEM, "GAME ASSEMBLY NOT FOUND");
}


/* A thread do plugin termina logo depois da consulta. Sem isto, o coletor de
 * memoria do jogo pode continuar contando com uma thread que nao existe. */
static void release_worker_thread(void)
{
    LunyxThreadDetachFn detach =
        (LunyxThreadDetachFn)g_il2cpp_api[LUNYX_API_THREAD_DETACH];

    if (detach && g_worker_il2cpp_thread)
        detach(g_worker_il2cpp_thread);
    g_worker_il2cpp_thread = NULL;
}

/* inspect_il2cpp_runtime sai cedo em alguns casos; o diagnostico precisa da
 * thread anexada de qualquer forma. thread_attach e idempotente. */
static void ensure_worker_thread(void)
{
    LunyxDomainGetFn domain_get =
        (LunyxDomainGetFn)g_il2cpp_api[LUNYX_API_DOMAIN_GET];
    LunyxThreadAttachFn thread_attach =
        (LunyxThreadAttachFn)g_il2cpp_api[LUNYX_API_THREAD_ATTACH];

    if (g_worker_il2cpp_thread || !domain_get || !thread_attach)
        return;

    void *domain = domain_get();
    if (domain)
        g_worker_il2cpp_thread = thread_attach(domain);
}

static int wait_interruptible(uint32_t duration_us)
{
    while (duration_us > 0) {
        if (g_stop_thread)
            return 0;

        uint32_t slice = duration_us > LUNYX_SLEEP_SLICE_US
            ? LUNYX_SLEEP_SLICE_US : duration_us;

        sceKernelUsleep(slice);
        duration_us -= slice;
    }

    return !g_stop_thread;
}

/* OpenOrbis declares these two as `void f();`, so call them through a typed pointer. */
typedef int32_t (*lunyx_get_module_list_fn)(OrbisKernelModule *, size_t, size_t *);
typedef int32_t (*lunyx_get_module_info_fn)(OrbisKernelModule, OrbisKernelModuleInfo *);

static unsigned probe_once(void)
{
    OrbisKernelModule modules[LUNYX_MAX_MODULES] = {0};
    uint8_t found_symbols[LUNYX_SYMBOL_COUNT] = {0};
    size_t count = 0;

    int32_t result = ((lunyx_get_module_list_fn)(void *)sceKernelGetModuleList)(
        modules, sizeof(modules), &count
    );

    if (result != 0) {
        final_printf(
            "[LUNYX][IL2CPP] ModuleList failed: 0x%08x\n",
            (uint32_t)result
        );
        return 0;
    }

    if (count > LUNYX_MAX_MODULES)
        count = LUNYX_MAX_MODULES;

    for (size_t i = 0; i < count; ++i) {
        OrbisKernelModuleInfo info = {0};
        info.size = sizeof(info);

        result = ((lunyx_get_module_info_fn)(void *)sceKernelGetModuleInfo)(modules[i], &info);
        if (result != 0)
            continue;

        if (!g_module_map_logged) {
            final_printf(
                "[LUNYX][MODULE] %s base=%p size=%u segments=%u\n",
                info.name,
                info.segmentInfo[0].address,
                info.segmentInfo[0].size,
                info.segmentCount
            );
        }

        for (size_t s = 0; s < LUNYX_SYMBOL_COUNT; ++s) {
            if (found_symbols[s])
                continue;

            void *address = NULL;
            result = sceKernelDlsym(
                modules[i], g_symbols[s].name, &address
            );

            if (result == 0 && address != NULL) {
                g_il2cpp_api[s] = address;
                found_symbols[s] = 1;
                final_printf(
                    "[LUNYX][IL2CPP] FOUND %s in %s @ %p\n",
                    g_symbols[s].name, info.name, address
                );
            }
        }
    }

    g_module_map_logged = 1;

    unsigned total_found = 0;
    for (size_t s = 0; s < LUNYX_SYMBOL_COUNT; ++s)
        total_found += found_symbols[s];

    return total_found;
}

static const char *first_missing_required(void)
{
    for (size_t s = 0; s < LUNYX_REQUIRED_SYMBOLS; ++s)
        if (!g_il2cpp_api[s])
            return g_symbols[s].name;

    return NULL;
}

static void *il2cpp_worker(void *args)
{
    (void)args;

    final_printf("[LUNYX][IL2CPP] Delayed worker started.\n");

    uint32_t delay_seconds = lunyx_trace_start_delay_seconds(
        LUNYX_INITIAL_DELAY_US / 1000000u);
    final_printf("[LUNYX][IL2CPP] Start delay: %u s\n", (unsigned)delay_seconds);
    if (!wait_interruptible(delay_seconds * 1000000u))
        return NULL;

    unsigned found = 0;

    for (unsigned attempt = 1; attempt <= LUNYX_RETRIES; ++attempt) {
        if (g_stop_thread)
            break;

        found = probe_once();

        final_printf(
            "[LUNYX][IL2CPP] Attempt %u/%u: %u/%u symbols.\n",
            attempt, LUNYX_RETRIES, found,
            (unsigned)LUNYX_SYMBOL_COUNT
        );

        if (!first_missing_required())
            break;

        if (attempt < LUNYX_RETRIES &&
            !wait_interruptible(LUNYX_RETRY_DELAY_US))
            break;
    }

    const char *missing = first_missing_required();
    if (!g_stop_thread && missing) {
        char message[96];
        snprintf(message, sizeof(message), "LUNYX MISSING: %s", missing);
        NotifyStatic(TEX_ICON_SYSTEM, message);
        final_printf("[LUNYX][IL2CPP] Missing symbol: %s\n", missing);
    }

    if (!g_stop_thread && !missing) {
        inspect_il2cpp_runtime();
        ensure_worker_thread();
        /* Somente leitura/registro; nenhum valor do jogo e alterado. */
        lunyx_diag_run(&g_stop_thread);
        if (!g_stop_thread)
            lunyx_trace_install();
        release_worker_thread();
    }

    if (!g_stop_thread) {
        char message[96];

        snprintf(
            message, sizeof(message),
            "LUNYX IL2CPP: %u/%u SYMBOLS",
            found, (unsigned)LUNYX_SYMBOL_COUNT
        );

        NotifyStatic(TEX_ICON_SYSTEM, message);
        final_printf("[LUNYX][IL2CPP] Delayed probe finished.\n");
    }

    return NULL;
}

int lunyx_il2cpp_start(void)
{
    if (g_thread_created)
        return 0;

    g_stop_thread = 0;

    int32_t result = scePthreadCreate(
        &g_thread, NULL, il2cpp_worker, NULL, "lunyx_il2cpp"
    );

    if (result != 0) {
        final_printf(
            "[LUNYX][IL2CPP] Thread creation failed: 0x%08x\n",
            (uint32_t)result
        );
        return result;
    }

    g_thread_created = 1;
    final_printf("[LUNYX][IL2CPP] Worker thread created.\n");
    return 0;
}

void lunyx_il2cpp_stop(void)
{
    if (!g_thread_created)
        return;

    g_stop_thread = 1;

    int32_t result = scePthreadJoin(g_thread, NULL);

    final_printf(
        "[LUNYX][IL2CPP] Worker joined: 0x%08x\n",
        (uint32_t)result
    );

    g_thread_created = 0;
}


const void *lunyx_il2cpp_get_hud_getter(void)
{
    return g_hud_instance_getter;
}

void *lunyx_il2cpp_get_hud_update(void)
{
    return g_hud_update_method;
}


void *lunyx_il2cpp_get_hud_update_info(void)
{
    return g_hud_update_info;
}

/* APIs de metadados e invocacao para a camada Unity UI. */
typedef const void *(*LunyxClassGetTypeFn)(void *klass);
typedef void *(*LunyxTypeGetObjectFn)(const void *type);
typedef void *(*LunyxStringNewFn)(const char *text);
typedef void *(*LunyxRuntimeInvokeFn)(
    const void *method, void *instance, void **args, void **exception
);

int lunyx_il2cpp_attach_current_thread(void)
{
    LunyxDomainGetFn domain_get =
        (LunyxDomainGetFn)g_il2cpp_api[LUNYX_API_DOMAIN_GET];
    LunyxThreadAttachFn thread_attach =
        (LunyxThreadAttachFn)g_il2cpp_api[LUNYX_API_THREAD_ATTACH];

    if (!domain_get || !thread_attach)
        return 0;

    void *domain = domain_get();
    if (!domain)
        return 0;

    return thread_attach(domain) != NULL;
}

void *lunyx_il2cpp_find_class(
    const char *assembly_name,
    const char *namespaze,
    const char *class_name
)
{
    LunyxDomainGetFn domain_get =
        (LunyxDomainGetFn)g_il2cpp_api[LUNYX_API_DOMAIN_GET];
    LunyxDomainGetAssembliesFn get_assemblies =
        (LunyxDomainGetAssembliesFn)g_il2cpp_api[LUNYX_API_DOMAIN_GET_ASSEMBLIES];
    LunyxAssemblyGetImageFn get_image =
        (LunyxAssemblyGetImageFn)g_il2cpp_api[LUNYX_API_ASSEMBLY_GET_IMAGE];
    LunyxImageGetNameFn get_name =
        (LunyxImageGetNameFn)g_il2cpp_api[LUNYX_API_IMAGE_GET_NAME];
    LunyxClassFromNameFn from_name =
        (LunyxClassFromNameFn)g_il2cpp_api[LUNYX_API_CLASS_FROM_NAME];

    if (!domain_get || !get_assemblies || !get_image ||
        !get_name || !from_name || !assembly_name || !class_name)
        return NULL;

    void *domain = domain_get();
    if (!domain)
        return NULL;

    size_t count = 0;
    const void **assemblies = get_assemblies(domain, &count);
    if (!assemblies)
        return NULL;

    for (size_t i = 0; i < count; ++i) {
        if (!assemblies[i])
            continue;

        const void *image = get_image(assemblies[i]);
        if (!image)
            continue;

        const char *name = get_name(image);
        if (name && strcmp(name, assembly_name) == 0)
            return from_name(image, namespaze ? namespaze : "", class_name);
    }

    return NULL;
}

const void *lunyx_il2cpp_find_method(
    void *klass, const char *name, int argument_count
)
{
    LunyxClassGetMethodFn get_method =
        (LunyxClassGetMethodFn)g_il2cpp_api[LUNYX_API_CLASS_GET_METHOD_FROM_NAME];

    if (!klass || !name || !get_method)
        return NULL;

    return get_method(klass, name, argument_count);
}

typedef void *(*LunyxObjectGetClassFn)(void *object);
typedef const char *(*LunyxClassGetNameFn)(void *klass);
typedef uintptr_t (*LunyxGcHandleNewFn)(void *object, int pinned);
typedef void (*LunyxGcHandleFreeFn)(uintptr_t handle);

static char g_last_exception[64];
static unsigned g_exception_logs;

const char *lunyx_il2cpp_last_exception(void)
{
    return g_last_exception;
}

int lunyx_il2cpp_invoke_ex(
    const void *method, void *instance, void **arguments, void **result
)
{
    LunyxRuntimeInvokeFn invoke =
        (LunyxRuntimeInvokeFn)g_il2cpp_api[LUNYX_API_RUNTIME_INVOKE];

    if (result)
        *result = NULL;

    g_last_exception[0] = '\0';

    if (!method || !invoke)
        return 0;

    void *exception = NULL;
    void *value = invoke(method, instance, arguments, &exception);

    if (exception) {
        LunyxObjectGetClassFn get_class =
            (LunyxObjectGetClassFn)g_il2cpp_api[LUNYX_API_OBJECT_GET_CLASS];
        LunyxClassGetNameFn get_name =
            (LunyxClassGetNameFn)g_il2cpp_api[LUNYX_API_CLASS_GET_NAME];
        void *klass = get_class ? get_class(exception) : NULL;
        const char *name = (klass && get_name) ? get_name(klass) : NULL;

        snprintf(g_last_exception, sizeof(g_last_exception), "%s",
                 name ? name : "exception");

        /* Limitado: esta funcao pode ser chamada em todos os frames. */
        if (g_exception_logs < 20) {
            ++g_exception_logs;
            final_printf("[LUNYX][IL2CPP] Invoke raised %s (%p)\n",
                         g_last_exception, exception);
        }
        return 0;
    }

    if (result)
        *result = value;
    return 1;
}

void *lunyx_il2cpp_invoke(
    const void *method, void *instance, void **arguments
)
{
    void *result = NULL;
    lunyx_il2cpp_invoke_ex(method, instance, arguments, &result);
    return result;
}

/* O retorno e uint32_t ou ponteiro conforme a versao do Unity. Guardar o
 * registrador inteiro e devolve-lo ao free funciona nos dois casos. */
uintptr_t lunyx_il2cpp_gchandle_new(void *object)
{
    LunyxGcHandleNewFn handle_new =
        (LunyxGcHandleNewFn)g_il2cpp_api[LUNYX_API_GCHANDLE_NEW];

    return (handle_new && object) ? handle_new(object, 0) : 0;
}

void lunyx_il2cpp_gchandle_free(uintptr_t handle)
{
    LunyxGcHandleFreeFn handle_free =
        (LunyxGcHandleFreeFn)g_il2cpp_api[LUNYX_API_GCHANDLE_FREE];

    if (handle_free && handle)
        handle_free(handle);
}

void *lunyx_il2cpp_object_class(void *object)
{
    LunyxObjectGetClassFn get_class =
        (LunyxObjectGetClassFn)g_il2cpp_api[LUNYX_API_OBJECT_GET_CLASS];

    return (get_class && object) ? get_class(object) : NULL;
}

const char *lunyx_il2cpp_object_class_name(void *object)
{
    LunyxClassGetNameFn get_name =
        (LunyxClassGetNameFn)g_il2cpp_api[LUNYX_API_CLASS_GET_NAME];
    void *klass = lunyx_il2cpp_object_class(object);

    return (klass && get_name) ? get_name(klass) : NULL;
}

void *lunyx_il2cpp_type_object(void *klass)
{
    LunyxClassGetTypeFn get_type =
        (LunyxClassGetTypeFn)g_il2cpp_api[LUNYX_API_CLASS_GET_TYPE];
    LunyxTypeGetObjectFn type_object =
        (LunyxTypeGetObjectFn)g_il2cpp_api[LUNYX_API_TYPE_GET_OBJECT];

    if (!klass || !get_type || !type_object)
        return NULL;

    const void *type = get_type(klass);
    return type ? type_object(type) : NULL;
}

void *lunyx_il2cpp_new_string(const char *text)
{
    LunyxStringNewFn string_new =
        (LunyxStringNewFn)g_il2cpp_api[LUNYX_API_STRING_NEW];

    return (string_new && text) ? string_new(text) : NULL;
}

void *lunyx_il2cpp_symbol(const char *name)
{
    if (!name)
        return NULL;

    for (size_t s = 0; s < LUNYX_SYMBOL_COUNT; ++s)
        if (strcmp(g_symbols[s].name, name) == 0)
            return g_il2cpp_api[s];

    return NULL;
}
