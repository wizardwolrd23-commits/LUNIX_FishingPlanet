#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "plugin_common.h"
#include "lunyx_unity_ui.h"
#include "lunyx_il2cpp.h"
#include "lunyx_overlay.h"

#define UI_MAX_RECTS 256
#define UI_MAX_TEXTS 64
#define UI_RECTS_PER_FRAME 16
#define UI_TEXT_CACHE 64
#define UI_RETRY_FRAMES 120
#define UI_HUD_SWITCH_FRAMES 60
#define UI_OVERLAY_START_FRAMES 300

#define HUD_CANVAS_OFFSET 0x110
#define UNITY_CACHED_PTR_OFFSET 0x10   /* UnityEngine.Object.m_CachedPtr */
#define BOXED_VALUE_OFFSET 0x10        /* dados apos o cabecalho Il2CppObject */
#define ARRAY_LENGTH_OFFSET 0x18
#define ARRAY_ITEMS_OFFSET 0x20

/* RVAs do dump (jogo 06.12). So a diferenca entre eles e usada, para saber
 * qual sobrecarga de GameObject.GetComponent a busca por nome devolveu. */
#define RVA_GETCOMPONENT_STRING 0x76C3AC0L
#define RVA_SETACTIVE           0x76C59C0L
#define RVA_ADDCOMPONENT_TYPE   0x76C50F0L

#define UI_ASM_CORE "UnityEngine.CoreModule.dll"
#define UI_ASM_UI   "UnityEngine.UI.dll"
#define UI_ASM_MODULE "UnityEngine.UIModule.dll"
#define UI_SORTING_ORDER 30000
#define UI_ASM_FONT "UnityEngine.TextRenderingModule.dll"

typedef struct {
    void *go;
    void *rect;
    void *graphic;          /* em textos, e o proprio UnityEngine.UI.Text */
    uintptr_t handles[3];
    int active;
    int styled;
    float x, y, w, h;
    uint32_t color;
    int font_size;
    unsigned style;
    char value[UI_TEXT_CACHE];
} UIElement;

static UIElement g_rects[UI_MAX_RECTS];
static UIElement g_texts[UI_MAX_TEXTS];
static size_t g_rects_reserved;
static size_t g_rect_count;
static size_t g_text_count;

static int g_initialized;
static int g_thread_attached;
static int g_resolved;
static int g_ready;
static int g_broken;            /* falha de criacao: nao insistir todo frame */
static int g_own_canvas;        /* Canvas criado pelo plugin */
static int g_own_canvas_failed;
static int g_measure_frames;
static volatile unsigned g_frames;
static int g_was_visible;       /* 0 nada, 1 avisos, 2 menu */
static int g_get_component_by_name;
static unsigned g_retry_wait;
static unsigned g_hud_missed;
static float g_scale = 1.0f;
static int g_layer = -1;

static void *g_hud;             /* usado apenas para comparacao */
static void *g_canvas;
static void *g_canvas_transform;
static void *g_font;
static int g_font_checked;
static uintptr_t g_canvas_handle, g_canvas_transform_handle, g_font_handle;

static void *c_gameobject, *c_component, *c_transform, *c_recttransform;
static void *c_graphic, *c_text, *c_controls;

static const void *m_create_panel, *m_create_text;
static const void *m_get_transform, *m_set_parent;
static const void *m_get_component, *m_set_active;
static const void *m_anchor_min, *m_anchor_max;
static const void *m_anchored_position, *m_size_delta, *m_pivot;
static const void *m_set_color, *m_text_set;

/* Opcionais: a falta de um deles nao impede o desenho. */
static const void *m_set_raycast, *m_text_size;
static const void *m_text_align, *m_text_style;
static const void *m_get_rect, *m_get_gameobject;
static const void *m_get_layer, *m_set_layer, *m_is_active;
static const void *m_get_font, *m_set_font, *m_find_all;
static void *c_font, *c_canvas;
static const void *m_add_component, *m_render_mode, *m_sorting_order;

