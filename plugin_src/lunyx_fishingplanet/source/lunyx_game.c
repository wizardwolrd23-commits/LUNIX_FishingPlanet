#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "plugin_common.h"
#include "lunyx_config.h"
#include "lunyx_game.h"
#include "lunyx_trace.h"
#include "lunyx_il2cpp.h"
#include "lunyx_menu.h"
#include "lunyx_overlay.h"

#define ASM_GAME  "Assembly-CSharp.dll"
#define ASM_MODEL "FP.ObjectModel.dll"

#define GAME_REFRESH_FRAMES 60
#define GAME_FISHING_FRAMES 6
#define GAME_WATCH_PROFILE_FRAMES 15
#define GAME_MAX_REPORTS 10
#define GAME_MAX_FAILURES 10

/* Il2CppObject: cabecalho de 0x10 bytes; valor "boxed" vem logo depois.
 * Il2CppString: int32 com o tamanho e, em seguida, UTF-16. */
#define BOXED_VALUE_OFFSET 0x10
#define STRING_LENGTH_OFFSET 0x10
#define STRING_CHARS_OFFSET 0x14

#define TICKS_PER_MINUTE 600000000LL
#define MINUTES_PER_DAY  1440LL

enum {
    CLS_CONNECTION, CLS_PROFILE, CLS_PONDS, CLS_TIME, CLS_WEATHER, CLS_FACTORY,
    CLS_COUNT
};

static const struct {
    const char *assembly, *namespaze, *name;
} g_class_names[CLS_COUNT] = {
    [CLS_CONNECTION] = { ASM_GAME, "", "PhotonConnectionFactory" },
    [CLS_PROFILE] = { ASM_MODEL, "ObjectModel", "Profile" },
    [CLS_PONDS] = { ASM_GAME, "", "PondHelper" },
    [CLS_TIME] = { ASM_GAME, "", "TimeAndWeatherManager" },
    [CLS_WEATHER] = { ASM_MODEL, "ObjectModel", "WeatherDesc" },
    [CLS_FACTORY] = { ASM_GAME, "", "GameFactory" }
};

/* Getters e consultas, mais os dois setters do perfil usados pelas edicoes. */
enum {
    M_HAS_CONNECTION, M_CONNECTION,
    M_NAME, M_LEVEL, M_RANK, M_PREMIUM, M_POND_ID,
    M_CASH, M_CREDITS, M_EXP, M_EXP_NEXT, M_RANK_EXP, M_RANK_EXP_NEXT,
    M_POND_NAME,
    M_TIME, M_WEATHER,
    M_WATER_TEMP, M_WEATHER_NAME, M_WIND_SPEED, M_WIND_DIRECTION,
    M_PLAYER,
    M_SET_CASH, M_SET_EXP,
    M_COUNT
};

static const struct {
    int klass;
    const char *name;
    int argc;
} g_method_names[M_COUNT] = {
    [M_HAS_CONNECTION] = { CLS_CONNECTION, "get_HasPhotonServerConnection", 0 },
    [M_CONNECTION] = { CLS_CONNECTION, "get_Instance", 0 },
    [M_NAME] = { CLS_PROFILE, "get_Name", 0 },
    [M_LEVEL] = { CLS_PROFILE, "get_Level", 0 },
    [M_RANK] = { CLS_PROFILE, "get_Rank", 0 },
    [M_PREMIUM] = { CLS_PROFILE, "get_HasPremium", 0 },
    [M_POND_ID] = { CLS_PROFILE, "get_PondId", 0 },
    [M_CASH] = { CLS_PROFILE, "get_SilverCoins", 0 },
    [M_CREDITS] = { CLS_PROFILE, "get_GoldCoins", 0 },
    [M_EXP] = { CLS_PROFILE, "get_Experience", 0 },
    [M_EXP_NEXT] = { CLS_PROFILE, "get_ExpToNextLevel", 0 },
    [M_RANK_EXP] = { CLS_PROFILE, "get_RankExperience", 0 },
    [M_RANK_EXP_NEXT] = { CLS_PROFILE, "get_ExpToNextRank", 0 },
    [M_POND_NAME] = { CLS_PONDS, "GetPondName", 1 },
    [M_TIME] = { CLS_TIME, "get_CurrentTime", 0 },
    [M_WEATHER] = { CLS_TIME, "get_CurrentWeather", 0 },
    [M_WATER_TEMP] = { CLS_WEATHER, "get_WaterTemperature", 0 },
    [M_WEATHER_NAME] = { CLS_WEATHER, "get_Name", 0 },
    [M_WIND_SPEED] = { CLS_WEATHER, "get_WindSpeed", 0 },
    [M_WIND_DIRECTION] = { CLS_WEATHER, "get_WindDirection", 0 },
    [M_PLAYER] = { CLS_FACTORY, "get_Player", 0 },
    [M_SET_CASH] = { CLS_PROFILE, "set_SilverCoins", 1 },
    [M_SET_EXP] = { CLS_PROFILE, "set_Experience", 1 }
};

static void *g_classes[CLS_COUNT];
static const void *g_methods[M_COUNT];
static const void *g_get_profile;
static void *g_connection_class;
static int g_resolved;

/* ------------------------------------------------------------------ */

/* Cada falha avisa uma vez, para o teste mostrar o que nao foi achado. */
static void game_report(const char *step, const char *name)
{
    static const char *reported[GAME_MAX_REPORTS];
    static size_t count;

    for (size_t i = 0; i < count; i++)
        if (strcmp(reported[i], name) == 0)
            return;
    if (count >= GAME_MAX_REPORTS)
        return;
    reported[count++] = name;

    final_printf("[LUNYX][GAME] %s: %s (%s)\n", step, name,
                 lunyx_il2cpp_last_exception());
    Notify(TEX_ICON_SYSTEM, "LUNYX DATA %s: %s", step, name);
}

