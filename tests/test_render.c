#include <assert.h>
#include <stdio.h>
#include "lunyx_render.h"

static unsigned rect_count;
static unsigned text_count;

static void test_rect(float x, float y, float w, float h,
                      uint32_t color)
{
    (void)x; (void)y; (void)w; (void)h; (void)color;
    rect_count++;
}

static void test_text(float x, float y, float size,
                      uint32_t color, const char *value)
{
    (void)x; (void)y; (void)size; (void)color;
    assert(value != NULL);
    text_count++;
}

int main(void)
{
    LunyxMenu menu;
    lunyx_menu_init(&menu);

    LunyxDrawAPI api = {
        .rect = test_rect,
        .text = test_text
    };

    lunyx_render_menu(&menu, &api);
    assert(rect_count == 0);
    assert(text_count == 0);

    menu.visible = true;
    lunyx_render_menu(&menu, &api);

    assert(rect_count > 0);
    assert(text_count > 0);

    printf("PASS: renderer generated %u rectangles and %u text calls.\n",
           rect_count, text_count);

    return 0;
}
