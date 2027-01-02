#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lunyx_trace_parse.h"
#include "lunyx_trace_stub.h"

/* ---- analise do arquivo de configuracao ---- */
static void test_parse(void)
{
    LunyxTraceEntry e;

    assert(lunyx_trace_parse_line("Assembly-CSharp.dll||Foo|Bar|2", 30, &e));
    assert(strcmp(e.assembly, "Assembly-CSharp.dll") == 0);
    assert(e.namespaze[0] == '\0');
    assert(strcmp(e.class_name, "Foo") == 0);
    assert(strcmp(e.method, "Bar") == 0);
    assert(e.argc == 2);

    const char *ok = " A.dll | N.S | C | M | -1 ";
    assert(lunyx_trace_parse_line(ok, strlen(ok), &e));
    assert(strcmp(e.namespaze, "N.S") == 0 && e.argc == -1);

    const char *six = "A.dll|N|C|M|2|ParameterDictionary";
    assert(lunyx_trace_parse_line(six, strlen(six), &e) && e.argc == 2 &&
           strcmp(e.sig, "ParameterDictionary") == 0);
    assert(lunyx_trace_parse_line("A.dll||C|M|1", 12, &e) && e.sig[0] == '\0');

    const char *bad[] = {
        "", "# comment|a|b|c|1", "A.dll||C|M", "A.dll||C|M|x", "A.dll||C|M|99",
        "||C|M|1", "A.dll||C||1", "A.dll||C|M|-2", "A.dll||C|M|1|x|y", "a|b|c|d|-"
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        assert(!lunyx_trace_parse_line(bad[i], strlen(bad[i]), &e));

    const char *text = "# header\nA.dll||C1|M1|0\r\nbroken\n\nB.dll|N|C2|M2|-1";
    LunyxTraceEntry list[4];
    size_t n = lunyx_trace_parse_text(text, strlen(text), list, 4);
    assert(n == 2 && strcmp(list[1].class_name, "C2") == 0);
    assert(lunyx_trace_parse_text(text, strlen(text), list, 1) == 1);
}

static void test_switch(void)
{
    int v = 7;
    const char *t = "# net=0\n  net=0 \r\ndeep=1\nwatch=2\nnetx=1\n";
    assert(lunyx_trace_parse_switch(t, strlen(t), "net", &v) && v == 0);
    assert(lunyx_trace_parse_switch(t, strlen(t), "deep", &v) && v == 1);
    v = 7;
    assert(!lunyx_trace_parse_switch(t, strlen(t), "watch", &v) && v == 7);
    assert(!lunyx_trace_parse_switch(t, strlen(t), "mode", &v) && v == 7);
    assert(!lunyx_trace_parse_switch("net=", 4, "net", &v) && v == 7);
    assert(!lunyx_trace_parse_switch("net=1x", 6, "net", &v) && v == 7);
}

static void test_delay(void)
{
    unsigned d = 0;
    const char *ok = "# x\nmode=swap\n  delay=30 \r\nA|B|C|D|1\n";
    assert(lunyx_trace_parse_delay(ok, strlen(ok), &d) && d == 30);
    const char *zero = "delay=0";
    assert(lunyx_trace_parse_delay(zero, strlen(zero), &d) && d == 0);
    const char *bad[] = { "", "# delay=30", "delay=", "delay=abc", "delay=601",
                          "delay=30x", "delay=-5", "delay=12345" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        d = 77;
        assert(!lunyx_trace_parse_delay(bad[i], strlen(bad[i]), &d) && d == 77);
    }
}

/* ---- tipos, registradores e formatacao ---- */
static void test_kinds(void)
{
    assert(lunyx_kind_from_element_type(LUNYX_ET_I4) == LUNYX_KIND_I32);
    assert(lunyx_kind_from_element_type(LUNYX_ET_STRING) == LUNYX_KIND_STRING);
    assert(lunyx_kind_from_element_type(LUNYX_ET_VALUETYPE) == LUNYX_KIND_UNKNOWN);
    assert(lunyx_kind_from_element_type(LUNYX_ET_GENERICINST) == LUNYX_KIND_UNKNOWN);

    LunyxKind kinds[] = { LUNYX_KIND_I32, LUNYX_KIND_F64, LUNYX_KIND_OBJECT,
                          LUNYX_KIND_UNKNOWN, LUNYX_KIND_I32 };
    LunyxArgLoc loc[5];
    assert(lunyx_trace_assign(kinds, 5, 1, loc) == 3);
    assert(loc[0].where == LUNYX_LOC_GP && loc[0].index == 1);   /* this = rdi */
    assert(loc[1].where == LUNYX_LOC_SSE && loc[1].index == 0);
    assert(loc[2].where == LUNYX_LOC_GP && loc[2].index == 2);
    assert(loc[3].where == LUNYX_LOC_NONE && loc[4].where == LUNYX_LOC_NONE);

    LunyxKind many[9];
    for (int i = 0; i < 9; i++) many[i] = LUNYX_KIND_I64;
    LunyxArgLoc ml[9];
    assert(lunyx_trace_assign(many, 9, 0, ml) == 9);
    assert(ml[5].where == LUNYX_LOC_GP && ml[5].index == 5);
    assert(ml[6].where == LUNYX_LOC_STACK && ml[6].index == 0);
    assert(ml[8].where == LUNYX_LOC_STACK && ml[8].index == 2);

    char out[64];
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_I32, 0xffffffffffffffffull);
    assert(strcmp(out, "-1") == 0);
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_U32, 0xffffffffffffffffull);
    assert(strcmp(out, "4294967295") == 0);
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_BOOL, 0x100);
    assert(strcmp(out, "false") == 0);       /* so o byte baixo conta */
    float f = 1.5f; uint32_t fb; memcpy(&fb, &f, 4);
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_F32, 0xabcd00000000ull | fb);
    assert(strcmp(out, "1.5") == 0);
    double d = 2.25; uint64_t db; memcpy(&db, &d, 8);
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_F64, db);
    assert(strcmp(out, "2.25") == 0);
    lunyx_trace_format_value(out, sizeof(out), LUNYX_KIND_F64, 0x7ff8000000000000ull);
    assert(strcmp(out, "nonfinite") == 0);
    lunyx_trace_format_value(out, 4, LUNYX_KIND_I64, 123456789);
    assert(strlen(out) == 3);                /* nunca passa da capacidade */
}