/* ------------------------------------------------------------------ */
/* Diagnostico: cada etapa avisa uma unica vez.                        */

static const char *g_reported[24];
static size_t g_reported_count;

static void ui_report(const char *step, const char *detail)
{
    for (size_t i = 0; i < g_reported_count; i++)
        if (strcmp(g_reported[i], step) == 0)
            return;

    if (g_reported_count >= sizeof(g_reported) / sizeof(g_reported[0]))
        return;
    g_reported[g_reported_count++] = step;

    char message[128];
    snprintf(message, sizeof(message), "LUNYX UI %s%s%s", step,
             (detail && detail[0]) ? ": " : "", detail ? detail : "");
    final_printf("[LUNYX][UI] %s\n", message);
    NotifyStatic(TEX_ICON_SYSTEM, message);
}

/* ------------------------------------------------------------------ */

/* args: tipo valor (bool, int, Vector2, Color, struct) = endereco do valor;
 *       tipo referencia (Transform, Type, string, Font) = o proprio objeto. */
static int ui_call(const void *method, void *instance, void **args, void **out)
{
    return lunyx_il2cpp_invoke_ex(method, instance, args, out);
}

static int ui_alive(void *object)
{
    return object &&
           *(void **)((uintptr_t)object + UNITY_CACHED_PTR_OFFSET) != NULL;
}

static void *ui_component(void *go, void *klass, const char *name)
{
    void *key = g_get_component_by_name
        ? lunyx_il2cpp_new_string(name)
        : lunyx_il2cpp_type_object(klass);
    if (!key) return NULL;

    void *args[] = { key };
    void *component = NULL;
    ui_call(m_get_component, go, args, &component);
    return component;
}

static int ui_set_active(UIElement *item, int active)
{
    if (!item->go || item->active == active) return 1;

    int value = active;
    void *args[] = { &value };
    if (!ui_call(m_set_active, item->go, args, NULL)) return 0;

    item->active = active;
    return 1;
}

static int ui_set_vector2(const void *method, void *rect, float x, float y)
{
    float value[2] = { x, y };
    void *args[] = { value };
    return ui_call(method, rect, args, NULL);
}

/* x, y, w, h chegam em 960x540 com origem no canto superior esquerdo. */
static void ui_set_rect(UIElement *item, float x, float y, float w, float h)
{
    x *= g_scale;
    y *= g_scale;
    w *= g_scale;
    h *= g_scale;

    if (item->styled && item->x == x && item->y == y &&
        item->w == w && item->h == h)
        return;

    ui_set_vector2(m_size_delta, item->rect, w, h);
    ui_set_vector2(m_anchored_position, item->rect,
                   x - 480.0f * g_scale + w * 0.5f,
                   270.0f * g_scale - y - h * 0.5f);

    item->x = x;
    item->y = y;
    item->w = w;
    item->h = h;
}

static void ui_set_color(UIElement *item, uint32_t color)
{
    if (item->styled && item->color == color) return;

    float rgba[4] = {
        ((color >> 16) & 255) / 255.0f,
        ((color >> 8) & 255) / 255.0f,
        (color & 255) / 255.0f,
        ((color >> 24) & 255) / 255.0f
    };
    void *args[] = { rgba };
    ui_call(m_set_color, item->graphic, args, NULL);
    item->color = color;
}

/* ------------------------------------------------------------------ */

static int ui_find_class(void **out, const char *assembly,
                         const char *namespaze, const char *name)
{
    *out = lunyx_il2cpp_find_class(assembly, namespaze, name);
    if (*out) return 1;

    ui_report("CLASS NOT FOUND", name);
    return 0;
}

static int ui_find_method(const void **out, void *klass,
                          const char *name, int argc)
{
    *out = lunyx_il2cpp_find_method(klass, name, argc);
    if (*out) return 1;

    ui_report("METHOD NOT FOUND", name);
    return 0;
}

