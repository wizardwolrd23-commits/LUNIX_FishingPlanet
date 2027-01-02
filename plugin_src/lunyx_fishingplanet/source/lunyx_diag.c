#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "plugin_common.h"
#include "lunyx_diag.h"
#include "lunyx_file.h"
#include "lunyx_reflect.h"

#define DIAG_MAX_CLASSES 200000
#define DIAG_MAX_MEMBERS 4000
#define DIAG_MAX_PARAMS 24
#define DIAG_MAX_CANDIDATES 4000

typedef struct {
    const char *image;
    const char *path;
} DiagTarget;

static const DiagTarget g_targets[] = {
    { "Assembly-CSharp.dll", GOLDHEN_PATH "/lunyx_dump_Assembly-CSharp.txt" },
    { "FP.ObjectModel.dll", GOLDHEN_PATH "/lunyx_dump_FP.ObjectModel.txt" }
};
#define DIAG_TARGET_COUNT (sizeof(g_targets) / sizeof(g_targets[0]))

#define CANDIDATES_PATH GOLDHEN_PATH "/lunyx_candidates.txt"
#define CANDIDATES_PART CANDIDATES_PATH ".part"
#define BITE_PATH GOLDHEN_PATH "/lunyx_bite_names.txt"
#define BITE_PART BITE_PATH ".part"
#define PHOTON_PATH GOLDHEN_PATH "/lunyx_photon_names.txt"
#define PHOTON_PART PHOTON_PATH ".part"
#define PHOTON_MAX_LINES 6000

/* Nomes vistos nos strings do metadata do PS4 (informados pelo usuario). */
static const char *const g_seen_names[] = {
    "FishCaught", "FishCaughtInfo", "CatchedFishInfo", "KeepFish",
    "GetReward", "ConfirmFishBite"
};
/* Palavras a mais, escolha minha (nao vem de arquivo do usuario): servem so
 * para a lista de candidatos achar capturar, guardar, vender e recompensa. */
static const char *const g_extra_words[] = {
    "Catch", "Caught", "Keep", "Sell", "Sold", "Reward", "Release"
};
#define SEEN_COUNT (sizeof(g_seen_names) / sizeof(g_seen_names[0]))
#define EXTRA_COUNT (sizeof(g_extra_words) / sizeof(g_extra_words[0]))

static LunyxFile g_dump;
static LunyxFile g_candidates;
static unsigned g_candidate_lines;

/* Palavras do passo de mordida. "Bite" e o nome que o jogo ja usa no codigo
 * do plugin (estado FishBite); as outras duas vem do pedido do usuario. */
static const char *const g_bite_words[] = { "Bite", "PredatorSwim", "FishSwim" };
#define BITE_COUNT (sizeof(g_bite_words) / sizeof(g_bite_words[0]))

static int g_bite_pass;    /* 1 = so procura palavras de mordida */

static int is_candidate(const char *name)
{
    if (g_bite_pass)
        return lunyx_name_matches_any(name, g_bite_words, BITE_COUNT);
    return lunyx_name_matches_any(name, g_seen_names, SEEN_COUNT) ||
           lunyx_name_matches_any(name, g_extra_words, EXTRA_COUNT);
}

/* '*' marca nome que o usuario viu no metadata; o resto e palavra minha. */
static void candidate(const char *image, const char *klass, const char *kind,
                      const char *name, const char *detail)
{
    if (!g_candidates.open || g_candidate_lines >= DIAG_MAX_CANDIDATES)
        return;
    ++g_candidate_lines;
    lunyx_file_printf(&g_candidates, "%c %s | %s | %s %s%s\n",
                      !g_bite_pass &&
                      lunyx_name_matches_any(name, g_seen_names, SEEN_COUNT)
                          ? '*' : ' ',
                      image, klass, kind, name, detail ? detail : "");
}

static void dump_fields(const LunyxReflect *r, const DiagTarget *target,
                        const void *klass, const char *class_label)
{
    void *iter = NULL;

    for (int i = 0; i < DIAG_MAX_MEMBERS; i++) {
        const void *field = r->class_fields(klass, &iter);
        if (!field)
            break;

        const char *name = r->field_name(field);
        char type[200];
        lunyx_reflect_type_name(r, r->field_type(field), type, sizeof(type));
        int is_static = ((unsigned)r->field_flags(field) & LUNYX_FIELD_STATIC) != 0;

        lunyx_file_printf(&g_dump, "  F %s%s %s @0x%llx\n",
                          is_static ? "static " : "", type, name ? name : "?",
                          (unsigned long long)r->field_offset(field));

        if (name && is_candidate(name)) {
            char detail[240];
            snprintf(detail, sizeof(detail), " : %s", type);
            candidate(target->image, class_label, "F", name, detail);
        }
    }
}

