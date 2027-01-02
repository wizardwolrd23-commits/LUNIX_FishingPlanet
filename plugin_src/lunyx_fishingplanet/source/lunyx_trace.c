#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>
#include <HDE64.h>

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
#define TRACE_LINE_MAX 3072
#define TRACE_DRAIN_TRIES 200

#define TRACE_O_WRONLY 0x0001
#define TRACE_O_APPEND 0x0008
#define TRACE_O_CREAT  0x0200

static const char g_template[] =
    "# LUNYX trace list. One method per line, no spaces needed:\n"
    "#   assembly|namespace|class|method|argc\n"
    "# namespace may be empty. argc -1 means any argument count.\n"
    "# delay=N waits N seconds (0 to 600) after the game starts before the plugin\n"
    "# touches it. Default 90. A short delay can crash the game while it loads.\n"
    "# Example: delay=30\n"
    "# Add a line mode=swap to turn the code hook off (pointer swap only).\n"
    "# Switches (1 = on, 0 = off), one per line, to find what crashes the game:\n"
    "#   net=0    do not hook the network methods (Photon send/receive)\n"
    "#   deep=0   network hooks log only the code and a count, no bodies\n"
    "#   watch=1  turn on the attacking-fish watcher (default 0)\n"
    "# Defaults: net=1 deep=1 watch=0.\n"
    "# A nested class is written Outer.Inner, for example GameFactory.RodSlot.\n"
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
    volatile int detoured;     /* 1 = hook no codigo; original = det.StubPtr */
    int deep;                  /* argumentos/retorno lidos em profundidade */
    unsigned limit;            /* linhas por chamada gravadas neste metodo */
    int expand_this;           /* "this" com campos simples */
    int net;                   /* rede: chamada quente, so codigo + contagem */
    int trigger;               /* abre a janela de corpos completos */
    int code_from_object;      /* codigo vem de um campo do 1o argumento */
    const char *code_field_a, *code_field_b;
    const char *code_name;
    LunyxFieldCache code_cache;
    Detour det;
} TraceSlot;

/* Chaves de lunyx_trace.txt (ver g_template). */
static int g_net_on = 1;
static int g_deep_on = 1;
static int g_watch_on;

static TraceSlot g_slots[LUNYX_TRACE_SLOTS];
static unsigned g_slot_count;
static LunyxReflect g_reflect;
static int32_t g_log_fd = -1;
static volatile int g_installed;
static volatile unsigned g_inflight;
static volatile uint64_t g_sequence;
static LunyxTraceEntry g_entries[TRACE_MAX_ENTRIES];
static int g_use_detour = LUNYX_TRACE_USE_DETOUR;