static int ui_resolve(void)
{
    /* Canvas fica em UnityEngine.UIModule.dll, mas a classe nao e necessaria:
     * o objeto Canvas ja vem pronto do campo _canvas do HUD. */
    if (!ui_find_class(&c_gameobject, UI_ASM_CORE, "UnityEngine", "GameObject") ||
        !ui_find_class(&c_component, UI_ASM_CORE, "UnityEngine", "Component") ||
        !ui_find_class(&c_transform, UI_ASM_CORE, "UnityEngine", "Transform") ||
        !ui_find_class(&c_recttransform, UI_ASM_CORE, "UnityEngine", "RectTransform") ||
        !ui_find_class(&c_graphic, UI_ASM_UI, "UnityEngine.UI", "Graphic") ||
        !ui_find_class(&c_text, UI_ASM_UI, "UnityEngine.UI", "Text") ||
        !ui_find_class(&c_controls, UI_ASM_UI, "UnityEngine.UI", "DefaultControls"))
        return 0;

    if (!ui_find_method(&m_create_panel, c_controls, "CreatePanel", 1) ||
        !ui_find_method(&m_create_text, c_controls, "CreateText", 1) ||
        !ui_find_method(&m_get_transform, c_component, "get_transform", 0) ||
        !ui_find_method(&m_set_parent, c_transform, "SetParent", 2) ||
        !ui_find_method(&m_get_component, c_gameobject, "GetComponent", 1) ||
        !ui_find_method(&m_set_active, c_gameobject, "SetActive", 1) ||
        !ui_find_method(&m_anchor_min, c_recttransform, "set_anchorMin", 1) ||
        !ui_find_method(&m_anchor_max, c_recttransform, "set_anchorMax", 1) ||
        !ui_find_method(&m_anchored_position, c_recttransform,
                        "set_anchoredPosition", 1) ||
        !ui_find_method(&m_size_delta, c_recttransform, "set_sizeDelta", 1) ||
        !ui_find_method(&m_pivot, c_recttransform, "set_pivot", 1) ||
        !ui_find_method(&m_set_color, c_graphic, "set_color", 1) ||
        !ui_find_method(&m_text_set, c_text, "set_text", 1))
        return 0;

    /* GetComponent(Type) e GetComponent(string) tem ambos um argumento.
     * methodPointer e o primeiro campo de MethodInfo. */
    intptr_t delta = *(const intptr_t *)m_get_component -
                     *(const intptr_t *)m_set_active;
    g_get_component_by_name =
        delta == (intptr_t)(RVA_GETCOMPONENT_STRING - RVA_SETACTIVE);
    final_printf("[LUNYX][UI] GetComponent overload: %s\n",
                 g_get_component_by_name ? "string" : "Type");

    m_set_raycast = lunyx_il2cpp_find_method(c_graphic, "set_raycastTarget", 1);
    m_text_size = lunyx_il2cpp_find_method(c_text, "set_fontSize", 1);
    m_text_align = lunyx_il2cpp_find_method(c_text, "set_alignment", 1);
    m_text_style = lunyx_il2cpp_find_method(c_text, "set_fontStyle", 1);
    m_get_font = lunyx_il2cpp_find_method(c_text, "get_font", 0);
    m_set_font = lunyx_il2cpp_find_method(c_text, "set_font", 1);
    m_get_rect = lunyx_il2cpp_find_method(c_recttransform, "get_rect", 0);
    m_get_gameobject = lunyx_il2cpp_find_method(c_component, "get_gameObject", 0);
    m_get_layer = lunyx_il2cpp_find_method(c_gameobject, "get_layer", 0);
    m_set_layer = lunyx_il2cpp_find_method(c_gameobject, "set_layer", 1);
    m_is_active = lunyx_il2cpp_find_method(
        c_gameobject, "get_activeInHierarchy", 0);

    c_canvas = lunyx_il2cpp_find_class(UI_ASM_MODULE, "UnityEngine", "Canvas");
    m_render_mode = lunyx_il2cpp_find_method(c_canvas, "set_renderMode", 1);
    m_sorting_order = lunyx_il2cpp_find_method(c_canvas, "set_sortingOrder", 1);
    m_add_component = lunyx_il2cpp_find_method(c_gameobject, "AddComponent", 1);
    /* So aceita a sobrecarga AddComponent(Type). */
    if (m_add_component &&
        *(const intptr_t *)m_add_component - *(const intptr_t *)m_set_active !=
            (intptr_t)(RVA_ADDCOMPONENT_TYPE - RVA_SETACTIVE))
        m_add_component = NULL;

    c_font = lunyx_il2cpp_find_class(UI_ASM_FONT, "UnityEngine", "Font");
    m_find_all = lunyx_il2cpp_find_method(
        lunyx_il2cpp_find_class(UI_ASM_CORE, "UnityEngine", "Resources"),
        "FindObjectsOfTypeAll", 1);

    return 1;
}