static void game_resolve(void)
{
    for (int i = 0; i < CLS_COUNT; i++) {
        g_classes[i] = lunyx_il2cpp_find_class(g_class_names[i].assembly,
                                               g_class_names[i].namespaze,
                                               g_class_names[i].name);
        if (!g_classes[i])
            game_report("CLASS NOT FOUND", g_class_names[i].name);
    }

    for (int i = 0; i < M_COUNT; i++) {
        void *klass = g_classes[g_method_names[i].klass];
        if (!klass)
            continue;
        g_methods[i] = lunyx_il2cpp_find_method(
            klass, g_method_names[i].name, g_method_names[i].argc);
        if (!g_methods[i])
            game_report("METHOD NOT FOUND", g_method_names[i].name);
    }

    g_resolved = 1;
}

static void *game_call(int method, void *instance, void **args)
{
    void *result = NULL;

    if (!g_methods[method])
        return NULL;
    if (!lunyx_il2cpp_invoke_ex(g_methods[method], instance, args, &result)) {
        game_report("CALL FAILED", g_method_names[method].name);
        return NULL;
    }
    return result;
}

/* Le um valor "boxed" somente se o tipo for o esperado. Um Nullable vazio
 * chega como NULL; um preenchido chega como o tipo interno. */
static int game_value(void *boxed, const char *type, void *out, size_t size)
{
    if (!boxed)
        return 0;

    const char *name = lunyx_il2cpp_object_class_name(boxed);
    if (!name || strcmp(name, type) != 0) {
        game_report("UNEXPECTED TYPE", type);
        return 0;
    }

    memcpy(out, (const char *)boxed + BOXED_VALUE_OFFSET, size);
    return 1;
}

static int game_int(int method, void *instance, int64_t *out)
{
    int32_t value;
    if (!game_value(game_call(method, instance, NULL), "Int32",
                    &value, sizeof(value)))
        return 0;
    *out = value;
    return 1;
}

static int game_long(int method, void *instance, int64_t *out)
{
    return game_value(game_call(method, instance, NULL), "Int64",
                      out, sizeof(*out));
}