static void test_text(void)
{
    assert(!lunyx_ptr_plausible(0));
    assert(!lunyx_ptr_plausible(0x1234));
    assert(!lunyx_ptr_plausible(0x100001));   /* desalinhado */
    assert(!lunyx_ptr_plausible(0xffff800000000000ull));
    assert(lunyx_ptr_plausible(0x7f0000001000ull));

    uint16_t s[] = { 'H', 'i', 0x00e9, 0x20ac, 0xd83d, 0xde00, 0x0a, 0xd800 };
    char out[64];
    size_t n = lunyx_utf16_to_utf8(s, 8, out, sizeof(out));
    assert(strcmp(out, "Hi\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80??") == 0);
    assert(n == strlen(out));
    n = lunyx_utf16_to_utf8(s, 8, out, 5);    /* corta sem partir um caractere */
    assert(strcmp(out, "Hi\xc3\xa9") == 0 && n == 4);

    const char *w[] = { "caught", "KEEP" };
    assert(lunyx_name_matches_any("FishCaughtInfo", w, 2));
    assert(lunyx_name_matches_any("keepfish", w, 2));
    assert(!lunyx_name_matches_any("Update", w, 2));
    assert(!lunyx_name_matches_any(NULL, w, 2));
}

/* ---- entradas de codigo: a funcao original precisa receber tudo igual ---- */
static int g_enters, g_leaves;
static LunyxTraceFrame g_seen_enter, g_seen_leave;

typedef struct { int64_t a, b; } Pair;

static int64_t original_fn(int64_t a, double x, int64_t b, int64_t c, int64_t d,
                           int64_t e, int64_t f, int64_t g, int64_t h)
{
    return a + b + c + d + e + f + g + h + (int64_t)(x * 2.0);
}

static double original_double(double x, int64_t i)
{
    return x + (double)i;
}

static void *on_enter(LunyxTraceFrame *frame)
{
    g_enters++;
    g_seen_enter = *frame;
    frame->seq = 77;
    return frame->slot == 3 ? (void *)original_fn : (void *)original_double;
}

static void on_leave(LunyxTraceFrame *frame)
{
    g_leaves++;
    g_seen_leave = *frame;
}

static void test_stub(void)
{
    lunyx_trace_stub_set_handlers(on_enter, on_leave);
    assert(lunyx_trace_stub_entry(LUNYX_TRACE_SLOTS) == NULL);

    /* 8 inteiros e 1 double: 6 inteiros em registradores, 2 na pilha. */
    typedef int64_t (*Fn)(int64_t, double, int64_t, int64_t, int64_t, int64_t,
                          int64_t, int64_t, int64_t);
    Fn hooked = (Fn)lunyx_trace_stub_entry(3);
    int64_t r = hooked(1, 10.0, 2, 3, 4, 5, 6, 7, 8);
    assert(r == 1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 20);
    assert(g_enters == 1 && g_leaves == 1);
    assert(g_seen_enter.slot == 3);
    assert(g_seen_enter.gp[0] == 1 && g_seen_enter.gp[1] == 2 && g_seen_enter.gp[5] == 6);
    double x; memcpy(&x, g_seen_enter.xmm[0], 8);
    assert(x == 10.0);
    assert(g_seen_enter.stack[0] == 7 && g_seen_enter.stack[1] == 8);
    assert(g_seen_leave.seq == 77);                 /* o mesmo frame nas duas chamadas */
    assert((int64_t)g_seen_leave.ret_gp[0] == r);

    typedef double (*Fd)(double, int64_t);
    Fd hooked_d = (Fd)lunyx_trace_stub_entry(9);
    assert(hooked_d(0.5, 4) == 4.5);
    double rd; memcpy(&rd, g_seen_leave.ret_xmm[0], 8);
    assert(rd == 4.5 && g_seen_leave.slot == 9);
    (void)sizeof(Pair);
}

int main(void)
{
    test_parse();
    test_delay();
    test_switch();
    test_kinds();
    test_text();
    test_stub();
    puts("trace tests passed");
    return 0;
}