static void dump_methods(const LunyxReflect *r, const DiagTarget *target,
                         const void *klass, const char *class_label)
{
    void *iter = NULL;

    for (int i = 0; i < DIAG_MAX_MEMBERS; i++) {
        const void *method = r->class_methods(klass, &iter);
        if (!method)
            break;

        const char *name = r->method_name(method);
        uint32_t iflags = 0;
        int is_static = (r->method_flags(method, &iflags) & LUNYX_METHOD_STATIC) != 0;

        char ret[160];
        lunyx_reflect_type_name(r, r->method_return_type(method), ret, sizeof(ret));

        char params[600];
        size_t used = 0;
        params[0] = '\0';
        uint32_t count = r->method_param_count(method);
        for (uint32_t p = 0; p < count && p < DIAG_MAX_PARAMS; p++) {
            char type[160];
            lunyx_reflect_type_name(r, r->method_param(method, p), type,
                                    sizeof(type));
            const char *pname = r->method_param_name
                                    ? r->method_param_name(method, p) : NULL;
            int n = snprintf(params + used, sizeof(params) - used, "%s%s %s",
                             p ? ", " : "", type, pname ? pname : "?");
            if (n < 0 || (size_t)n >= sizeof(params) - used) {
                snprintf(params + sizeof(params) - 5, 5, "...");
                break;
            }
            used += (size_t)n;
        }

        lunyx_file_printf(&g_dump, "  M %s%s %s(%s) argc=%u\n",
                          is_static ? "static " : "", ret, name ? name : "?",
                          params, (unsigned)count);

        if (name && is_candidate(name)) {
            char detail[800];
            snprintf(detail, sizeof(detail), "(%s) -> %s%s argc=%u", params, ret,
                     is_static ? " [static]" : "", (unsigned)count);
            candidate(target->image, class_label, "M", name, detail);
        }
    }
}

/* 1 = dump completo e renomeado; 0 = falhou ou foi interrompido. */
static int dump_image(const LunyxReflect *r, const DiagTarget *target,
                      volatile int *stop, size_t *class_total, int write_dump)
{
    char part[160];
    snprintf(part, sizeof(part), "%s.part", target->path);

    const void *image = lunyx_reflect_find_image(r, target->image);
    if (!image) {
        final_printf("[LUNYX][DUMP] Image not found: %s\n", target->image);
        NotifyStatic(TEX_ICON_SYSTEM, "DUMP: IMAGE NOT FOUND");
        return 0;
    }

    size_t count = r->image_class_count(image);
    if (count == 0 || count > DIAG_MAX_CLASSES) {
        final_printf("[LUNYX][DUMP] Implausible class count %u in %s\n",
                     (unsigned)count, target->image);
        return 0;
    }

    if (write_dump && !lunyx_file_open(&g_dump, part, 0))
        return 0;

    lunyx_file_printf(&g_dump,
        "# LUNYX il2cpp dump | image=%s | classes=%u\n"
        "# F = field (offset read from the runtime), M = method\n",
        target->image, (unsigned)count);

    size_t written = 0;
    for (size_t i = 0; i < count; i++) {
        if (*stop) {
            if (write_dump) {
                lunyx_file_close(&g_dump);
                sceKernelUnlink(part);
            }
            return 0;
        }

        const void *klass = r->image_class(image, i);
        const char *name = klass ? r->class_name(klass) : NULL;
        if (!name)
            continue;

        const char *ns = r->class_namespace(klass);
        const void *parent = r->class_parent(klass);
        const char *parent_name = parent ? r->class_name(parent) : NULL;

        char label[240];
        snprintf(label, sizeof(label), "%s%s%s", ns && ns[0] ? ns : "",
                 ns && ns[0] ? "." : "", name);

        lunyx_file_printf(&g_dump, "class %s%s%s\n", label,
                          parent_name ? " : " : "",
                          parent_name ? parent_name : "");
        if (is_candidate(name))
            candidate(target->image, label, "class", name,
                      parent_name ? " (has parent)" : "");

        dump_fields(r, target, klass, label);
        dump_methods(r, target, klass, label);
        ++written;
    }

    if (!write_dump) {
        *class_total += written;
        return 1;
    }

    int ok = lunyx_file_close(&g_dump);
    if (!ok) {
        final_printf("[LUNYX][DUMP] Write failed for %s\n", part);
        sceKernelUnlink(part);
        return 0;
    }
    if (sceKernelRename(part, target->path) != 0) {
        final_printf("[LUNYX][DUMP] Rename failed for %s\n", part);
        return 0;
    }

    *class_total += written;
    final_printf("[LUNYX][DUMP] %s: %u classes -> %s\n", target->image,
                 (unsigned)written, target->path);
    return 1;
}