/* ------------------------------------------------------------------ */

/* Text sem fonte nao desenha nada. Se o controle padrao vier sem fonte,
 * usa uma fonte que o jogo ja tenha carregado. */
static void ui_ensure_font(void *text)
{
    void *font = NULL;

    if (!m_get_font || !m_set_font) return;
    if (ui_call(m_get_font, text, NULL, &font) && ui_alive(font)) return;

    if (!g_font_checked) {
        g_font_checked = 1;

        void *type = c_font ? lunyx_il2cpp_type_object(c_font) : NULL;
        void *args[] = { type };
        void *array = NULL;

        if (type && m_find_all &&
            ui_call(m_find_all, NULL, args, &array) && array) {
            uintptr_t base = (uintptr_t)array;
            size_t count = *(size_t *)(base + ARRAY_LENGTH_OFFSET);
            void **items = (void **)(base + ARRAY_ITEMS_OFFSET);

            for (size_t i = 0; i < count && !g_font; i++)
                if (ui_alive(items[i])) g_font = items[i];
        }

        if (g_font)
            g_font_handle = lunyx_il2cpp_gchandle_new(g_font);
        ui_report(g_font ? "USING GAME FONT" : "NO FONT AVAILABLE", NULL);
    }

    if (ui_alive(g_font)) {
        void *args[] = { g_font };
        ui_call(m_set_font, text, args, NULL);
    }
}

static int ui_create_element(UIElement *item, int is_text)
{
    /* DefaultControls.Resources: sete ponteiros Sprite, 0x38 bytes. */
    uint64_t resources[7] = { 0 };
    void *create_args[] = { resources };
    void *go = NULL;

    if (!ui_call(is_text ? m_create_text : m_create_panel,
                 NULL, create_args, &go) || !go) {
        ui_report(is_text ? "FAIL CreateText" : "FAIL CreatePanel",
                  lunyx_il2cpp_last_exception());
        return 0;
    }

    item->go = go;
    item->handles[0] = lunyx_il2cpp_gchandle_new(go);
    item->active = 1;

    item->rect = ui_component(go, c_recttransform, "RectTransform");
    item->handles[1] = lunyx_il2cpp_gchandle_new(item->rect);
    item->graphic = is_text ? ui_component(go, c_text, "Text")
                            : ui_component(go, c_graphic, "Image");
    item->handles[2] = lunyx_il2cpp_gchandle_new(item->graphic);

    if (!item->rect || !item->graphic) {
        ui_report("FAIL GetComponent", lunyx_il2cpp_last_exception());
        return 0;
    }

    /* RectTransform e um Transform, entao serve direto para SetParent. */
    int world_position_stays = 0;
    void *parent_args[] = { g_canvas_transform, &world_position_stays };
    if (!ui_call(m_set_parent, item->rect, parent_args, NULL)) {
        ui_report("FAIL SetParent", lunyx_il2cpp_last_exception());
        return 0;
    }

    if (!ui_set_vector2(m_anchor_min, item->rect, 0.5f, 0.5f) ||
        !ui_set_vector2(m_anchor_max, item->rect, 0.5f, 0.5f) ||
        !ui_set_vector2(m_pivot, item->rect, 0.5f, 0.5f)) {
        ui_report("FAIL RectTransform", lunyx_il2cpp_last_exception());
        return 0;
    }

    if (m_set_layer && g_layer >= 0) {
        int layer = g_layer;
        void *args[] = { &layer };
        ui_call(m_set_layer, go, args, NULL);
    }

    if (m_set_raycast) {
        int no_raycast = 0;
        void *args[] = { &no_raycast };
        ui_call(m_set_raycast, item->graphic, args, NULL);
    }

    if (is_text)
        ui_ensure_font(item->graphic);

    return 1;
}