/* Copia uma string do C# como UTF-8, sem cortar um caractere ao meio. */
static int game_string(void *object, char *out, size_t size)
{
    if (!object)
        return 0;

    const char *name = lunyx_il2cpp_object_class_name(object);
    if (!name || strcmp(name, "String") != 0) {
        game_report("UNEXPECTED TYPE", "String");
        return 0;
    }

    int32_t length;
    memcpy(&length, (const char *)object + STRING_LENGTH_OFFSET, sizeof(length));
    const uint16_t *chars =
        (const uint16_t *)((const char *)object + STRING_CHARS_OFFSET);
    size_t used = 0;

    for (int32_t i = 0; i < length; i++) {
        uint32_t c = chars[i];
        char bytes[4];
        size_t n;

        if (c >= 0xD800 && c < 0xDC00 && i + 1 < length &&
            chars[i + 1] >= 0xDC00 && chars[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (chars[++i] - 0xDC00);
        else if (c >= 0xD800 && c < 0xE000)
            c = '?';
        if (c < 0x20)
            c = ' ';

        if (c < 0x80) {
            bytes[0] = (char)c;
            n = 1;
        } else if (c < 0x800) {
            bytes[0] = (char)(0xC0 | (c >> 6));
            bytes[1] = (char)(0x80 | (c & 0x3F));
            n = 2;
        } else if (c < 0x10000) {
            bytes[0] = (char)(0xE0 | (c >> 12));
            bytes[1] = (char)(0x80 | ((c >> 6) & 0x3F));
            bytes[2] = (char)(0x80 | (c & 0x3F));
            n = 3;
        } else {
            bytes[0] = (char)(0xF0 | (c >> 18));
            bytes[1] = (char)(0x80 | ((c >> 12) & 0x3F));
            bytes[2] = (char)(0x80 | ((c >> 6) & 0x3F));
            bytes[3] = (char)(0x80 | (c & 0x3F));
            n = 4;
        }

        if (used + n >= size)
            break;
        memcpy(out + used, bytes, n);
        used += n;
    }

    out[used] = '\0';
    return used > 0;
}

/* 1234567 -> "1,234,567" */
static const char *group_digits(int64_t value, char *out, size_t size)
{
    char digits[24];
    int length = snprintf(digits, sizeof(digits), "%lld", (long long)value);
    int start = digits[0] == '-';
    size_t used = 0;

    for (int i = 0; i < length && used + 2 < size; i++) {
        if (i > start && (length - i) % 3 == 0)
            out[used++] = ',';
        out[used++] = digits[i];
    }
    out[used] = '\0';
    return out;
}

/* ------------------------------------------------------------------ */

static void show_text(LunyxOptionId id, void *string)
{
    char text[LUNYX_MENU_VALUE_SIZE];
    lunyx_menu_set_value(id, game_string(string, text, sizeof(text))
                                 ? text : NULL);
}

static void show_money(LunyxOptionId id, int method, void *profile)
{
    double amount;
    char text[32];

    if (game_value(game_call(method, profile, NULL), "Double",
                   &amount, sizeof(amount)) &&
        amount > -1e15 && amount < 1e15)
        lunyx_menu_set_value(id, group_digits((int64_t)amount, text,
                                              sizeof(text)));
    else
        lunyx_menu_set_value(id, NULL);
}

static void show_experience(void *profile)
{
    int64_t now, next;
    int ok = game_long(M_EXP, profile, &now) &&
             game_long(M_EXP_NEXT, profile, &next) && next > now;

    /* No nivel maximo, o jogo passa a contar a experiencia de rank. */
    if (!ok)
        ok = game_int(M_RANK, profile, &now) && now > 0 &&
             game_long(M_RANK_EXP, profile, &now) &&
             game_long(M_RANK_EXP_NEXT, profile, &next) && next > now;

    if (!ok) {
        lunyx_menu_set_value(LUNYX_OPT_XP_PROGRESS, NULL);
        lunyx_menu_set_value(LUNYX_OPT_XP_NEXT, NULL);
        return;
    }

    char a[32], b[32], text[LUNYX_MENU_VALUE_SIZE];
    snprintf(text, sizeof(text), "%s / %s",
             group_digits(now, a, sizeof(a)),
             group_digits(next, b, sizeof(b)));
    lunyx_menu_set_value(LUNYX_OPT_XP_PROGRESS, text);
    lunyx_menu_set_value(LUNYX_OPT_XP_NEXT,
                         group_digits(next - now, a, sizeof(a)));
}

static void *game_profile(void)
{
    uint8_t connected = 0;

    /* get_Instance pode criar a conexao; so chama se ela ja existir. */
    if (!game_value(game_call(M_HAS_CONNECTION, NULL, NULL), "Boolean",
                    &connected, sizeof(connected)) || !connected)
        return NULL;

    void *connection = game_call(M_CONNECTION, NULL, NULL);
    void *klass = lunyx_il2cpp_object_class(connection);
    if (!klass)
        return NULL;

    if (klass != g_connection_class) {
        g_connection_class = klass;
        g_get_profile = lunyx_il2cpp_find_method(klass, "get_Profile", 0);
        if (!g_get_profile)
            game_report("METHOD NOT FOUND", "get_Profile");
    }

    void *profile = NULL;
    if (g_get_profile &&
        !lunyx_il2cpp_invoke_ex(g_get_profile, connection, NULL, &profile))
        game_report("CALL FAILED", "get_Profile");

    /* Os getters abaixo so valem para este tipo exato. */
    if (profile && lunyx_il2cpp_object_class(profile) != g_classes[CLS_PROFILE]) {
        game_report("UNEXPECTED TYPE", "Profile");
        return NULL;
    }
    return profile;
}

static void update_profile(void)
{
    void *profile = game_profile();
    char text[LUNYX_MENU_VALUE_SIZE];
    int64_t level, rank, pond;
    uint8_t premium;

    if (!profile) {
        for (int id = LUNYX_OPT_PLAYER_NAME; id <= LUNYX_OPT_XP_NEXT; id++)
            lunyx_menu_set_value((LunyxOptionId)id, NULL);
        return;
    }

    show_text(LUNYX_OPT_PLAYER_NAME, game_call(M_NAME, profile, NULL));

    if (game_int(M_LEVEL, profile, &level)) {
        if (game_int(M_RANK, profile, &rank) && rank > 0)
            snprintf(text, sizeof(text), "%d (rank %d)", (int)level, (int)rank);
        else
            snprintf(text, sizeof(text), "%d", (int)level);
        lunyx_menu_set_value(LUNYX_OPT_PLAYER_LEVEL, text);
    } else {
        lunyx_menu_set_value(LUNYX_OPT_PLAYER_LEVEL, NULL);
    }

    lunyx_menu_set_value(
        LUNYX_OPT_PLAYER_STATUS,
        game_value(game_call(M_PREMIUM, profile, NULL), "Boolean",
                   &premium, sizeof(premium))
            ? (premium ? "Premium" : "Standard") : NULL);

    if (game_int(M_POND_ID, profile, &pond)) {
        int32_t pond_id = (int32_t)pond;
        void *args[] = { &pond_id };
        show_text(LUNYX_OPT_LOCATION, game_call(M_POND_NAME, NULL, args));
    } else {
        lunyx_menu_set_value(LUNYX_OPT_LOCATION, NULL);
    }

    show_money(LUNYX_OPT_CASH, M_CASH, profile);
    show_money(LUNYX_OPT_CREDITS, M_CREDITS, profile);
    show_experience(profile);
}

static void update_environment(void)
{
    char text[LUNYX_MENU_VALUE_SIZE];
    int64_t ticks, degrees;
    float wind;

    if (game_value(game_call(M_TIME, NULL, NULL), "TimeSpan",
                   &ticks, sizeof(ticks)) && ticks >= 0) {
        int minutes = (int)(ticks / TICKS_PER_MINUTE % MINUTES_PER_DAY);
        snprintf(text, sizeof(text), "%02d:%02d", minutes / 60, minutes % 60);
        lunyx_menu_set_value(LUNYX_OPT_TIME_OF_DAY, text);
    } else {
        lunyx_menu_set_value(LUNYX_OPT_TIME_OF_DAY, NULL);
    }

    void *weather = game_call(M_WEATHER, NULL, NULL);
    if (!weather ||
        lunyx_il2cpp_object_class(weather) != g_classes[CLS_WEATHER]) {
        for (int id = LUNYX_OPT_WATER_TEMP; id <= LUNYX_OPT_WIND_DIRECTION; id++)
            lunyx_menu_set_value((LunyxOptionId)id, NULL);
        return;
    }

    if (game_int(M_WATER_TEMP, weather, &degrees)) {
        snprintf(text, sizeof(text), "%d", (int)degrees);
        lunyx_menu_set_value(LUNYX_OPT_WATER_TEMP, text);
    } else {
        lunyx_menu_set_value(LUNYX_OPT_WATER_TEMP, NULL);
    }

    if (game_value(game_call(M_WIND_SPEED, weather, NULL), "Single",
                   &wind, sizeof(wind))) {
        snprintf(text, sizeof(text), "%.1f", (double)wind);
        lunyx_menu_set_value(LUNYX_OPT_WIND_SPEED, text);
    } else {
        lunyx_menu_set_value(LUNYX_OPT_WIND_SPEED, NULL);
    }

    show_text(LUNYX_OPT_WEATHER, game_call(M_WEATHER_NAME, weather, NULL));
    show_text(LUNYX_OPT_WIND_DIRECTION,
              game_call(M_WIND_DIRECTION, weather, NULL));
}

/* ------------------------------------------------------------------ */
/* Pescaria: vara, linha, carretilha e peixe. Tambem so getters.       */

/* Os objetos sao de classes derivadas, entao o metodo e procurado na classe
 * real do objeto (a busca inclui as classes base). */
enum {
    F_ROD_SLOT, F_ROD, F_REEL, F_LINE, F_TACKLE, F_FISH,
    F_LINE_FORCE, F_LINE_MAX, F_ROD_FORCE, F_ROD_MAX,
    F_DRAG, F_DRAG_COUNT, F_REEL_SPEED,
    F_HOOKED, F_STATE, F_FISH_FORCE, F_FISH_VELOCITY, F_FISH_MASS,
    F_FISH_LENGTH, F_FISH_MOUTH, F_ROD_TIP,
    F_ASSEMBLY, F_ITEM_ROD, F_ITEM_REEL, F_ITEM_LINE, F_ITEM_HOOK,
    F_ITEM_BAIT, F_ITEM_NAME, F_ITEM_COUNT, F_DURABILITY, F_DURABILITY_MAX,
    F_ITEM_LOAD,
    F_BITE_TIME, F_BITE_MAX,
    F_CAGE, F_CAGE_COUNT, F_CAGE_INFO, F_CAGE_WEIGHT, F_CAGE_MAX,
    F_COUNT
};

static struct {
    const char *name;
    void *klass;
    const void *method;
    unsigned failures;
} g_getters[F_COUNT] = {
    [F_ROD_SLOT] = { .name = "get_RodSlot" },
    [F_ROD] = { .name = "get_Rod" },
    [F_REEL] = { .name = "get_Reel" },
    [F_LINE] = { .name = "get_Line" },
    [F_TACKLE] = { .name = "get_Tackle" },
    [F_FISH] = { .name = "get_Fish" },
    [F_LINE_FORCE] = { .name = "get_AppliedForce" },
    [F_LINE_MAX] = { .name = "get_MaxLoad" },
    [F_ROD_FORCE] = { .name = "get_AdjustedAppliedForce" },
    [F_ROD_MAX] = { .name = "get_MaxLoad" },
    [F_DRAG] = { .name = "get_CurrentFrictionSection" },
    [F_DRAG_COUNT] = { .name = "get_FrictionSectionsCount" },
    [F_REEL_SPEED] = { .name = "get_CurrentReelSpeedSection" },
    [F_HOOKED] = { .name = "get_isHooked" },
    [F_STATE] = { .name = "get_StateInstance" },
    [F_FISH_FORCE] = { .name = "get_CurrentForce" },
    [F_FISH_VELOCITY] = { .name = "get_CurrentVelocity" },
    [F_FISH_MASS] = { .name = "get_Mass" },
    [F_FISH_LENGTH] = { .name = "get_Length" },
    [F_FISH_MOUTH] = { .name = "get_MouthPosition" },
    [F_ROD_TIP] = { .name = "get_CurrentTipPosition" },
    [F_ASSEMBLY] = { .name = "get_RodAssembly" },
    [F_ITEM_ROD] = { .name = "get_Rod" },
    [F_ITEM_REEL] = { .name = "get_Reel" },
    [F_ITEM_LINE] = { .name = "get_Line" },
    [F_ITEM_HOOK] = { .name = "get_Hook" },
    [F_ITEM_BAIT] = { .name = "get_Bait" },
    [F_ITEM_NAME] = { .name = "get_Name" },
    [F_ITEM_COUNT] = { .name = "get_Count" },
    [F_DURABILITY] = { .name = "get_Durability" },
    [F_DURABILITY_MAX] = { .name = "get_MaxDurability" },
    [F_ITEM_LOAD] = { .name = "get_MaxLoad" },
    [F_BITE_TIME] = { .name = "get_BiteTime" },
    [F_BITE_MAX] = { .name = "get_FishAiMaxBiteTime" },
    [F_CAGE] = { .name = "get_FishCage" },
    [F_CAGE_COUNT] = { .name = "get_Count" },
    [F_CAGE_INFO] = { .name = "get_Cage" },
    [F_CAGE_WEIGHT] = { .name = "get_TotalWeight" },
    [F_CAGE_MAX] = { .name = "get_MaxFishWeight" }
};

static void *get(int getter, void *object)
{
    void *klass = object ? lunyx_il2cpp_object_class(object) : NULL;
    void *result = NULL;

    if (!klass)
        return NULL;

    if (g_getters[getter].klass != klass) {
        g_getters[getter].klass = klass;
        g_getters[getter].method =
            lunyx_il2cpp_find_method(klass, g_getters[getter].name, 0);
        if (!g_getters[getter].method)
            game_report("METHOD NOT FOUND", g_getters[getter].name);
    }
    if (!g_getters[getter].method)
        return NULL;

    /* Vara e peixe podem sumir no meio de uma leitura: so avisa se a falha
     * se repetir. */
    if (!lunyx_il2cpp_invoke_ex(g_getters[getter].method, object, NULL,
                                &result)) {
        if (++g_getters[getter].failures == GAME_MAX_FAILURES)
            game_report("CALL FAILED", g_getters[getter].name);
        return NULL;
    }
    g_getters[getter].failures = 0;
    return result;
}

static int get_float(int getter, void *object, float *out)
{
    return game_value(get(getter, object), "Single", out, sizeof(*out)) &&
           *out > -1e6f && *out < 1e6f;
}

static int get_int(int getter, void *object, int32_t *out)
{
    return game_value(get(getter, object), "Int32", out, sizeof(*out));
}

static int get_vector(int getter, void *object, float out[3])
{
    return game_value(get(getter, object), "Vector3", out, 3 * sizeof(float));
}

static float vector_length(float x, float y, float z)
{
    float value = x * x + y * y + z * z;
    __asm__("sqrtss %1, %0" : "=x"(value) : "x"(value));
    return value;
}

static void show_float(LunyxOptionId id, int ok, const char *format, float value)
{
    char text[LUNYX_MENU_VALUE_SIZE];

    if (ok)
        snprintf(text, sizeof(text), format, (double)value);
    lunyx_menu_set_value(id, ok ? text : NULL);
}

static void clear_values(int first, int last)
{
    for (int id = first; id <= last; id++)
        lunyx_menu_set_value((LunyxOptionId)id, NULL);
}

static void show_load(LunyxOptionId id, int force, int max, void *object)
{
    float now, limit;
    int ok = get_float(force, object, &now) && get_float(max, object, &limit) &&
             limit > 0.0f;

    show_float(id, ok, "%.0f%%", ok ? now / limit * 100.0f : 0.0f);
}

static void show_tackle(void *rod, void *reel, void *line)
{
    char text[LUNYX_MENU_VALUE_SIZE];
    int32_t now, count;

    show_load(LUNYX_OPT_LINE_TENSION, F_LINE_FORCE, F_LINE_MAX, line);
    show_load(LUNYX_OPT_ROD_LOAD, F_ROD_FORCE, F_ROD_MAX, rod);

    int ok = get_int(F_DRAG, reel, &now) && get_int(F_DRAG_COUNT, reel, &count);
    if (ok)
        snprintf(text, sizeof(text), "%d / %d", (int)now, (int)count);
    lunyx_menu_set_value(LUNYX_OPT_DRAG, ok ? text : NULL);

    ok = get_int(F_REEL_SPEED, reel, &now);
    if (ok)
        snprintf(text, sizeof(text), "%d", (int)now);
    lunyx_menu_set_value(LUNYX_OPT_REEL_SPEED, ok ? text : NULL);
}

static void show_bite(int biting)
{
    static uint64_t started;
    char text[LUNYX_MENU_VALUE_SIZE];

    if (!biting) {
        started = 0;
        lunyx_menu_set_value(LUNYX_OPT_BITE_INDICATOR, NULL);
        lunyx_menu_set_value(LUNYX_OPT_BITE_TIMER, NULL);
        return;
    }

    uint64_t now = sceKernelGetProcessTime();   /* microssegundos */
    if (!started)
        started = now;
    snprintf(text, sizeof(text), "%.1f s", (double)(now - started) / 1e6);
    lunyx_menu_set_value(LUNYX_OPT_BITE_INDICATOR, "Biting");
    lunyx_menu_set_value(LUNYX_OPT_BITE_TIMER, text);
}

static void show_fish(void *fish, void *rod, int details)
{
    uint8_t hooked = 0;
    float value, mouth[3], tip[3], v[3];

    int known = game_value(get(F_HOOKED, fish), "Boolean", &hooked,
                           sizeof(hooked));

    /* So a mordida em si; a aproximacao do peixe nao e mostrada. */
    const char *state = known && !hooked
        ? lunyx_il2cpp_object_class_name(get(F_STATE, fish)) : NULL;
    int biting = state && strcmp(state, "FishBite") == 0;

    show_bite(biting);
    lunyx_menu_set_value(LUNYX_OPT_FISH_HOOK,
                         hooked ? "Hooked" : biting ? "Biting" : NULL);

    if (!hooked) {
        lunyx_menu_set_value(LUNYX_OPT_FISH_DISTANCE, NULL);
        clear_values(LUNYX_OPT_FISH_FORCE, LUNYX_OPT_FISH_LENGTH);
        return;
    }

    int ok = get_vector(F_FISH_MOUTH, fish, mouth) &&
             get_vector(F_ROD_TIP, rod, tip);
    show_float(LUNYX_OPT_FISH_DISTANCE, ok, "%.1f m",
               ok ? vector_length(mouth[0] - tip[0], mouth[1] - tip[1],
                                  mouth[2] - tip[2]) : 0.0f);

    if (!details)
        return;

    ok = get_float(F_FISH_FORCE, fish, &value);
    show_float(LUNYX_OPT_FISH_FORCE, ok, "%.1f", ok ? value : 0.0f);
    ok = get_vector(F_FISH_VELOCITY, fish, v);
    show_float(LUNYX_OPT_FISH_SPEED, ok, "%.1f m/s",
               ok ? vector_length(v[0], v[1], v[2]) : 0.0f);
    ok = get_float(F_FISH_MASS, fish, &value);
    show_float(LUNYX_OPT_FISH_MASS, ok, "%.2f", ok ? value : 0.0f);
    ok = get_float(F_FISH_LENGTH, fish, &value);
    show_float(LUNYX_OPT_FISH_LENGTH, ok, "%.2f", ok ? value : 0.0f);
}

/* Porcentagem que resta de um item, ou -1. */
static int item_durability(void *item)
{
    int32_t now, max;

    if (!get_int(F_DURABILITY_MAX, item, &max) || max <= 0 ||
        !get_int(F_DURABILITY, item, &now))
        return -1;
    return (int)((int64_t)now * 100 / max);
}

static void show_equipment(void *rod)
{
    char text[LUNYX_MENU_VALUE_SIZE];
    void *assembly = get(F_ASSEMBLY, rod);
    float value;
    int32_t count;

    if (!assembly) {
        clear_values(LUNYX_OPT_LINE_STRENGTH, LUNYX_OPT_REEL_NAME);
        return;
    }

    void *item = get(F_ITEM_LINE, assembly);
    int ok = get_float(F_ITEM_LOAD, item, &value);
    show_float(LUNYX_OPT_LINE_STRENGTH, ok, "%.1f", ok ? value : 0.0f);

    item = get(F_ITEM_BAIT, assembly);
    show_text(LUNYX_OPT_BAIT, get(F_ITEM_NAME, item));
    ok = get_int(F_ITEM_COUNT, item, &count);
    if (ok)
        snprintf(text, sizeof(text), "%d", (int)count);
    lunyx_menu_set_value(LUNYX_OPT_BAIT_COUNT, ok ? text : NULL);

    show_text(LUNYX_OPT_HOOK, get(F_ITEM_NAME, get(F_ITEM_HOOK, assembly)));

    item = get(F_ITEM_ROD, assembly);
    show_text(LUNYX_OPT_ROD_NAME, get(F_ITEM_NAME, item));
    int rod_left = item_durability(item);

    item = get(F_ITEM_REEL, assembly);
    show_text(LUNYX_OPT_REEL_NAME, get(F_ITEM_NAME, item));
    int reel_left = item_durability(item);

    ok = rod_left >= 0 && reel_left >= 0;
    if (ok)
        snprintf(text, sizeof(text), "Rod %d%%, reel %d%%", rod_left, reel_left);
    lunyx_menu_set_value(LUNYX_OPT_DURABILITY, ok ? text : NULL);
}

static void show_keepnet(void)
{
    char text[LUNYX_MENU_VALUE_SIZE];
    void *cage = get(F_CAGE, game_profile());
    void *info = get(F_CAGE_INFO, cage);
    int32_t count;
    float weight, max;
    int ok = get_int(F_CAGE_COUNT, cage, &count) &&
             get_float(F_CAGE_WEIGHT, info, &weight) &&
             get_float(F_CAGE_MAX, info, &max);

    if (ok)
        snprintf(text, sizeof(text), "%d fish, %.1f / %.1f", (int)count,
                 (double)weight, (double)max);
    lunyx_menu_set_value(LUNYX_OPT_KEEPNET, ok ? text : NULL);
}

/* A vara que esta nas maos do jogador; NULL sem vara montada. */
static void *game_rod(void **slot)
{
    void *player = game_call(M_PLAYER, NULL, NULL);

    *slot = get(F_ROD_SLOT, player);
    return get(F_ROD, *slot);
}

static void update_fishing(const LunyxMenu *menu)
{
    void *slot;
    void *rod = game_rod(&slot);

    if (!rod) {
        show_bite(0);
        lunyx_menu_set_value(LUNYX_OPT_FISH_DISTANCE, NULL);
        clear_values(LUNYX_OPT_LINE_TENSION, LUNYX_OPT_FISH_HOOK);
        return;
    }

    if (menu->visible || lunyx_menu_is_enabled(menu, LUNYX_OPT_SHOW_HUD))
        show_tackle(rod, get(F_REEL, slot), get(F_LINE, slot));
    show_fish(get(F_FISH, get(F_TACKLE, slot)), rod, menu->visible);
}

/* ------------------------------------------------------------------ */
/* Edicao de perfil. Roda so na thread do HUD, nunca direto do controle. */

enum { EDIT_CASH = 1u << 0, EDIT_XP = 1u << 1 };
static volatile unsigned g_pending_edits;

int lunyx_game_request_edit(LunyxOptionId id)
{
    unsigned bit = id == LUNYX_OPT_ADD_CASH ? EDIT_CASH :
                   id == LUNYX_OPT_ADD_XP ? EDIT_XP : 0;

    if (!bit)
        return 0;
    __atomic_fetch_or(&g_pending_edits, bit, __ATOMIC_SEQ_CST);
    return 1;
}

static void edit_result(const char *text)
{
    lunyx_menu_set_value(LUNYX_OPT_EDIT_RESULT, text);
}

/* Le de volta depois de gravar. Mostra so o valor que o cliente tem: o
 * servidor pode desfazer a alteracao, e isso nao da para saber daqui. */
static void edit_cash(void)
{
    void *profile = game_profile();
    double now, target, after;
    char a[32], b[32], text[LUNYX_MENU_VALUE_SIZE];

    if (!profile) {
        edit_result("NO PROFILE");
        return;
    }
    if (!g_methods[M_SET_CASH]) {
        edit_result("set_SilverCoins NOT FOUND");
        return;
    }
    if (!game_value(game_call(M_CASH, profile, NULL), "Double",
                    &now, sizeof(now)) || !(now >= 0.0 && now < LUNYX_EDIT_CASH_LIMIT)) {
        edit_result("CASH READ FAILED");
        return;
    }

    target = now + LUNYX_EDIT_CASH_AMOUNT;
    if (target > LUNYX_EDIT_CASH_LIMIT)
        target = LUNYX_EDIT_CASH_LIMIT;

    void *args[] = { &target };
    if (!lunyx_il2cpp_invoke_ex(g_methods[M_SET_CASH], profile, args, NULL)) {
        game_report("CALL FAILED", g_method_names[M_SET_CASH].name);
        edit_result("CASH SET FAILED");
        return;
    }

    if (!game_value(game_call(M_CASH, profile, NULL), "Double",
                    &after, sizeof(after))) {
        edit_result("CASH SET, READBACK FAILED");
        return;
    }
    snprintf(text, sizeof(text), "Cash %s > %s",
             group_digits((int64_t)now, a, sizeof(a)),
             group_digits((int64_t)after, b, sizeof(b)));
    edit_result(text);
}

static void edit_xp(void)
{
    void *profile = game_profile();
    int64_t now, target, after;
    char a[32], b[32], text[LUNYX_MENU_VALUE_SIZE];

    if (!profile) {
        edit_result("NO PROFILE");
        return;
    }
    if (!g_methods[M_SET_EXP]) {
        edit_result("set_Experience NOT FOUND");
        return;
    }
    if (!game_long(M_EXP, profile, &now) ||
        now < 0 || now >= LUNYX_EDIT_XP_LIMIT) {
        edit_result("XP READ FAILED");
        return;
    }

    target = now + LUNYX_EDIT_XP_AMOUNT;
    if (target > LUNYX_EDIT_XP_LIMIT)
        target = LUNYX_EDIT_XP_LIMIT;

    void *args[] = { &target };
    if (!lunyx_il2cpp_invoke_ex(g_methods[M_SET_EXP], profile, args, NULL)) {
        game_report("CALL FAILED", g_method_names[M_SET_EXP].name);
        edit_result("XP SET FAILED");
        return;
    }

    if (!game_long(M_EXP, profile, &after)) {
        edit_result("XP SET, READBACK FAILED");
        return;
    }
    snprintf(text, sizeof(text), "XP %s > %s",
             group_digits(now, a, sizeof(a)),
             group_digits(after, b, sizeof(b)));
    edit_result(text);
}

static volatile uint64_t g_edit_time;     /* marca mudancas feitas pelo plugin */

static void apply_pending_edits(void)
{
    unsigned pending = __atomic_exchange_n(&g_pending_edits, 0,
                                           __ATOMIC_SEQ_CST);

    if (!pending)
        return;
    g_edit_time = sceKernelGetProcessTime();
    if (!g_resolved)
        game_resolve();
    if (pending & EDIT_CASH)
        edit_cash();
    if (pending & EDIT_XP)
        edit_xp();
}

/* ------------------------------------------------------------------ */
/* Observadores so de leitura: gravam no log do diagnostico, com a hora. Rodam
 * a cada quadro do HUD, entao nao dependem de um metodo ser chamado de
 * forma que o hook de metodo enxergue. */

static void watch_bite(void)
{
    static void *last_fish;
    static char last_state[48];
    static int last_hooked = -1, had_rod = -1;
    static uint64_t fish_since, state_since;

    uint64_t now = sceKernelGetProcessTime();
    void *slot = NULL;
    void *rod = game_rod(&slot);

    if ((rod != NULL) != had_rod) {
        had_rod = rod != NULL;
        lunyx_trace_note("ROD %s", had_rod ? "in hands" : "none");
    }

    /* Fase de espera: o peixe so aparece na linha quando ja fisgou, entao
     * acompanha a vara e o anzol. Compara os campos sem float e, quando algo
     * muda, grava a linha completa (com no maximo 1 por segundo). */
    if (rod) {
        static char last_slot[700], last_tackle[700];
        static uint64_t last_census;
        void *tackle = get(F_TACKLE, slot);
        char now_slot[700], now_tackle[700];

        lunyx_trace_describe_object(slot, now_slot, sizeof(now_slot), 1);
        lunyx_trace_describe_object(tackle, now_tackle, sizeof(now_tackle), 1);
        if ((strcmp(now_slot, last_slot) != 0 || strcmp(now_tackle, last_tackle) != 0) &&
            now - last_census >= 1000000) {
            char full[700];
            lunyx_trace_describe_object(slot, full, sizeof(full), 0);
            lunyx_trace_note("ROD SLOT %s", full);
            lunyx_trace_describe_object(tackle, full, sizeof(full), 0);
            lunyx_trace_note("TACKLE %s", full);
            snprintf(last_slot, sizeof(last_slot), "%s", now_slot);
            snprintf(last_tackle, sizeof(last_tackle), "%s", now_tackle);
            last_census = now;
        }
    }

    void *fish = rod ? get(F_FISH, get(F_TACKLE, slot)) : NULL;
    int attacking = 0;
    if (!fish && rod && lunyx_trace_watch_enabled()) {
        /* Isca artificial: o peixe que ataca antes de fisgar fica neste campo
         * do anzol (nome visto no log do usuario). */
        fish = lunyx_trace_read_ref_field(get(F_TACKLE, slot),
                                          "<AttackingFish>k__BackingField");
        attacking = fish != NULL;
    }
    if (fish != last_fish) {
        if (fish) {
            const char *klass = lunyx_il2cpp_object_class_name(fish);
            lunyx_trace_note("FISH appeared %s class=%s",
                             attacking ? "(attacking the lure)" : "(on the line)",
                             klass ? klass : "?");
            fish_since = now;
            state_since = now;
            last_state[0] = '\0';
            last_hooked = -1;
        } else {
            lunyx_trace_note("FISH gone after %.1f s (hooked was %d)",
                             (double)(now - fish_since) / 1e6, last_hooked);
            last_state[0] = '\0';
        }
        last_fish = fish;
    }
    if (!fish)
        return;

    const char *state = lunyx_il2cpp_object_class_name(get(F_STATE, fish));
    if (!state)
        state = "?";
    if (strcmp(state, last_state) != 0) {
        lunyx_trace_note("FISH STATE %s -> %s (old state lasted %.1f s, fish on line %.1f s)",
                         last_state[0] ? last_state : "(none)", state,
                         (double)(now - state_since) / 1e6,
                         (double)(now - fish_since) / 1e6);
        snprintf(last_state, sizeof(last_state), "%s", state);
        state_since = now;
    }

    /* Enquanto o peixe esta em FishBite ou FishPredatorSwim, grava a cada
     * segundo o tempo de mordida e os campos do proprio estado (biteAge,
     * biteTotalTime, _checkBiteAt, ...). Nomes do lunyx_bite_names.txt. */
    static uint64_t last_bite_note;
    /* Qualquer estado diferente de FishHooked: o nome do estado de ataque
     * ainda nao e conhecido, entao o campo e o que mostra. */
    int bite_state = strcmp(state, "FishHooked") != 0 && strcmp(state, "?") != 0;
    if (bite_state && now - last_bite_note >= 1000000) {
        float bite_time, bite_max;
        int has_time = get_float(F_BITE_TIME, fish, &bite_time);
        int has_max = get_float(F_BITE_MAX, fish, &bite_max);
        char fields[600];
        lunyx_trace_describe_object(get(F_STATE, fish), fields, sizeof(fields), 0);
        lunyx_trace_note("BITE %s BiteTime=%s%.2f MaxBiteTime=%s%.2f state=%s",
                         state, has_time ? "" : "unreadable:", has_time ? (double)bite_time : 0.0,
                         has_max ? "" : "unreadable:", has_max ? (double)bite_max : 0.0,
                         fields);
        last_bite_note = now;
    } else if (!bite_state) {
        last_bite_note = 0;
    }

    uint8_t hooked = 0;
    if (game_value(get(F_HOOKED, fish), "Boolean", &hooked, sizeof(hooked)) &&
        hooked != last_hooked) {
        last_hooked = hooked;
        if (hooked) {
            float mass = 0, length = 0;
            int has_mass = get_float(F_FISH_MASS, fish, &mass);
            int has_length = get_float(F_FISH_LENGTH, fish, &length);
            lunyx_trace_note("FISH HOOKED mass=%s length=%s",
                             has_mass ? "read" : "unreadable",
                             has_length ? "read" : "unreadable");
            if (has_mass || has_length)
                lunyx_trace_note("FISH HOOKED values mass=%.3f length=%.3f",
                                 (double)mass, (double)length);
        } else {
            lunyx_trace_note("FISH HOOKED=0");
        }
    }
}

static void watch_profile(void)
{
    static int have;
    static double cash, credits;
    static int64_t experience, level;

    void *profile = game_profile();
    double new_cash = 0, new_credits = 0;
    int64_t new_exp = 0, new_level = 0;

    if (!profile ||
        !game_value(game_call(M_CASH, profile, NULL), "Double", &new_cash,
                    sizeof(new_cash)) ||
        !game_value(game_call(M_CREDITS, profile, NULL), "Double", &new_credits,
                    sizeof(new_credits)) ||
        !game_long(M_EXP, profile, &new_exp) ||
        !game_int(M_LEVEL, profile, &new_level) ||
        !(new_cash > -1e15 && new_cash < 1e15) ||
        !(new_credits > -1e15 && new_credits < 1e15)) {
        have = 0;       /* sem perfil legivel: recomeca a comparar depois */
        return;
    }

    if (!have) {
        have = 1;
        lunyx_trace_note("PROFILE start cash=%.0f credits=%.0f xp=%lld level=%lld",
                         new_cash, new_credits, (long long)new_exp,
                         (long long)new_level);
    } else {
        const char *who =
            sceKernelGetProcessTime() - g_edit_time < 2000000 && g_edit_time
                ? " [plugin edit]" : "";
        if (new_cash != cash)
            lunyx_trace_note("PROFILE cash %.0f -> %.0f (%+.0f)%s", cash, new_cash,
                             new_cash - cash, who);
        if (new_credits != credits)
            lunyx_trace_note("PROFILE credits %.0f -> %.0f (%+.0f)%s", credits,
                             new_credits, new_credits - credits, who);
        if (new_exp != experience)
            lunyx_trace_note("PROFILE xp %lld -> %lld (%+lld)%s",
                             (long long)experience, (long long)new_exp,
                             (long long)(new_exp - experience), who);
        if (new_level != level)
            lunyx_trace_note("PROFILE level %lld -> %lld%s", (long long)level,
                             (long long)new_level, who);
    }
    cash = new_cash;
    credits = new_credits;
    experience = new_exp;
    level = new_level;
}

static void run_watchers(void)
{
    static unsigned bite_wait, profile_wait;

    if (!lunyx_trace_active())
        return;
    if (!g_resolved)
        game_resolve();

    if (bite_wait > 0) {
        bite_wait--;
    } else {
        bite_wait = GAME_FISHING_FRAMES - 1;
        watch_bite();
    }
    if (profile_wait > 0) {
        profile_wait--;
    } else {
        profile_wait = GAME_WATCH_PROFILE_FRAMES - 1;
        watch_profile();
    }
}

void lunyx_game_watch(void)
{
    lunyx_trace_flush();
    run_watchers();
}

void lunyx_game_update(const LunyxMenu *menu)
{
    static unsigned slow_wait, fishing_wait;

    apply_pending_edits();

    if (!menu->visible) {
        slow_wait = 0;      /* leitura nova assim que o menu abrir */
        if (!lunyx_overlay_enabled(menu)) {
            fishing_wait = 0;
            return;
        }
    }

    if (!g_resolved)
        game_resolve();

    if (fishing_wait > 0) {
        fishing_wait--;
    } else {
        fishing_wait = GAME_FISHING_FRAMES - 1;
        update_fishing(menu);
    }

    if (!menu->visible)
        return;
    if (slow_wait > 0) {
        slow_wait--;
        return;
    }
    slow_wait = GAME_REFRESH_FRAMES;

    void *slot;
    update_profile();
    update_environment();
    show_equipment(game_rod(&slot));
    show_keepnet();
}