static void run_dump(const LunyxReflect *rp, volatile int *stop)
{
    LunyxReflect r = *rp;

    int pending = 0;
    for (size_t t = 0; t < DIAG_TARGET_COUNT; t++)
        if (!lunyx_file_exists(g_targets[t].path))
            pending = 1;
    if (!pending) {
        final_printf("[LUNYX][DUMP] Dump files exist; delete them to redo.\n");
        return;
    }

    NotifyStatic(TEX_ICON_SYSTEM, "LUNYX DUMP STARTED");

    g_candidate_lines = 0;
    if (lunyx_file_open(&g_candidates, CANDIDATES_PART, 0))
        lunyx_file_printf(&g_candidates,
            "# LUNYX candidates. '*' = name you saw in the metadata strings.\n"
            "# Other matches use my extra words (Catch, Caught, Keep, Sell, Sold, Reward, Release).\n"
            "# Format: image | class | F(field) or M(method) name details\n");

    size_t classes = 0;
    unsigned done = 0;
    for (size_t t = 0; t < DIAG_TARGET_COUNT && !*stop; t++) {
        if (lunyx_file_exists(g_targets[t].path))
            continue;
        done += (unsigned)dump_image(&r, &g_targets[t], stop, &classes, 1);
    }

    if (g_candidate_lines >= DIAG_MAX_CANDIDATES)
        lunyx_file_printf(&g_candidates, "# STOPPED at %u lines; see the dump files.\n",
                          (unsigned)DIAG_MAX_CANDIDATES);
    int candidates_ok = lunyx_file_close(&g_candidates);
    /* So troca a lista antiga se esta rodada gerou dump novo. */
    if (candidates_ok && done > 0 && !*stop)
        candidates_ok = sceKernelRename(CANDIDATES_PART, CANDIDATES_PATH) == 0;
    else
        sceKernelUnlink(CANDIDATES_PART);

    if (!*stop) {
        char message[96];
        snprintf(message, sizeof(message), "DUMP DONE: %u FILES, %u CLASSES%s",
                 done, (unsigned)classes, candidates_ok ? "" : " (CAND ERR)");
        NotifyStatic(TEX_ICON_SYSTEM, message);
    }
}

/* Lista pequena so com nomes de mordida. Roda uma vez (apague o arquivo para
 * refazer) e nao depende de o dump grande ja existir. */
static void run_bite_names(const LunyxReflect *r, volatile int *stop)
{
    if (lunyx_file_exists(BITE_PATH))
        return;

    g_bite_pass = 1;
    g_candidate_lines = 0;
    if (lunyx_file_open(&g_candidates, BITE_PART, 0)) {
        lunyx_file_printf(&g_candidates,
            "# LUNYX bite names. Words: Bite, PredatorSwim, FishSwim.\n"
            "# Format: image | class | F(field) or M(method) name details\n");

        size_t classes = 0;
        unsigned done = 0;
        for (size_t t = 0; t < DIAG_TARGET_COUNT && !*stop; t++)
            done += (unsigned)dump_image(r, &g_targets[t], stop, &classes, 0);

        int ok = lunyx_file_close(&g_candidates);
        if (ok && done > 0 && !*stop && sceKernelRename(BITE_PART, BITE_PATH) == 0)
            NotifyStatic(TEX_ICON_SYSTEM, "BITE NAMES FILE DONE");
        else
            sceKernelUnlink(BITE_PART);
    }
    g_bite_pass = 0;
}

/* Classes do caminho de rede. Palavras escolhidas por mim a partir de nomes
 * que ja aparecem nos arquivos do usuario (PhotonServerConnection,
 * ParameterDictionary, OperationResponse); Peer, OperationRequest e EventData
 * sao palavras minhas, so para achar onde o jogo envia pedidos ao servidor. */
static const char *const g_photon_words[] = {
    "PhotonServerConnection", "ParameterDictionary", "OperationResponse",
    "OperationRequest", "EventData", "Peer"
};
#define PHOTON_WORD_COUNT (sizeof(g_photon_words) / sizeof(g_photon_words[0]))

static int plumbing_name(const char *name)
{
    return !name || !strncmp(name, "add_", 4) || !strncmp(name, "remove_", 7) ||
           !strncmp(name, "get_", 4) || !strncmp(name, "set_", 4);
}

static unsigned g_photon_lines;