static UIElement *ui_get_element(UIElement *items, size_t *count, int is_text)
{
    size_t limit = is_text ? UI_MAX_TEXTS : UI_MAX_RECTS;
    if (g_broken || *count >= limit) return NULL;

    UIElement *item = &items[*count];
    if (!item->go && !ui_create_element(item, is_text)) {
        ui_set_active(item, 0);
        g_broken = 1;
        return NULL;
    }

    (*count)++;
    return item;
}

/* O Unity desenha na ordem em que os objetos foram criados. Todos os
 * retangulos sao criados antes do primeiro texto, para que nenhum retangulo
 * criado depois (outra aba) cubra um texto. Divide a criacao em varios frames
 * para nao travar a imagem. Retorna 1 quando a reserva esta completa. */
static int ui_reserve_rects(void)
{
    for (int i = 0; i < UI_RECTS_PER_FRAME &&
                    g_rects_reserved < UI_MAX_RECTS; i++) {
        UIElement *item = &g_rects[g_rects_reserved];
        int created = ui_create_element(item, 0);

        ui_set_active(item, 0);
        if (!created) {
            g_broken = 1;
            return 0;
        }
        g_rects_reserved++;
    }
    return g_rects_reserved == UI_MAX_RECTS;
}

static void ui_draw_rect(float x, float y, float w, float h, uint32_t color)
{
    UIElement *item = ui_get_element(g_rects, &g_rect_count, 0);
    if (!item) return;

    ui_set_rect(item, x, y, w, h);
    ui_set_color(item, color);
    item->styled = 1;
    ui_set_active(item, 1);
}

/* TextAnchor: 0 UpperLeft, 1 UpperCenter, 2 UpperRight. FontStyle: 1 Bold. */
static void ui_set_text_style(UIElement *item, unsigned style)
{
    if (item->style == style) return;

    int align = (style & LUNYX_TEXT_RIGHT) ? 2
              : (style & LUNYX_TEXT_CENTER) ? 1 : 0;
    int font_style = (style & LUNYX_TEXT_BOLD) ? 1 : 0;
    void *align_args[] = { &align };
    void *style_args[] = { &font_style };

    if (m_text_align)
        ui_call(m_text_align, item->graphic, align_args, NULL);
    if (m_text_style)
        ui_call(m_text_style, item->graphic, style_args, NULL);
    item->style = style;
}