static void log_line(const char *text, size_t length)
{
    static volatile uint64_t last_sync;
    int32_t fd = g_log_fd;      /* uma leitura so: stop pode zerar a qualquer hora */

    if (fd < 0 || length == 0)
        return;
    sceKernelWrite(fd, text, length);

    /* No maximo uma vez por segundo, para o arquivo estar em disco sem
     * precisar fechar o jogo. */
    uint64_t now = sceKernelGetProcessTime();
    if (now - last_sync >= 1000000) {
        last_sync = now;
        sceKernelFsync(fd);
    }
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

int lunyx_trace_active(void)
{
    return g_log_fd >= 0;
}

void lunyx_trace_note(const char *format, ...)
{
    char line[TRACE_LINE_MAX];
    va_list args;

    if (g_log_fd < 0)
        return;

    int used = snprintf(line, sizeof(line) - 2, "[t=%llu] NOTE ",
                        (unsigned long long)sceKernelGetProcessTime());
    va_start(args, format);
    int n = vsnprintf(line + used, sizeof(line) - 2 - (size_t)used, format, args);
    va_end(args);
    if (n < 0)
        return;
    used += n;
    if (used > (int)sizeof(line) - 2)
        used = (int)sizeof(line) - 2;
    line[used++] = '\n';
    log_line(line, (size_t)used);
}

size_t lunyx_trace_describe_object(void *object, char *out, size_t capacity,
                                   int skip_floats)
{
    if (out && capacity)
        out[0] = '\0';
    if (g_log_fd < 0 || !out || capacity == 0)
        return 0;
    return lunyx_reflect_format(&g_reflect, LUNYX_KIND_OBJECT,
                                (uint64_t)(uintptr_t)object, skip_floats ? 2 : 1, out,
                                capacity);
}

void *lunyx_trace_read_ref_field(void *object, const char *name)
{
    if (g_log_fd < 0)
        return NULL;
    return lunyx_reflect_field_ref(&g_reflect, object, name);
}

int lunyx_trace_watch_enabled(void)
{
    return g_watch_on;
}

/* ------------------------------------------------------------------ */
/* Metodos de rede: chamadas muito frequentes. Na chamada so le o codigo (um
 * inteiro) e conta; a linha curta vai para um anel e e escrita depois, fora
 * do metodo do jogo (lunyx_trace_flush). O corpo completo (objetos) so e
 * lido para codigos raros ou dentro da janela aberta por captura, guardar,
 * soltar e venda. Limites abaixo sao escolha minha, sem base no jogo. */

#define NET_BODY_FIRST 3            /* corpos por (metodo, codigo) */
#define NET_SHORT_FIRST 5           /* linhas curtas por (metodo, codigo) */
#define NET_SHORT_EVERY 25          /* depois, 1 linha a cada N chamadas */
#define WINDOW_US 10000000u         /* janela de corpos apos um gatilho */
#define WINDOW_BODIES 120
#define RING_SIZE 1024
#define CODE_TABLE 160

typedef struct {
    uint64_t time;
    uint64_t seq;
    int32_t code;
    uint32_t count;
    uint8_t slot;
    uint8_t noisy;
} RingEntry;

typedef struct {
    uint8_t slot;
    int32_t code;
    uint32_t count;
} CodeCount;

static RingEntry g_ring[RING_SIZE];
static unsigned g_ring_head, g_ring_tail, g_ring_dropped;
static CodeCount g_codes[CODE_TABLE];
static unsigned g_code_used;
static volatile int g_lock;
static volatile uint64_t g_window_until;
static volatile int g_window_bodies;

static int lock_try(void)
{
    for (int i = 0; i < 2000; i++)
        if (!__atomic_exchange_n(&g_lock, 1, __ATOMIC_ACQUIRE))
            return 1;
    return 0;
}

static void lock_release(void)
{
    __atomic_store_n(&g_lock, 0, __ATOMIC_RELEASE);
}

/* Conta (metodo, codigo); devolve o total, 0 se nao deu para contar. */
static uint32_t code_bump(unsigned slot, int32_t code)
{
    uint32_t result = 0;

    if (!lock_try())
        return 0;
    for (unsigned i = 0; i < g_code_used; i++)
        if (g_codes[i].slot == slot && g_codes[i].code == code) {
            result = ++g_codes[i].count;
            break;
        }
    if (!result && g_code_used < CODE_TABLE) {
        g_codes[g_code_used].slot = (uint8_t)slot;
        g_codes[g_code_used].code = code;
        g_codes[g_code_used].count = 1;
        g_code_used++;
        result = 1;
    } else if (!result) {
        result = 0xffffffffu;       /* tabela cheia: trata como muito visto */
    }
    lock_release();
    return result;
}

static void ring_push(unsigned slot, uint64_t seq, int32_t code, uint32_t count,
                      int noisy)
{
    if (!lock_try())
        return;
    if (g_ring_head - g_ring_tail >= RING_SIZE) {
        g_ring_dropped++;
    } else {
        RingEntry *e = &g_ring[g_ring_head % RING_SIZE];
        e->time = sceKernelGetProcessTime();
        e->seq = seq;
        e->code = code;
        e->count = count;
        e->slot = (uint8_t)slot;
        e->noisy = (uint8_t)noisy;
        g_ring_head++;
    }
    lock_release();
}

/* Escreve o que esta no anel. Chamar fora dos metodos do jogo (o HUD chama a
 * cada quadro) e antes de gravar um corpo, para manter a ordem. */
void lunyx_trace_flush(void)
{
    RingEntry batch[64];

    for (int round = 0; round < 16; round++) {
        unsigned n = 0, dropped = 0;

        if (!lock_try())
            return;
        while (g_ring_tail != g_ring_head && n < 64)
            batch[n++] = g_ring[g_ring_tail++ % RING_SIZE];
        dropped = g_ring_dropped;
        g_ring_dropped = 0;
        lock_release();

        if (dropped)
            log_printf("DROPPED %u short lines (ring full)", dropped);
        for (unsigned i = 0; i < n; i++) {
            const TraceSlot *slot = &g_slots[batch[i].slot % LUNYX_TRACE_SLOTS];
            log_printf("[t=%llu #%llu] CALL %s %s=%d n=%u (count only%s)",
                       (unsigned long long)batch[i].time,
                       (unsigned long long)batch[i].seq, slot->label,
                       slot->code_name ? slot->code_name : "code",
                       (int)batch[i].code, (unsigned)batch[i].count,
                       batch[i].noisy ? ", noisy code" : "");
        }
        if (n < 64)
            return;
    }
}

static int is_noisy(const TraceSlot *slot, int32_t code)
{
    /* Pedido do usuario via coordenador: acao 3 e 7 so contam. */
    return strstr(slot->label, "SendGameAction") != NULL &&
           (code == 3 || code == 7);
}

/* Define como ler o codigo e se e metodo de rede / gatilho, so pelo nome. */
static void classify_slot(TraceSlot *slot, const char *klass, const char *method)
{
    if (strstr(klass, "LoadbalancingPeer") && strcmp(method, "SendOperation") == 0) {
        slot->net = 1;
        slot->code_name = "operationCode";
    } else if (strcmp(klass, "PhotonServerConnection") == 0) {
        if (strcmp(method, "SendGameAction") == 0) {
            slot->net = 1;
            slot->code_name = "actionCode";
        } else if (strcmp(method, "Request") == 0 ||
                   strcmp(method, "Execute") == 0) {
            slot->net = 1;
            slot->code_from_object = 1;
            slot->code_field_a = "OperationCode";
            slot->code_name = "operationCode";
        } else if (strcmp(method, "OnOperationResponse") == 0) {
            slot->net = 1;
            slot->code_from_object = 1;
            slot->code_field_a = "OperationCode";
            slot->code_name = "responseCode";
        } else if (strcmp(method, "OnEvent") == 0) {
            slot->net = 1;
            slot->code_from_object = 1;
            slot->code_field_a = "Code";
            slot->code_name = "eventCode";
        }
    }

    static const char *const triggers[] = {
        "Game.CatchFish", "CatchedFishInfoHandler.FishSpawnerFishCaught",
        "CatchedFishInfoHandler.KeepnetOnClick",
        "CatchedFishInfoHandler.ReleaseClick",
        "PhotonServerConnection.ReleaseFishFromFishCage",
        "ShowDetailedInfo.SellClick", "TransferToLocation.FishSold",
        "TournamentHelper.EndFishSold", "GameFactory.RodSlot.OnFishCaught",
        "PhotonServerConnection.HandleMissionReward",
        "PhotonServerConnection.ParseMoneyReward"
    };
    for (size_t i = 0; i < sizeof(triggers) / sizeof(triggers[0]); i++)
        if (strcmp(slot->label, triggers[i]) == 0)
            slot->trigger = 1;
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

static void slot_format(const TraceSlot *slot, LunyxKind kind, uint64_t raw,
                        int is_this, char *out, size_t capacity)
{
    if (g_deep_on && slot->deep && !is_this && kind == LUNYX_KIND_OBJECT)
        lunyx_reflect_format_deep(&g_reflect, raw, 3, out, capacity);
    else
        lunyx_reflect_format(&g_reflect, kind, raw,
                             is_this ? slot->expand_this : 1, out, capacity);
}

/* No hook de codigo, StubPtr e gravado pelo SDK antes de alterar o metodo. */
static void *slot_original(TraceSlot *slot)
{
    return slot->detoured ? slot->det.StubPtr : slot->original;
}

static void *trace_enter(LunyxTraceFrame *frame)
{
    TraceSlot *slot = &g_slots[frame->slot % LUNYX_TRACE_SLOTS];

    __atomic_add_fetch(&g_inflight, 1, __ATOMIC_SEQ_CST);
    unsigned call = __atomic_add_fetch(&slot->calls, 1, __ATOMIC_SEQ_CST);
    int32_t net_code = 0;
    uint32_t net_count = 0;

    if (slot->trigger) {
        g_window_until = sceKernelGetProcessTime() + WINDOW_US;
        g_window_bodies = WINDOW_BODIES;
    }

    if (slot->net) {
        /* Caminho quente: so o codigo (inteiro) e uma contagem. */
        LunyxArgLoc locs0[LUNYX_TRACE_MAX_PARAMS];
        uint64_t raw = 0;
        int have = 0;

        if (slot->code_from_object) {
            if (frame->gp[1] && g_reflect.field_get_value)
                have = lunyx_reflect_field_scalar(&g_reflect,
                           (void *)(uintptr_t)frame->gp[1], slot->code_field_a,
                           slot->code_field_b, &slot->code_cache, &raw);
        } else if (lunyx_trace_assign(slot->kinds, slot->argc, slot->is_instance,
                                      locs0) >= 1) {
            raw = arg_raw(frame, locs0[0]);
            have = 1;
        }
        net_code = have ? (int32_t)(raw & 0xffffffffu) : -1;
        if (have && slot->kinds[0] == LUNYX_KIND_U8 && !slot->code_from_object)
            net_code = (int32_t)(raw & 0xffu);
        net_count = code_bump((unsigned)(slot - g_slots), net_code);

        int noisy = is_noisy(slot, net_code);
        int body = 0;
        if (!noisy && net_count != 0 && g_deep_on) {
            if (net_count <= NET_BODY_FIRST)
                body = 1;
            else if (sceKernelGetProcessTime() < g_window_until &&
                     __atomic_sub_fetch(&g_window_bodies, 1, __ATOMIC_SEQ_CST) >= 0)
                body = 1;
        }
        if (!body) {
            uint64_t seq = __atomic_add_fetch(&g_sequence, 1, __ATOMIC_SEQ_CST);
            if (net_count != 0 &&
                (noisy ? (net_count <= 3 || net_count % 200 == 0)
                       : (net_count <= NET_SHORT_FIRST ||
                          net_count % NET_SHORT_EVERY == 0)))
                ring_push((unsigned)(slot - g_slots), seq, net_code, net_count,
                          noisy);
            frame->seq = 0;
            return slot_original(slot);
        }
    }

    if (!slot->net && call > slot->limit) {
        /* Metodo chamado o tempo todo: so marca marcos redondos. */
        if (call == 1000 || call == 10000 || call == 100000 || call == 1000000)
            log_printf("[t=%llu] COUNT %s calls=%u (per-call lines stopped after %u)",
                       (unsigned long long)sceKernelGetProcessTime(),
                       slot->label, call, slot->limit);
        frame->seq = 0;
        return slot_original(slot);
    }

    uint64_t sequence = __atomic_add_fetch(&g_sequence, 1, __ATOMIC_SEQ_CST);
    frame->seq = sequence;

    if (slot->net) {
        /* Mantem a ordem e deixa uma pista no arquivo caso a leitura do
         * corpo derrube o jogo: a ultima linha seria esta ENTER. */
        lunyx_trace_flush();
        log_printf("[t=%llu #%llu] ENTER %s %s=%d n=%u (reading body)",
                   (unsigned long long)sceKernelGetProcessTime(),
                   (unsigned long long)sequence, slot->label,
                   slot->code_name ? slot->code_name : "code", (int)net_code,
                   (unsigned)net_count);
    }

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
        /* Sem campos por padrao: 'this' costuma ser uma tela com dezenas deles. */
        slot_format(slot, LUNYX_KIND_OBJECT, frame->gp[0], 1, text, sizeof(text));
        append(line, &used, " this=%s", text);
    }
    for (size_t i = 0; i < slot->argc; i++) {
        if (i >= located) {
            append(line, &used, " arg%u=<not decoded>", (unsigned)i);
            break;
        }
        slot_format(slot, slot->kinds[i], arg_raw(frame, locs[i]), 0, text,
                    sizeof(text));
        append(line, &used, " %s=%s",
               slot->param_names[i] ? slot->param_names[i] : "arg", text);
    }
    append(line, &used, " | raw rdi=%llx rsi=%llx rdx=%llx rcx=%llx r8=%llx r9=%llx"
                        " stack=%llx,%llx,%llx,%llx",
           (unsigned long long)frame->gp[0], (unsigned long long)frame->gp[1],
           (unsigned long long)frame->gp[2], (unsigned long long)frame->gp[3],
           (unsigned long long)frame->gp[4], (unsigned long long)frame->gp[5],
           (unsigned long long)frame->stack[0], (unsigned long long)frame->stack[1],
           (unsigned long long)frame->stack[2], (unsigned long long)frame->stack[3]);
    line[used++] = '\n';
    log_line(line, used);

    return slot_original(slot);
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
            slot_format(slot, slot->ret_kind, raw, 0, value, sizeof(value));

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
    /* Regras minhas, so de formato de log: respostas do servidor saem em
     * profundidade; "this" com campos para peixe e vara. */
    slot->deep = strstr(klass_name, "PhotonServerConnection") != NULL ||
                 strstr(klass_name, "Peer") != NULL;
    slot->limit = slot->deep ? LUNYX_TRACE_NET_LOG_LIMIT : LUNYX_TRACE_LOG_LIMIT;
    slot->expand_this = strncmp(klass_name, "Fish", 4) == 0 ||
                        strstr(klass_name, "RodSlot") != NULL;
    classify_slot(slot, klass_name, method_name);
    return 1;
}

/* Procura classe aninhada ("Externa.Interna") ou sem namespace que
 * il2cpp_class_from_name nao acha. Varre a imagem; 1a ocorrencia vale. */
static void *find_class_scan(const char *assembly, const char *wanted)
{
    const void *image = lunyx_reflect_find_image(&g_reflect, assembly);
    char outer[LUNYX_TRACE_TEXT_MAX] = "";
    const char *inner = wanted;
    const char *dot = strrchr(wanted, '.');

    if (dot) {
        size_t n = (size_t)(dot - wanted);
        if (n >= sizeof(outer))
            return NULL;
        memcpy(outer, wanted, n);
        outer[n] = '\0';
        inner = dot + 1;
    }
    if (!image || !g_reflect.image_class_count || !g_reflect.image_class ||
        !g_reflect.class_name)
        return NULL;
    if (outer[0] && !g_reflect.class_declaring_type)
        return NULL;

    size_t count = g_reflect.image_class_count(image);
    for (size_t i = 0; i < count && i < 200000; i++) {
        const void *klass = g_reflect.image_class(image, i);
        const char *name = klass ? g_reflect.class_name(klass) : NULL;
        if (!name || strcmp(name, inner) != 0)
            continue;
        if (!outer[0])
            return (void *)(uintptr_t)klass;
        const void *declaring = g_reflect.class_declaring_type(klass);
        const char *declaring_name = declaring ? g_reflect.class_name(declaring)
                                               : NULL;
        if (declaring_name && strcmp(declaring_name, outer) == 0)
            return (void *)(uintptr_t)klass;
    }
    return NULL;
}

/* O SDK copia o inicio da funcao sem ajustar nada. So aceita se os primeiros
 * bytes (o que o salto de 14 bytes cobre) nao tem desvio relativo, acesso
 * relativo a RIP nem retorno. 1 = seguro; senao 0 e 'why' diz o motivo. */
static int prologue_safe(const uint8_t *code, const char **why)
{
    size_t offset = 0;

    while (offset < 14) {
        hde64s hs;
        unsigned length = hde64_disasm(code + offset, &hs);

        if (length == 0 || (hs.flags & F_ERROR)) {
            *why = "undecodable bytes";
            return 0;
        }
        if (hs.flags & F_RELATIVE) {
            *why = "relative branch in first bytes";
            return 0;
        }
        if ((hs.flags & F_MODRM) && hs.modrm_mod == 0 && hs.modrm_rm == 5) {
            *why = "RIP-relative access in first bytes";
            return 0;
        }
        if (hs.opcode == 0xc3 || hs.opcode == 0xc2 || hs.opcode == 0xcc) {
            *why = "function too short";
            return 0;
        }
        offset += length;
    }
    return 1;
}

static void log_bytes(const char *label, const uint8_t *code)
{
    char hex[3 * 32 + 1];

    for (size_t i = 0; i < 32; i++)
        snprintf(hex + i * 3, 4, "%02x ", code[i]);
    log_printf("BYTES %s @%p: %s", label, (const void *)code, hex);
}

/* Tenta o hook no codigo. 1 = feito; 0 = nada foi alterado. */
static int hook_code(TraceSlot *slot, void *entry)
{
    const char *why = NULL;

    if (!g_use_detour)
        return 0;
    log_bytes(slot->label, (const uint8_t *)slot->original);
    if (!prologue_safe((const uint8_t *)slot->original, &why)) {
        log_printf("NO CODE HOOK %s: %s; using pointer swap", slot->label, why);
        return 0;
    }

    Detour_Construct(&slot->det, DetourMode_x64);
    slot->detoured = 1;
    void *stub = Detour_DetourFunction(&slot->det, (uint64_t)(uintptr_t)slot->original,
                                       entry);
    if (!stub) {
        /* O SDK so falha antes de alterar o metodo. */
        slot->detoured = 0;
        log_printf("NO CODE HOOK %s: SDK refused; using pointer swap",
                   slot->label);
        return 0;
    }
    return 1;
}

/* Metodo por nome e argc; com 'sig', so o que tem um parametro cujo tipo
 * contem esse texto (separa sobrecargas). NULL se nao achou. */
static const void *find_method_sig(void *klass, const char *name, int argc,
                                   const char *sig)
{
    if (!sig || !sig[0])
        return lunyx_il2cpp_find_method(klass, name, argc);
    if (!g_reflect.class_methods || !g_reflect.method_name)
        return NULL;

    void *iter = NULL;
    for (int i = 0; i < 4000; i++) {
        const void *method = g_reflect.class_methods(klass, &iter);
        if (!method)
            break;
        const char *candidate = g_reflect.method_name(method);
        uint32_t count = g_reflect.method_param_count(method);
        if (!candidate || strcmp(candidate, name) != 0 ||
            (argc >= 0 && (int)count != argc))
            continue;
        for (uint32_t p = 0; p < count; p++) {
            char type[200];
            lunyx_reflect_type_name(&g_reflect, g_reflect.method_param(method, p),
                                    type, sizeof(type));
            if (strstr(type, sig))
                return method;
        }
    }
    return NULL;
}

static void install_one(const char *assembly, const char *namespaze,
                        const char *class_name, const char *method_name,
                        int argc, const char *sig)
{
    if (g_slot_count >= LUNYX_TRACE_SLOTS) {
        log_printf("SKIP %s.%s: all %u entries used", class_name, method_name,
                   (unsigned)LUNYX_TRACE_SLOTS);
        return;
    }

    if (!g_net_on) {
        TraceSlot probe;
        memset(&probe, 0, sizeof(probe));
        snprintf(probe.label, sizeof(probe.label), "%s.%s", class_name, method_name);
        classify_slot(&probe, class_name, method_name);
        if (probe.net) {
            log_printf("SKIP %s: net=0 in lunyx_trace.txt", probe.label);
            return;
        }
    }

    void *klass = strchr(class_name, '.')
                      ? NULL
                      : lunyx_il2cpp_find_class(assembly, namespaze, class_name);
    if (!klass)
        klass = find_class_scan(assembly, class_name);
    if (!klass) {
        log_printf("NOT FOUND class %s in %s", class_name, assembly);
        return;
    }

    const void *method = find_method_sig(klass, method_name, argc, sig);
    void **slots = (void **)(uintptr_t)method;
    if (!method || !lunyx_ptr_plausible((uint64_t)(uintptr_t)method) ||
        !slots[0]) {
        log_printf("NOT FOUND method %s.%s (argc %d, sig %s)", class_name,
                   method_name, argc, sig ? sig : "-");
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

    /* Tudo pronto antes de publicar o hook. */
    ++g_slot_count;
    if (hook_code(slot, entry)) {
        log_printf("HOOKED(code) %s argc=%u instance=%d ret_kind=%d function=%p stub=%p",
                   slot->label, (unsigned)slot->argc, slot->is_instance,
                   (int)slot->ret_kind, slot->original, slot->det.StubPtr);
        return;
    }

    if (slots[1] == slot->original)
        __atomic_store_n(&slots[1], entry, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slots[0], entry, __ATOMIC_SEQ_CST);

    log_printf("HOOKED(swap) %s argc=%u instance=%d ret_kind=%d original=%p",
               slot->label, (unsigned)slot->argc, slot->is_instance,
               (int)slot->ret_kind, slot->original);
}

static size_t read_config_file(LunyxTraceEntry *out, size_t max)
{
    static char text[4097];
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
    text[size] = '\0';
    if (strstr(text, "mode=swap"))
        g_use_detour = 0;
    lunyx_trace_parse_switch(text, (size_t)size, "net", &g_net_on);
    lunyx_trace_parse_switch(text, (size_t)size, "deep", &g_deep_on);
    lunyx_trace_parse_switch(text, (size_t)size, "watch", &g_watch_on);
    return lunyx_trace_parse_text(text, (size_t)size, out, max);
}

/* Le delay=N do arquivo de configuracao (cria o modelo se nao existe). Chamado
 * pelo worker antes da espera inicial. */
uint32_t lunyx_trace_start_delay_seconds(uint32_t default_seconds)
{
    static char text[4097];
    int32_t fd = sceKernelOpen(TRACE_CONFIG_PATH, 0, 0);

    if (fd < 0) {
        LunyxFile file;
        if (lunyx_file_open(&file, TRACE_CONFIG_PATH, 0)) {
            lunyx_file_write(&file, g_template, sizeof(g_template) - 1);
            lunyx_file_close(&file);
        }
        return default_seconds;
    }

    int64_t size = (int64_t)sceKernelRead(fd, text, sizeof(text) - 1);
    sceKernelClose(fd);

    unsigned seconds = 0;
    if (size > 0 && lunyx_trace_parse_delay(text, (size_t)size, &seconds))
        return seconds;
    return default_seconds;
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

    if (LUNYX_TRACE_DEFAULT_COUNT == 0 && file_count == 0) {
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

    log_printf("SWITCHES net=%d deep=%d watch=%d mode=%s", g_net_on, g_deep_on,
               g_watch_on, g_use_detour ? "code" : "swap");

    lunyx_trace_stub_set_handlers(trace_enter, trace_leave);

    for (size_t i = 0; i < LUNYX_TRACE_UNSET_COUNT; i++)
        log_printf("UNSET %s: no matching method in the dump, not hooked",
                   g_trace_unset[i].method);
    for (size_t i = 0; i < LUNYX_TRACE_DEFAULT_COUNT; i++) {
        const LunyxTraceDefault *d = &g_trace_defaults[i];
        install_one(d->assembly, d->namespaze ? d->namespaze : "",
                    d->class_name, d->method, d->argc, d->sig);
    }
    for (size_t i = 0; i < file_count; i++)
        install_one(g_entries[i].assembly, g_entries[i].namespaze,
                    g_entries[i].class_name, g_entries[i].method,
                    g_entries[i].argc, g_entries[i].sig);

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

        if (slot->detoured) {
            /* Os bytes voltam; o stub do SDK fica, pois uma chamada em curso
             * pode estar nele. */
            Detour_RestoreFunction(&slot->det);
            continue;
        }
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

    lunyx_trace_flush();
    for (unsigned i = 0; i < g_slot_count; i++)
        log_printf("SUMMARY %s calls=%u", g_slots[i].label, g_slots[i].calls);

    int32_t fd = g_log_fd;
    g_log_fd = -1;
    if (fd >= 0)
        sceKernelClose(fd);
}