static void photon_class(const LunyxReflect *r, const char *image_name,
                         const void *klass, const char *label, int with_fields)
{
    void *iter = NULL;

    lunyx_file_printf(&g_candidates, "%s | class %s\n", image_name, label);
    ++g_photon_lines;

    if (with_fields) {
        for (int i = 0; i < DIAG_MAX_MEMBERS && g_photon_lines < PHOTON_MAX_LINES; i++) {
            const void *field = r->class_fields(klass, &iter);
            if (!field)
                break;
            char type[200];
            lunyx_reflect_type_name(r, r->field_type(field), type, sizeof(type));
            const char *name = r->field_name(field);
            lunyx_file_printf(&g_candidates, "  F %s %s\n", type, name ? name : "?");
            ++g_photon_lines;
        }
    }

    iter = NULL;
    for (int i = 0; i < DIAG_MAX_MEMBERS && g_photon_lines < PHOTON_MAX_LINES; i++) {
        const void *method = r->class_methods(klass, &iter);
        if (!method)
            break;
        const char *name = r->method_name(method);
        if (plumbing_name(name))
            continue;

        char ret[160], params[500];
        size_t used = 0;
        lunyx_reflect_type_name(r, r->method_return_type(method), ret, sizeof(ret));
        params[0] = '\0';
        uint32_t count = r->method_param_count(method);
        for (uint32_t p = 0; p < count && p < DIAG_MAX_PARAMS; p++) {
            char type[160];
            lunyx_reflect_type_name(r, r->method_param(method, p), type, sizeof(type));
            int n = snprintf(params + used, sizeof(params) - used, "%s%s",
                             p ? ", " : "", type);
            if (n < 0 || (size_t)n >= sizeof(params) - used)
                break;
            used += (size_t)n;
        }
        lunyx_file_printf(&g_candidates, "  M %s %s(%s) argc=%u\n", ret, name,
                          params, (unsigned)count);
        ++g_photon_lines;
    }
}

/* Lista so o caminho de rede: todas as imagens do jogo, so as classes cujo
 * nome tem uma das palavras acima. Roda uma vez. */
static void run_photon_names(const LunyxReflect *r, volatile int *stop)
{
    if (lunyx_file_exists(PHOTON_PATH) || !r->domain_get ||
        !r->domain_get_assemblies)
        return;

    void *domain = r->domain_get();
    size_t count = 0;
    const void **assemblies = domain ? r->domain_get_assemblies(domain, &count) : NULL;
    if (!assemblies || !lunyx_file_open(&g_candidates, PHOTON_PART, 0))
        return;

    g_photon_lines = 0;
    lunyx_file_printf(&g_candidates,
        "# LUNYX network names. Classes with: PhotonServerConnection, ParameterDictionary,\n"
        "# OperationResponse, OperationRequest, EventData, Peer. Getters, setters and\n"
        "# event add/remove are left out.\n");

    for (size_t a = 0; a < count && a < 512 && !*stop; a++) {
        const void *image = assemblies[a] ? r->assembly_get_image(assemblies[a]) : NULL;
        const char *image_name = image ? r->image_get_name(image) : NULL;
        if (!image_name)
            continue;

        size_t classes = r->image_class_count(image);
        lunyx_file_printf(&g_candidates, "# IMAGE %s classes=%u\n", image_name,
                          (unsigned)classes);
        if (classes == 0 || classes > DIAG_MAX_CLASSES)
            continue;

        for (size_t i = 0; i < classes && !*stop &&
                           g_photon_lines < PHOTON_MAX_LINES; i++) {
            const void *klass = r->image_class(image, i);
            const char *name = klass ? r->class_name(klass) : NULL;
            if (!name || !lunyx_name_matches_any(name, g_photon_words,
                                                 PHOTON_WORD_COUNT))
                continue;

            const char *ns = r->class_namespace(klass);
            char label[240];
            snprintf(label, sizeof(label), "%s%s%s", ns && ns[0] ? ns : "",
                     ns && ns[0] ? "." : "", name);
            photon_class(r, image_name, klass, label,
                         strcmp(name, "PhotonServerConnection") != 0);
        }
    }

    int ok = lunyx_file_close(&g_candidates);
    if (ok && !*stop && sceKernelRename(PHOTON_PART, PHOTON_PATH) == 0)
        NotifyStatic(TEX_ICON_SYSTEM, "NETWORK NAMES FILE DONE");
    else
        sceKernelUnlink(PHOTON_PART);
}

void lunyx_diag_run(volatile int *stop)
{
    LunyxReflect r;
    const char *missing = NULL;

    if (!lunyx_reflect_load(&r, LUNYX_GROUP_DUMP, &missing)) {
        char message[96];
        snprintf(message, sizeof(message), "DUMP OFF, MISSING: %s", missing);
        NotifyStatic(TEX_ICON_SYSTEM, message);
        final_printf("[LUNYX][DUMP] Disabled, symbol missing: %s\n", missing);
        return;
    }

    run_dump(&r, stop);
    if (!*stop)
        run_bite_names(&r, stop);
    if (!*stop)
        run_photon_names(&r, stop);
}