static void ui_draw_text_ex(float x, float y, float size, uint32_t color,
                            unsigned style, const char *value)
{
    UIElement *item = ui_get_element(g_texts, &g_text_count, 1);
    if (!item) return;

    if (!value) value = "";

    /* Largura fixa pratica; a altura acompanha o tamanho da fonte. */
    const float width = 460.0f;
    if (style & (LUNYX_TEXT_RIGHT | LUNYX_TEXT_CENTER)) {
        /* Sem set_alignment, aproxima pela largura media das letras. */
        float used = m_text_align ? width
                                  : (float)strlen(value) * size * 0.55f;
        x -= (style & LUNYX_TEXT_RIGHT) ? used : used * 0.5f;
    }
    ui_set_rect(item, x, y, width, size * 1.8f);
    ui_set_text_style(item, style);
    ui_set_color(item, color);

    int font_size = (int)(size * g_scale + 0.5f);
    if (m_text_size && (!item->styled || item->font_size != font_size)) {
        void *args[] = { &font_size };
        ui_call(m_text_size, item->graphic, args, NULL);
        item->font_size = font_size;
    }

    /* So aloca uma string gerenciada quando o conteudo muda. */
    if (!item->styled || strncmp(item->value, value, UI_TEXT_CACHE - 1) != 0) {
        void *str = lunyx_il2cpp_new_string(value);
        void *args[] = { str };
        if (!str || !ui_call(m_text_set, item->graphic, args, NULL))
            ui_report("FAIL set_text", lunyx_il2cpp_last_exception());
        snprintf(item->value, sizeof(item->value), "%s", value);
    }

    item->styled = 1;
    ui_set_active(item, 1);
}

static void ui_draw_text(float x, float y, float size,
                         uint32_t color, const char *value)
{
    ui_draw_text_ex(x, y, size, color, 0, value);
}

static const LunyxDrawAPI g_unity_draw = {
    .rect = ui_draw_rect,
    .text = ui_draw_text,
    .text_ex = ui_draw_text_ex
};

/* ------------------------------------------------------------------ */

static void ui_drop_elements(UIElement *items, size_t total)
{
    for (size_t i = 0; i < total; i++) {
        if (ui_alive(items[i].go))
            ui_set_active(&items[i], 0);
        for (size_t h = 0; h < 3; h++)
            lunyx_il2cpp_gchandle_free(items[i].handles[h]);
    }
    memset(items, 0, total * sizeof(*items));
}

/* O Canvas foi destruido ou trocado (mudanca de cena): recomeca do zero. */
static void ui_release_canvas(void)
{
    ui_drop_elements(g_rects, UI_MAX_RECTS);
    g_rects_reserved = 0;
    ui_drop_elements(g_texts, UI_MAX_TEXTS);
    g_rect_count = 0;
    g_text_count = 0;

    lunyx_il2cpp_gchandle_free(g_canvas_handle);
    lunyx_il2cpp_gchandle_free(g_canvas_transform_handle);
    g_canvas_handle = 0;
    g_canvas_transform_handle = 0;
    g_canvas = NULL;
    g_canvas_transform = NULL;
    g_layer = -1;
    g_own_canvas = 0;
    g_ready = 0;
    g_broken = 0;
    g_was_visible = 0;
}

/* Canvas proprio em modo Screen Space - Overlay: nao depende de camera, camada,
 * CanvasGroup, escala ou ordem do HUD. */
static int ui_create_own_canvas(void)
{
    uint64_t resources[7] = { 0 };
    void *create_args[] = { resources };
    void *go = NULL, *canvas = NULL;
    const char *step = "AddComponent";

    if (!c_canvas || !m_add_component || !m_render_mode || !m_sorting_order) {
        ui_report("OWN CANVAS UNAVAILABLE", NULL);
        return 0;
    }

    if (!ui_call(m_create_panel, NULL, create_args, &go) || !go) {
        ui_report("FAIL CreatePanel", lunyx_il2cpp_last_exception());
        return 0;
    }

    uintptr_t go_handle = lunyx_il2cpp_gchandle_new(go);
    void *rect = ui_component(go, c_recttransform, "RectTransform");
    void *image = ui_component(go, c_graphic, "Image");
    void *type = lunyx_il2cpp_type_object(c_canvas);
    void *add_args[] = { type };

    if (rect && image && type &&
        ui_call(m_add_component, go, add_args, &canvas) && canvas) {
        int overlay = 0;                /* RenderMode.ScreenSpaceOverlay */
        int order = UI_SORTING_ORDER;
        float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        void *mode_args[] = { &overlay };
        void *order_args[] = { &order };
        void *color_args[] = { clear };

        step = "setup";
        if (ui_call(m_render_mode, canvas, mode_args, NULL) &&
            ui_call(m_sorting_order, canvas, order_args, NULL) &&
            ui_call(m_set_color, image, color_args, NULL)) {
            g_canvas = canvas;
            g_canvas_transform = rect;
            g_canvas_handle = lunyx_il2cpp_gchandle_new(canvas);
            g_canvas_transform_handle = lunyx_il2cpp_gchandle_new(rect);
            g_own_canvas = 1;
            g_ready = 1;
            lunyx_il2cpp_gchandle_free(go_handle);
            ui_report("OWN CANVAS OK", NULL);
            return 1;
        }
    }

    ui_report("FAIL OWN CANVAS", step);
    int off = 0;
    void *off_args[] = { &off };
    ui_call(m_set_active, go, off_args, NULL);
    lunyx_il2cpp_gchandle_free(go_handle);
    return 0;
}

static int ui_bind_canvas(void *canvas)
{
    if (!ui_alive(canvas)) {
        ui_report("WAITING: HUD canvas is null", NULL);
        return 0;
    }

    void *transform = NULL;
    if (!ui_call(m_get_transform, canvas, NULL, &transform) || !transform) {
        ui_report("FAIL canvas get_transform", lunyx_il2cpp_last_exception());
        return 0;
    }

    g_canvas = canvas;
    g_canvas_transform = transform;
    g_canvas_handle = lunyx_il2cpp_gchandle_new(canvas);
    g_canvas_transform_handle = lunyx_il2cpp_gchandle_new(transform);
    g_ready = 1;
    return 1;
}

/* Le escala, camada e estado do Canvas cada vez que o menu abre. */
static void ui_measure_canvas(void)
{
    void *boxed = NULL;
    void *go = NULL;
    float width = 0.0f, height = 0.0f;
    int active = 1;

    if (m_get_rect && ui_call(m_get_rect, g_canvas_transform, NULL, &boxed) &&
        boxed) {
        const float *rect =
            (const float *)((uintptr_t)boxed + BOXED_VALUE_OFFSET);
        width = rect[2];
        height = rect[3];
    }

    g_scale = 1.0f;
    if (width > 1.0f && height > 1.0f) {
        float sx = width / 960.0f;
        float sy = height / 540.0f;
        g_scale = sx < sy ? sx : sy;
    }

    if (m_get_gameobject &&
        ui_call(m_get_gameobject, g_canvas, NULL, &go) && go) {
        if (m_get_layer && ui_call(m_get_layer, go, NULL, &boxed) && boxed)
            g_layer = *(int *)((uintptr_t)boxed + BOXED_VALUE_OFFSET);
        if (m_is_active && ui_call(m_is_active, go, NULL, &boxed) && boxed)
            active = *(uint8_t *)((uintptr_t)boxed + BOXED_VALUE_OFFSET);
    }

    /* O Canvas novo so recebe o tamanho da tela depois do primeiro frame. */
    if (g_measure_frames > 0) return;

    char detail[64];
    snprintf(detail, sizeof(detail), "%s %dx%d layer %d",
             g_own_canvas ? "own" : "HUD", (int)width, (int)height, g_layer);
    ui_report("CANVAS", detail);
    if (!active)
        ui_report("CANVAS IS HIDDEN", NULL);
}

static void ui_hide_from(size_t first_rect, size_t first_text)
{
    for (size_t i = first_rect; i < UI_MAX_RECTS; i++)
        ui_set_active(&g_rects[i], 0);
    for (size_t i = first_text; i < UI_MAX_TEXTS; i++)
        ui_set_active(&g_texts[i], 0);
}

int lunyx_unity_ui_init(void)
{
    g_initialized = 1;
    return 1;
}

void lunyx_unity_ui_render(const LunyxMenu *menu, void *hud)
{
    if (!g_initialized || !menu || !hud) return;

    g_frames++;

    if (g_retry_wait) {
        g_retry_wait--;
        return;
    }

    if (!g_thread_attached) {
        if (!lunyx_il2cpp_attach_current_thread()) {
            ui_report("FAIL thread attach", NULL);
            g_retry_wait = UI_RETRY_FRAMES;
            return;
        }
        g_thread_attached = 1;
        ui_report("HUD UPDATE OK", NULL);
    }

    /* Nada do Unity e tocado antes do primeiro L1 + R1, a nao ser que um
     * aviso esteja ligado; nesse caso, espera o mapa terminar de abrir. */
    int mode = menu->visible ? 2 : lunyx_overlay_enabled(menu) ? 1 : 0;
    if (!g_ready && (mode == 0 ||
                     (mode == 1 && g_frames < UI_OVERLAY_START_FRAMES)))
        return;

    if (!g_resolved) {
        ui_report("STEP 1 RESOLVE", NULL);
        if (!ui_resolve()) {
            g_retry_wait = UI_RETRY_FRAMES;
            return;
        }
        g_resolved = 1;
    }

    /* Se houver mais de um HUD ativo, fica com o primeiro e so troca
     * quando ele parar de ser atualizado. */
    if (g_ready && !g_own_canvas && hud != g_hud && ui_alive(g_canvas) &&
        ++g_hud_missed < UI_HUD_SWITCH_FRAMES)
        return;
    g_hud_missed = 0;

    void *canvas = *(void **)((uintptr_t)hud + HUD_CANVAS_OFFSET);
    if (g_ready && (!ui_alive(g_canvas) ||
                    (!g_own_canvas && canvas != g_canvas)))
        ui_release_canvas();
    g_hud = hud;

    if (!g_ready)
        ui_report("STEP 2 CANVAS", NULL);
    if (!g_ready && !g_own_canvas_failed && !ui_create_own_canvas())
        g_own_canvas_failed = 1;    /* usa o Canvas do HUD */

    if (!g_ready && !ui_bind_canvas(canvas)) {
        g_retry_wait = UI_RETRY_FRAMES;
        return;
    }

    if (mode == 0 || g_broken) {
        ui_hide_from(0, 0);
        g_was_visible = 0;
        return;
    }

    if (g_was_visible != mode) {
        g_was_visible = mode;
        g_measure_frames = 5;
    }
    if (g_measure_frames > 0) {
        g_measure_frames--;
        ui_measure_canvas();
    }

    if (!ui_reserve_rects()) return;

    g_rect_count = 0;
    g_text_count = 0;

    if (mode == 1) {
        lunyx_render_overlay(menu, &g_unity_draw);
        ui_hide_from(g_rect_count, g_text_count);
        return;
    }

    ui_report("STEP 3 DRAW", NULL);
    lunyx_render_menu(menu, &g_unity_draw);
    ui_hide_from(g_rect_count, g_text_count);

    if (!g_broken) {
        char detail[48];
        snprintf(detail, sizeof(detail), "%u panels, %u texts",
                 (unsigned)g_rect_count, (unsigned)g_text_count);
        ui_report("MENU DRAWN", detail);
    }
}

void lunyx_unity_ui_shutdown(void)
{
    /* Chamado fora da thread principal do Unity: apenas para de desenhar.
     * Os objetos pertencem a cena e sao destruidos junto com ela. */
    g_initialized = 0;
}

unsigned lunyx_unity_ui_frames(void)
{
    return g_frames;
}

int lunyx_unity_ui_ready(void)
{
    return g_ready;
}
